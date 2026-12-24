// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_LiveCoding.h"
#include "ClaudeLogCapture.h"
#include "UnrealClaudeModule.h"

#if WITH_LIVE_CODING
#include "ILiveCodingModule.h"
#endif

namespace LiveCodingTool
{
	const TCHAR* OutcomeName(ELiveCodingOutcome Outcome)
	{
		switch (Outcome)
		{
		case ELiveCodingOutcome::Success: return TEXT("success");
		case ELiveCodingOutcome::NoChanges: return TEXT("no_changes");
		case ELiveCodingOutcome::Failure: return TEXT("failure");
		case ELiveCodingOutcome::Cancelled: return TEXT("cancelled");
		case ELiveCodingOutcome::StillCompiling: return TEXT("still_compiling");
		case ELiveCodingOutcome::NotStarted: return TEXT("not_started");
		default: return TEXT("unavailable");
		}
	}
}

FMCPToolInfo FMCPTool_LiveCoding::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("live_coding");
	Info.Description = TEXT(
		"Compile the project's C++ with Live Coding (same as Ctrl+Alt+F11) and patch the running editor.\n"
		"Run it after editing .cpp files to check the change compiles; on failure the result has the compiler errors.\n"
		"Save the files first. Live Coding can't apply changes to class layout or reflection (new UPROPERTY/UFUNCTION, "
		"new UCLASS/USTRUCT, constructors): for those, ask the user to close the editor and build from the IDE.\n"
		"Operations: compile (default), status.");

	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"), TEXT("compile (default) or status"), false, TEXT("compile")));

	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_LiveCoding::Execute(const TSharedRef<FJsonObject>& Params)
{
	const FString Operation = ExtractOptionalString(Params, TEXT("operation"), TEXT("compile")).ToLower();
	if (Operation == TEXT("compile"))
	{
		return ExecuteCompile();
	}
	if (Operation == TEXT("status"))
	{
		return ExecuteStatus();
	}
	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: compile, status"), *Operation));
}

FMCPToolResult FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome Outcome, const FString& Details)
{
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("result"), LiveCodingTool::OutcomeName(Outcome));

	switch (Outcome)
	{
	case ELiveCodingOutcome::Success:
		return FMCPToolResult::Success(TEXT("Live Coding compiled and patched the editor. The new code is running."), Data);
	case ELiveCodingOutcome::NoChanges:
		return FMCPToolResult::Success(TEXT("Live Coding found no changes to compile. Check that the edited files were saved and belong to a module of this project."), Data);
	case ELiveCodingOutcome::Failure:
	{
		FMCPToolResult Result = FMCPToolResult::Error(TEXT("Live Coding compile failed. Fix the errors and run live_coding again.\n\n") + Details);
		Result.Data = Data;
		return Result;
	}
	case ELiveCodingOutcome::Cancelled:
		return FMCPToolResult::Error(TEXT("The Live Coding compile was cancelled."));
	case ELiveCodingOutcome::StillCompiling:
		return FMCPToolResult::Error(TEXT("A Live Coding compile is already running. Wait for it to finish and try again."));
	case ELiveCodingOutcome::NotStarted:
		return FMCPToolResult::Error(TEXT("Live Coding could not start") + (Details.IsEmpty() ? FString(TEXT(".")) : TEXT(": ") + Details)
			+ TEXT(" Ask the user to close the editor and build from the IDE instead."));
	default:
		return FMCPToolResult::Error(TEXT("Live Coding is only available in the Windows editor. Ask the user to build from the IDE."));
	}
}

FMCPToolResult FMCPTool_LiveCoding::ExecuteCompile()
{
#if WITH_LIVE_CODING
	ILiveCodingModule* LiveCoding = FModuleManager::GetModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME);
	if (!LiveCoding)
	{
		return MakeCompileResult(ELiveCodingOutcome::Unavailable, FString());
	}
	if (!LiveCoding->IsEnabledForSession() && !LiveCoding->CanEnableForSession())
	{
		return MakeCompileResult(ELiveCodingOutcome::NotStarted, LiveCoding->GetEnableErrorText().ToString());
	}
	if (LiveCoding->IsCompiling())
	{
		return MakeCompileResult(ELiveCodingOutcome::StillCompiling, FString());
	}

	UE_LOG(LogUnrealClaude, Log, TEXT("live_coding: starting a Live Coding compile"));

	// Claude gets the errors in the result, so the "ask Claude for help" toast would be noise
	FClaudeLogCapture& LogCapture = FClaudeLogCapture::Get();
	LogCapture.SetToolCompileActive(true);
	ELiveCodingCompileResult CompileResult = ELiveCodingCompileResult::Failure;
	LiveCoding->Compile(ELiveCodingCompileFlags::WaitForCompletion, &CompileResult);
	LogCapture.SetToolCompileActive(false);

	switch (CompileResult)
	{
	case ELiveCodingCompileResult::Success:
		return MakeCompileResult(ELiveCodingOutcome::Success, FString());
	case ELiveCodingCompileResult::NoChanges:
		return MakeCompileResult(ELiveCodingOutcome::NoChanges, FString());
	case ELiveCodingCompileResult::Cancelled:
		return MakeCompileResult(ELiveCodingOutcome::Cancelled, FString());
	case ELiveCodingCompileResult::CompileStillActive:
		return MakeCompileResult(ELiveCodingOutcome::StillCompiling, FString());
	case ELiveCodingCompileResult::NotStarted:
		return MakeCompileResult(ELiveCodingOutcome::NotStarted, LiveCoding->GetEnableErrorText().ToString());
	default:
		return MakeCompileResult(ELiveCodingOutcome::Failure, LogCapture.BuildLiveCodingContext().PromptContext);
	}
#else
	return MakeCompileResult(ELiveCodingOutcome::Unavailable, FString());
#endif
}

FMCPToolResult FMCPTool_LiveCoding::ExecuteStatus()
{
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
#if WITH_LIVE_CODING
	ILiveCodingModule* LiveCoding = FModuleManager::GetModulePtr<ILiveCodingModule>(LIVE_CODING_MODULE_NAME);
	if (!LiveCoding)
	{
		return MakeCompileResult(ELiveCodingOutcome::Unavailable, FString());
	}
	const bool bEnabled = LiveCoding->IsEnabledForSession();
	const bool bCanEnable = bEnabled || LiveCoding->CanEnableForSession();
	Data->SetBoolField(TEXT("available"), true);
	Data->SetBoolField(TEXT("enabled"), bEnabled);
	Data->SetBoolField(TEXT("can_enable"), bCanEnable);
	Data->SetBoolField(TEXT("compiling"), LiveCoding->IsCompiling());

	FString Message;
	if (LiveCoding->IsCompiling())
	{
		Message = TEXT("Live Coding is compiling right now.");
	}
	else if (bEnabled)
	{
		Message = TEXT("Live Coding is enabled. Use operation compile after saving C++ changes.");
	}
	else if (bCanEnable)
	{
		Message = TEXT("Live Coding is off for this session; compile will turn it on.");
	}
	else
	{
		const FString Reason = LiveCoding->GetEnableErrorText().ToString();
		Data->SetStringField(TEXT("reason"), Reason);
		Message = TEXT("Live Coding can't be used in this session") + (Reason.IsEmpty() ? FString(TEXT(".")) : TEXT(": ") + Reason);
	}
	return FMCPToolResult::Success(Message, Data);
#else
	Data->SetBoolField(TEXT("available"), false);
	return FMCPToolResult::Success(TEXT("Live Coding is not available in this build (Windows editor only)."), Data);
#endif
}
