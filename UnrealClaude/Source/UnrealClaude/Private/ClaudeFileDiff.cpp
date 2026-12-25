// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeFileDiff.h"
#include "ClaudeLanguage.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** Beyond this many cells the middle block is shown as "all removed, then all added" */
	constexpr int64 MaxLcsCells = 4 * 1000 * 1000;

	FString NormalizeLineEndings(const FString& Text)
	{
		return Text.Replace(TEXT("\r\n"), TEXT("\n"));
	}

	/** Split on '\n' keeping empty lines; a trailing newline doesn't add an empty last line */
	TArray<FString> SplitLines(const FString& Text)
	{
		TArray<FString> Lines;
		if (Text.IsEmpty())
		{
			return Lines;
		}
		int32 Start = 0;
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			if (Text[Index] == TEXT('\n'))
			{
				Lines.Add(Text.Mid(Start, Index - Start));
				Start = Index + 1;
			}
		}
		if (Start < Text.Len())
		{
			Lines.Add(Text.Mid(Start));
		}
		return Lines;
	}

	/** FString's operator== ignores case; a diff must not */
	bool SameLine(const FString& A, const FString& B)
	{
		return A.Equals(B, ESearchCase::CaseSensitive);
	}

	int32 CountOccurrences(const FString& Text, const FString& Search)
	{
		// FString::Find clamps the start to Len()-1, so stop once past the end or it finds the last match again
		int32 Count = 0;
		int32 From = 0;
		while (From < Text.Len() && (From = Text.Find(Search, ESearchCase::CaseSensitive, ESearchDir::FromStart, From)) != INDEX_NONE)
		{
			++Count;
			From += Search.Len();
		}
		return Count;
	}

	FString GetString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Value;
		if (Object.IsValid())
		{
			Object->TryGetStringField(Field, Value);
		}
		return Value;
	}

	FClaudeFileDiff::FEdit ReadEdit(const TSharedPtr<FJsonObject>& Object)
	{
		FClaudeFileDiff::FEdit Edit;
		Edit.OldString = GetString(Object, TEXT("old_string"));
		Edit.NewString = GetString(Object, TEXT("new_string"));
		if (Object.IsValid())
		{
			Object->TryGetBoolField(TEXT("replace_all"), Edit.bReplaceAll);
		}
		return Edit;
	}
}

bool FClaudeFileDiff::ApplyEdits(const FString& Original, const TArray<FEdit>& Edits, FString& OutResult, FString& OutError)
{
	FString Result = NormalizeLineEndings(Original);
	for (int32 Index = 0; Index < Edits.Num(); ++Index)
	{
		const FString OldString = NormalizeLineEndings(Edits[Index].OldString);
		const FString NewString = NormalizeLineEndings(Edits[Index].NewString);
		const FString Which = Edits.Num() > 1 ? CLAUDE_TEXT("DiffWhichEdit", " (edição {0})", Index + 1) : FString();

		if (OldString.IsEmpty())
		{
			OutError = CLAUDE_TEXT("DiffEmpty", "Trecho a substituir vazio") + Which;
			return false;
		}

		const int32 Count = CountOccurrences(Result, OldString);
		if (Count == 0)
		{
			OutError = CLAUDE_TEXT("DiffMissing", "O trecho a substituir não existe no arquivo atual") + Which;
			return false;
		}
		if (Count > 1 && !Edits[Index].bReplaceAll)
		{
			OutError = CLAUDE_TEXT("DiffRepeated", "O trecho a substituir aparece {0} vezes no arquivo", Count) + Which;
			return false;
		}

		if (Edits[Index].bReplaceAll)
		{
			Result = Result.Replace(*OldString, *NewString, ESearchCase::CaseSensitive);
		}
		else
		{
			const int32 At = Result.Find(OldString, ESearchCase::CaseSensitive);
			Result = Result.Left(At) + NewString + Result.Mid(At + OldString.Len());
		}
	}

	OutResult = MoveTemp(Result);
	return true;
}

