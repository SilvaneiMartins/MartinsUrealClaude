// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeLogCapture.h"
#include "ClaudeLanguage.h"
#include "UnrealClaudeModule.h"
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformOutputDevices.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	constexpr int32 MaxCapturedLines = 500;
	constexpr int32 MaxContextEntries = 60;
	constexpr int32 MaxMessageLength = 600;
	constexpr int32 MaxCompilerErrors = 40;

	const FName LiveCodingCategory(TEXT("LogLiveCoding"));
	const FName OwnCategory(TEXT("LogUnrealClaude"));

	bool IsScriptCategory(const FName& Category)
	{
		static const FName Script(TEXT("LogScript"));
		static const FName Blueprint(TEXT("LogBlueprint"));
		return Category == Script || Category == Blueprint;
	}

	bool IsProblem(ELogVerbosity::Type Verbosity)
	{
		return Verbosity == ELogVerbosity::Fatal || Verbosity == ELogVerbosity::Error || Verbosity == ELogVerbosity::Warning;
	}

	bool IsError(ELogVerbosity::Type Verbosity)
	{
		return Verbosity == ELogVerbosity::Fatal || Verbosity == ELogVerbosity::Error;
	}

	FString Truncate(const FString& Message)
	{
		return Message.Len() > MaxMessageLength ? Message.Left(MaxMessageLength) + TEXT("...") : Message;
	}

	FString MakeSummary(int32 Errors, int32 Warnings)
	{
		TArray<FString> Parts;
		if (Errors > 0)
		{
			Parts.Add(Errors == 1 ? CLAUDE_TEXT("OneError", "1 erro") : CLAUDE_TEXT("Errors", "{0} erros", Errors));
		}
		if (Warnings > 0)
		{
			Parts.Add(Warnings == 1 ? CLAUDE_TEXT("OneWarning", "1 warning") : CLAUDE_TEXT("Warnings", "{0} warnings", Warnings));
		}
		return FString::Join(Parts, TEXT(", "));
	}

	/** Identical lines (e.g. "Accessed None" every frame) collapse into one entry with a count */
	struct FDedupedEntry
	{
		const FCapturedLogLine* Line = nullptr;
		int32 Count = 0;
	};

	TArray<FDedupedEntry> Dedupe(const TArray<const FCapturedLogLine*>& Problems)
	{
		TArray<FDedupedEntry> Entries;
		TMap<FString, int32> IndexByKey;
		for (const FCapturedLogLine* Line : Problems)
		{
			const FString Key = Line->Category.ToString() + TEXT("|") + Line->Message;
			if (const int32* Existing = IndexByKey.Find(Key))
			{
				++Entries[*Existing].Count;
				continue;
			}
			IndexByKey.Add(Key, Entries.Num());
			Entries.Add({ Line, 1 });
		}
		return Entries;
	}

	FString FormatEntry(const FDedupedEntry& Entry)
	{
		const FCapturedLogLine& Line = *Entry.Line;
		FString Text = FString::Printf(TEXT("- [%s] %s: %s"),
			IsError(Line.Verbosity) ? *CLAUDE_TEXT("LogError", "Erro") : TEXT("Warning"), *Line.Category.ToString(), *Truncate(Line.Message));
		if (Entry.Count > 1)
		{
			Text += CLAUDE_TEXT("LogRepeated", " (repetiu {0} vezes)", Entry.Count);
		}
		return Text + TEXT("\n");
	}

	FString GetUbtLogPath()
	{
		return FPaths::Combine(FPlatformProcess::UserSettingsDir(), TEXT("UnrealBuildTool"), TEXT("Log.txt"));
	}

	bool IsCompilerErrorLine(const FString& Line)
	{
		return Line.Contains(TEXT("error C")) || Line.Contains(TEXT("error LNK")) || Line.Contains(TEXT("fatal error"))
			|| Line.Contains(TEXT(": error:")) || Line.Contains(TEXT("error MSB")) || Line.Contains(TEXT("error UHT"));
	}
}

FClaudeLogCapture& FClaudeLogCapture::Get()
{
	static FClaudeLogCapture Instance;
	return Instance;
}

void FClaudeLogCapture::Start()
{
	if (!bStarted && GLog)
	{
		GLog->AddOutputDevice(this);
		bStarted = true;
	}
}