TArray<FClaudeFileDiff::FLine> FClaudeFileDiff::ComputeLineDiff(const FString& Before, const FString& After, int32 ContextLines)
{
	const TArray<FString> Old = SplitLines(NormalizeLineEndings(Before));
	const TArray<FString> New = SplitLines(NormalizeLineEndings(After));

	// Common prefix and suffix first: edits are usually small, so the LCS only runs on the changed middle
	int32 Prefix = 0;
	while (Prefix < Old.Num() && Prefix < New.Num() && SameLine(Old[Prefix], New[Prefix]))
	{
		++Prefix;
	}
	int32 Suffix = 0;
	while (Suffix < Old.Num() - Prefix && Suffix < New.Num() - Prefix && SameLine(Old[Old.Num() - 1 - Suffix], New[New.Num() - 1 - Suffix]))
	{
		++Suffix;
	}

	const int32 OldMid = Old.Num() - Prefix - Suffix;
	const int32 NewMid = New.Num() - Prefix - Suffix;

	// Full sequence of lines, unchanged ones included
	TArray<FLine> All;
	auto AddLine = [&All](ELineType Type, int32 OldIndex, int32 NewIndex, const FString& Text)
	{
		FLine Line;
		Line.Type = Type;
		Line.OldNumber = OldIndex >= 0 ? OldIndex + 1 : 0;
		Line.NewNumber = NewIndex >= 0 ? NewIndex + 1 : 0;
		Line.Text = Text;
		All.Add(MoveTemp(Line));
	};

	for (int32 Index = 0; Index < Prefix; ++Index)
	{
		AddLine(ELineType::Context, Index, Index, Old[Index]);
	}

	if (static_cast<int64>(OldMid + 1) * (NewMid + 1) <= MaxLcsCells)
	{
		// Lengths[i][j] = LCS of Old-middle[i..] and New-middle[j..]
		const int32 Width = NewMid + 1;
		TArray<int32> Lengths;
		Lengths.SetNumZeroed((OldMid + 1) * Width);
		for (int32 I = OldMid - 1; I >= 0; --I)
		{
			for (int32 J = NewMid - 1; J >= 0; --J)
			{
				Lengths[I * Width + J] = SameLine(Old[Prefix + I], New[Prefix + J])
					? Lengths[(I + 1) * Width + J + 1] + 1
					: FMath::Max(Lengths[(I + 1) * Width + J], Lengths[I * Width + J + 1]);
			}
		}

		int32 I = 0;
		int32 J = 0;
		while (I < OldMid || J < NewMid)
		{
			if (I < OldMid && J < NewMid && SameLine(Old[Prefix + I], New[Prefix + J]))
			{
				AddLine(ELineType::Context, Prefix + I, Prefix + J, Old[Prefix + I]);
				++I;
				++J;
			}
			else if (J < NewMid && (I == OldMid || Lengths[I * Width + J + 1] >= Lengths[(I + 1) * Width + J]))
			{
				AddLine(ELineType::Added, -1, Prefix + J, New[Prefix + J]);
				++J;
			}
			else
			{
				AddLine(ELineType::Removed, Prefix + I, -1, Old[Prefix + I]);
				++I;
			}
		}

		// Show removals before additions inside each changed block, like unified diffs
		for (int32 Start = 0; Start < All.Num(); )
		{
			if (All[Start].Type == ELineType::Context)
			{
				++Start;
				continue;
			}
			int32 End = Start;
			while (End < All.Num() && All[End].Type != ELineType::Context)
			{
				++End;
			}
			TArray<FLine> Block(&All[Start], End - Start);
			Block.StableSort([](const FLine& A, const FLine& B) { return A.Type == ELineType::Removed && B.Type == ELineType::Added; });
			for (int32 K = 0; K < Block.Num(); ++K)
			{
				All[Start + K] = Block[K];
			}
			Start = End;
		}
	}
	else
	{
		for (int32 Index = 0; Index < OldMid; ++Index)
		{
			AddLine(ELineType::Removed, Prefix + Index, -1, Old[Prefix + Index]);
		}
		for (int32 Index = 0; Index < NewMid; ++Index)
		{
			AddLine(ELineType::Added, -1, Prefix + Index, New[Prefix + Index]);
		}
	}

	for (int32 Index = 0; Index < Suffix; ++Index)
	{
		AddLine(ELineType::Context, Old.Num() - Suffix + Index, New.Num() - Suffix + Index, Old[Old.Num() - Suffix + Index]);
	}

	// Keep only changes and ContextLines around them; "..." between distant hunks
	TArray<bool> Keep;
	Keep.SetNumZeroed(All.Num());
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		if (All[Index].Type != ELineType::Context)
		{
			for (int32 K = FMath::Max(0, Index - ContextLines); K <= FMath::Min(All.Num() - 1, Index + ContextLines); ++K)
			{
				Keep[K] = true;
			}
		}
	}

	TArray<FLine> Result;
	int32 LastKept = INDEX_NONE;
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		if (!Keep[Index])
		{
			continue;
		}
		if (LastKept != INDEX_NONE && Index > LastKept + 1)
		{
			FLine Gap;
			Gap.Type = ELineType::Separator;
			Result.Add(Gap);
		}
		Result.Add(All[Index]);
		LastKept = Index;
	}
	return Result;
}