void FClaudeLogCapture::Stop()
{
	if (bStarted && GLog)
	{
		GLog->RemoveOutputDevice(this);
	}
	bStarted = false;
}

void FClaudeLogCapture::Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category)
{
	const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
	const bool bLiveCoding = Category == LiveCodingCategory;

	// Keep problems from every category, plus all Live Coding output (compile progress has the context)
	if (Category == OwnCategory || (!bLiveCoding && !IsProblem(Level)))
	{
		return;
	}

	bool bLiveCodingFailed = false;
	{
		FScopeLock ScopeLock(&Lock);

		FCapturedLogLine& Line = Lines.AddDefaulted_GetRef();
		Line.Seq = NextSeq++;
		Line.Category = Category;
		Line.Verbosity = Level;
		Line.Message = FString(V).TrimEnd();

		if (bLiveCoding)
		{
			if (Line.Message.StartsWith(TEXT("Starting Live Coding compile")))
			{
				LiveCodingStartSeq = Line.Seq;
				LiveCodingStartTime = FDateTime::UtcNow();
			}
			else if (Line.Message.StartsWith(TEXT("Live coding failed")))
			{
				bLiveCodingFailed = true;
			}
		}

		// Trim in chunks so we don't shift the array on every line
		if (Lines.Num() > MaxCapturedLines + 100)
		{
			Lines.RemoveAt(0, Lines.Num() - MaxCapturedLines);
		}
	}

	if (bLiveCodingFailed)
	{
		// Serialize can run on any thread; listeners show Slate notifications, so hop to the game thread
		FTSTicker::GetCoreTicker().AddTicker(TEXT("UnrealClaude_LiveCodingFailed"), 0.0f, [this](float)
		{
			OnLiveCodingFailed.Broadcast();
			return false;
		});
	}
}

void FClaudeLogCapture::SetToolCompileActive(bool bActive)
{
	FScopeLock ScopeLock(&Lock);
	bToolCompileActive = bActive;
	if (!bActive)
	{
		ToolCompileEndTime = FDateTime::UtcNow();
	}
}

bool FClaudeLogCapture::IsToolCompile() const
{
	FScopeLock ScopeLock(&Lock);
	return bToolCompileActive || (ToolCompileEndTime.GetTicks() > 0 && FDateTime::UtcNow() - ToolCompileEndTime < FTimespan::FromSeconds(5));
}

uint64 FClaudeLogCapture::GetNextSeq() const
{
	FScopeLock ScopeLock(&Lock);
	return NextSeq;
}

TArray<FCapturedLogLine> FClaudeLogCapture::GetLinesSince(uint64 SinceSeq) const
{
	FScopeLock ScopeLock(&Lock);
	TArray<FCapturedLogLine> Result;
	for (const FCapturedLogLine& Line : Lines)
	{
		if (Line.Seq >= SinceSeq)
		{
			Result.Add(Line);
		}
	}
	return Result;
}

FLogErrorContext FClaudeLogCapture::BuildContext(uint64 SinceSeq, const FString& Origin, bool bScriptWarningsOnly) const
{
	const TArray<FCapturedLogLine> Captured = GetLinesSince(SinceSeq);

	TArray<const FCapturedLogLine*> Errors;
	TArray<const FCapturedLogLine*> Warnings;
	for (const FCapturedLogLine& Line : Captured)
	{
		if (IsError(Line.Verbosity))
		{
			Errors.Add(&Line);
		}
		else if (Line.Verbosity == ELogVerbosity::Warning && (!bScriptWarningsOnly || IsScriptCategory(Line.Category)))
		{
			Warnings.Add(&Line);
		}
	}

	FLogErrorContext Context;
	Context.ErrorCount = Errors.Num();
	Context.WarningCount = Warnings.Num();
	if (Context.IsEmpty())
	{
		return Context;
	}

	// Errors first: when the list has to be cut, warnings are what goes
	const TArray<FDedupedEntry> ErrorEntries = Dedupe(Errors);
	const TArray<FDedupedEntry> WarningEntries = Dedupe(Warnings);

	FString& Prompt = Context.PromptContext;
	Prompt = CLAUDE_TEXT("LogPrompt", "## Erros e warnings do Output Log da Unreal ({0})\nEncontre a causa no código C++, nos Blueprints ou nos assets do projeto e explique como corrigir.\nLog completo desta sessão do editor: {1}\n\n",
		Origin, FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()));

	int32 Written = 0;
	for (const FDedupedEntry& Entry : ErrorEntries)
	{
		if (Written++ == MaxContextEntries)
		{
			break;
		}
		Prompt += FormatEntry(Entry);
	}
	for (const FDedupedEntry& Entry : WarningEntries)
	{
		if (Written++ >= MaxContextEntries)
		{
			break;
		}
		Prompt += FormatEntry(Entry);
	}
	const int32 Distinct = ErrorEntries.Num() + WarningEntries.Num();
	if (Distinct > MaxContextEntries)
	{
		Prompt += CLAUDE_TEXT("LogMore", "- ... e mais {0} mensagens diferentes (veja o log completo)\n", Distinct - MaxContextEntries);
	}

	Context.Summary = MakeSummary(Context.ErrorCount, Context.WarningCount);
	return Context;
}

FLogErrorContext FClaudeLogCapture::BuildLiveCodingContext() const
{
	uint64 StartSeq;
	FDateTime StartTime;
	{
		FScopeLock ScopeLock(&Lock);
		StartSeq = LiveCodingStartSeq;
		StartTime = LiveCodingStartTime;
	}

	FLogErrorContext Context;
	FString& Prompt = Context.PromptContext;
	Prompt = CLAUDE_TEXT("LiveCodingContext", "## Falha na compilação do Live Coding\nO Live Coding não conseguiu compilar o C++ do projeto. Encontre a causa no código e explique como corrigir.\n");

	// Compiler errors live in the UnrealBuildTool log, not in the editor log
	const FString UbtLog = GetUbtLogPath();
	TArray<FString> CompilerErrors;
	if (IFileManager::Get().FileExists(*UbtLog) && IFileManager::Get().GetTimeStamp(*UbtLog) >= StartTime - FTimespan::FromSeconds(5))
	{
		TArray<FString> UbtLines;
		FFileHelper::LoadFileToStringArray(UbtLines, *UbtLog);
		for (const FString& Line : UbtLines)
		{
			if (IsCompilerErrorLine(Line) && !CompilerErrors.Contains(Line.TrimStartAndEnd()))
			{
				CompilerErrors.Add(Line.TrimStartAndEnd());
			}
		}
	}

	if (CompilerErrors.Num() > 0)
	{
		Prompt += CLAUDE_TEXT("CompilerErrors", "\nErros do compilador (de {0}):\n", FPaths::ConvertRelativePathToFull(UbtLog));
		for (int32 i = 0; i < CompilerErrors.Num() && i < MaxCompilerErrors; ++i)
		{
			Prompt += TEXT("- ") + Truncate(CompilerErrors[i]) + TEXT("\n");
		}
		if (CompilerErrors.Num() > MaxCompilerErrors)
		{
			Prompt += CLAUDE_TEXT("CompilerErrorsMore", "- ... e mais {0} (veja o arquivo)\n", CompilerErrors.Num() - MaxCompilerErrors);
		}
	}
	else
	{
		Prompt += CLAUDE_TEXT("CompilerErrorsMissing", "\nNão encontrei os erros do compilador no log do UnrealBuildTool ({0}). Se precisar, leia esse arquivo ou a janela do Live Coding.\n",
			FPaths::ConvertRelativePathToFull(UbtLog));
	}

	// Live Coding's own messages since the compile started
	Prompt += CLAUDE_TEXT("LiveCodingMessages", "\nMensagens do Live Coding:\n");
	int32 LiveCodingErrors = 0;
	for (const FCapturedLogLine& Line : GetLinesSince(StartSeq))
	{
		if (Line.Category == LiveCodingCategory)
		{
			Prompt += FString::Printf(TEXT("- %s\n"), *Truncate(Line.Message));
			LiveCodingErrors += IsError(Line.Verbosity) ? 1 : 0;
		}
	}

	Context.ErrorCount = FMath::Max(CompilerErrors.Num(), LiveCodingErrors);
	Context.Summary = CompilerErrors.Num() > 0
		? FString::Printf(TEXT("Live Coding: %s"), *MakeSummary(CompilerErrors.Num(), 0))
		: CLAUDE_TEXT("LiveCodingFailedChip", "Live Coding falhou");
	return Context;
}