bool FClaudeFileDiff::BuildPreview(const FString& ToolName, const TSharedPtr<FJsonObject>& ToolInput, FPreview& OutPreview, FString& OutError)
{
	if (ToolName != TEXT("Write") && ToolName != TEXT("Edit") && ToolName != TEXT("MultiEdit"))
	{
		OutError = CLAUDE_TEXT("DiffNotAnEdit", "Não é uma edição de arquivo");
		return false;
	}

	OutPreview = FPreview();
	OutPreview.FilePath = GetString(ToolInput, TEXT("file_path"));
	if (OutPreview.FilePath.IsEmpty())
	{
		OutError = CLAUDE_TEXT("DiffNoPath", "Caminho do arquivo ausente");
		return false;
	}

	FString Before;
	OutPreview.bNewFile = !FPaths::FileExists(OutPreview.FilePath);
	if (!OutPreview.bNewFile && !FFileHelper::LoadFileToString(Before, *OutPreview.FilePath))
	{
		OutError = CLAUDE_TEXT("DiffUnreadable", "Não foi possível ler o arquivo atual");
		return false;
	}

	FString After;
	if (ToolName == TEXT("Write"))
	{
		After = GetString(ToolInput, TEXT("content"));
	}
	else
	{
		TArray<FEdit> Edits;
		if (ToolName == TEXT("Edit"))
		{
			Edits.Add(ReadEdit(ToolInput));
		}
		else
		{
			const TArray<TSharedPtr<FJsonValue>>* EditValues = nullptr;
			if (ToolInput.IsValid() && ToolInput->TryGetArrayField(TEXT("edits"), EditValues))
			{
				for (const TSharedPtr<FJsonValue>& Value : *EditValues)
				{
					Edits.Add(ReadEdit(Value.IsValid() ? Value->AsObject() : nullptr));
				}
			}
		}

		if (Edits.Num() == 0 || !ApplyEdits(Before, Edits, After, OutError))
		{
			if (OutError.IsEmpty())
			{
				OutError = CLAUDE_TEXT("DiffNoEdits", "Nenhuma edição");
			}
			return false;
		}
	}

	OutPreview.Lines = ComputeLineDiff(Before, After);
	for (const FLine& Line : OutPreview.Lines)
	{
		OutPreview.AddedCount += Line.Type == ELineType::Added ? 1 : 0;
		OutPreview.RemovedCount += Line.Type == ELineType::Removed ? 1 : 0;
	}
	return true;
}
