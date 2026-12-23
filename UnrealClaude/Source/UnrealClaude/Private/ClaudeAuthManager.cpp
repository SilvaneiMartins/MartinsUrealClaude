// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeAuthManager.h"
#include "ClaudeCodeRunner.h"
#include "UnrealClaudeModule.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

namespace
{
	/** Seconds between status checks while waiting for the user to finish logging in */
	constexpr float LoginPollIntervalSeconds = 3.0f;

	/** Give up polling after this long (the user can still press "check again") */
	constexpr double LoginPollTimeoutSeconds = 300.0;
}

FClaudeAuthManager& FClaudeAuthManager::Get()
{
	static FClaudeAuthManager Instance;
	return Instance;
}

FClaudeAuthManager::~FClaudeAuthManager() = default;

FClaudeAuthStatus FClaudeAuthManager::ParseStatusJson(const FString& Output, int32 ReturnCode)
{
	FClaudeAuthStatus Result;
	Result.bChecked = true;

	// The CLI may print warnings before the JSON object; parse from the first brace
	const int32 JsonStart = Output.Find(TEXT("{"));
	TSharedPtr<FJsonObject> JsonObj;
	if (JsonStart != INDEX_NONE)
	{
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Output.Mid(JsonStart));
		FJsonSerializer::Deserialize(Reader, JsonObj);
	}

	if (!JsonObj.IsValid())
	{
		Result.bLoggedIn = false;
		Result.Error = Output.TrimStartAndEnd();
		if (Result.Error.IsEmpty())
		{
			Result.Error = FString::Printf(TEXT("claude auth status exited with code %d"), ReturnCode);
		}
		return Result;
	}

	JsonObj->TryGetBoolField(TEXT("loggedIn"), Result.bLoggedIn);
	JsonObj->TryGetStringField(TEXT("authMethod"), Result.AuthMethod);
	JsonObj->TryGetStringField(TEXT("email"), Result.Email);
	JsonObj->TryGetStringField(TEXT("subscriptionType"), Result.SubscriptionType);
	return Result;
}

void FClaudeAuthManager::RefreshStatus()
{
	if (bIsChecking)
	{
		return;
	}

	const FString ClaudePath = FClaudeCodeRunner::GetClaudePath();
	if (ClaudePath.IsEmpty())
	{
		Status = FClaudeAuthStatus();
		Status.bChecked = true;
		Status.Error = TEXT("Claude CLI not found");
		return;
	}

	bIsChecking = true;

	Async(EAsyncExecution::ThreadPool, [ClaudePath]()
	{
		FString StdOut;
		FString StdErr;
		int32 ReturnCode = -1;
		FPlatformProcess::ExecProcess(*ClaudePath, TEXT("auth status --json"), &ReturnCode, &StdOut, &StdErr);

		FClaudeAuthStatus NewStatus = ParseStatusJson(StdOut.IsEmpty() ? StdErr : StdOut, ReturnCode);

		AsyncTask(ENamedThreads::GameThread, [NewStatus]()
		{
			FClaudeAuthManager& Manager = FClaudeAuthManager::Get();
			Manager.Status = NewStatus;
			Manager.bIsChecking = false;

			UE_LOG(LogUnrealClaude, Log, TEXT("Claude auth status: loggedIn=%d method=%s subscription=%s"),
				NewStatus.bLoggedIn, *NewStatus.AuthMethod, *NewStatus.SubscriptionType);
		});
	});
}

bool FClaudeAuthManager::OpenClaudeInTerminal(const FString& Args, const FString& Title, const FString& ScriptName, const FString& DoneMessage)
{
	const FString ClaudePath = FClaudeCodeRunner::GetClaudePath();
	if (ClaudePath.IsEmpty())
	{
		return false;
	}

	// A small script keeps quoting simple on every platform
	const FString ScriptDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UnrealClaude")));
	IFileManager::Get().MakeDirectory(*ScriptDir, true);

#if PLATFORM_WINDOWS
	const FString ScriptPath = FPaths::Combine(ScriptDir, ScriptName + TEXT(".cmd"));
	const FString Script = FString::Printf(
		TEXT("@echo off\r\ntitle %s\r\n\"%s\" %s\r\necho.\r\necho %s\r\npause\r\n"),
		*Title, *FPaths::ConvertRelativePathToFull(ClaudePath).Replace(TEXT("/"), TEXT("\\")), *Args, *DoneMessage);
	if (!FFileHelper::SaveStringToFile(Script, *ScriptPath, FFileHelper::EEncodingOptions::ForceAnsi))
	{
		return false;
	}

	const FString Params = FString::Printf(TEXT("/c start \"%s\" \"%s\""), *Title, *ScriptPath.Replace(TEXT("/"), TEXT("\\")));
	FProcHandle Proc = FPlatformProcess::CreateProc(TEXT("cmd.exe"), *Params, true, true, true, nullptr, 0, nullptr, nullptr, nullptr);
#else
	const FString ScriptPath = FPaths::Combine(ScriptDir, ScriptName + TEXT(".command"));
	const FString Script = FString::Printf(
		TEXT("#!/bin/sh\n\"%s\" %s\necho\necho \"%s\"\nread _\n"),
		*ClaudePath, *Args, *DoneMessage);
	if (!FFileHelper::SaveStringToFile(Script, *ScriptPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		return false;
	}

	int32 ChmodCode = 0;
	FPlatformProcess::ExecProcess(TEXT("/bin/chmod"), *FString::Printf(TEXT("+x \"%s\""), *ScriptPath), &ChmodCode, nullptr, nullptr);

	FProcHandle Proc;
#if PLATFORM_MAC
	// .command files open in Terminal.app
	Proc = FPlatformProcess::CreateProc(TEXT("/usr/bin/open"), *FString::Printf(TEXT("\"%s\""), *ScriptPath), true, false, false, nullptr, 0, nullptr, nullptr, nullptr);
#else
	struct FTerminal { const TCHAR* Path; const TCHAR* ExecFlag; };
	const FTerminal Terminals[] = {
		{ TEXT("/usr/bin/x-terminal-emulator"), TEXT("-e") },
		{ TEXT("/usr/bin/gnome-terminal"), TEXT("--") },
		{ TEXT("/usr/bin/konsole"), TEXT("-e") },
		{ TEXT("/usr/bin/xterm"), TEXT("-e") },
	};
	for (const FTerminal& Terminal : Terminals)
	{
		if (FPaths::FileExists(Terminal.Path))
		{
			Proc = FPlatformProcess::CreateProc(Terminal.Path, *FString::Printf(TEXT("%s \"%s\""), Terminal.ExecFlag, *ScriptPath), true, false, false, nullptr, 0, nullptr, nullptr, nullptr);
			break;
		}
	}
#endif
#endif

	if (!Proc.IsValid())
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("Failed to open a terminal. Run it manually: %s %s"), *ClaudePath, *Args);
		return false;
	}
	FPlatformProcess::CloseProc(Proc);
	return true;
}

bool FClaudeAuthManager::LaunchLogin(bool bUseConsoleAccount)
{
	// `claude auth login` is interactive (opens the browser, may ask for a code), so it runs in a visible terminal
	const FString LoginArgs = bUseConsoleAccount ? TEXT("auth login --console") : TEXT("auth login --claudeai");
	if (!OpenClaudeInTerminal(LoginArgs, TEXT("Claude Code - Login"), TEXT("claude-login"),
		TEXT("Login finished. You can close this window and return to Unreal.")))
	{
		return false;
	}

	UE_LOG(LogUnrealClaude, Log, TEXT("Launched Claude login (%s)"), *LoginArgs);

	StopLoginPolling();
	StatusBeforeLogin = Status;
	LoginPollDeadline = FPlatformTime::Seconds() + LoginPollTimeoutSeconds;
	LoginPollHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FClaudeAuthManager::PollLogin), LoginPollIntervalSeconds);
	return true;
}

bool FClaudeAuthManager::PollLogin(float DeltaTime)
{
	if (FPlatformTime::Seconds() > LoginPollDeadline)
	{
		LoginPollHandle.Reset();
		return false;
	}

	// Done once we are logged in with a different account/method than before (covers "switch account" too)
	const bool bChanged = Status.bLoggedIn && (!StatusBeforeLogin.bLoggedIn
		|| Status.Email != StatusBeforeLogin.Email
		|| Status.AuthMethod != StatusBeforeLogin.AuthMethod);
	if (bChanged)
	{
		LoginPollHandle.Reset();
		return false;
	}

	RefreshStatus();
	return true;
}

void FClaudeAuthManager::StopLoginPolling()
{
	if (LoginPollHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(LoginPollHandle);
		LoginPollHandle.Reset();
	}
}

void FClaudeAuthManager::Logout()
{
	const FString ClaudePath = FClaudeCodeRunner::GetClaudePath();
	if (ClaudePath.IsEmpty() || bIsChecking)
	{
		return;
	}

	StopLoginPolling();
	bIsChecking = true;

	Async(EAsyncExecution::ThreadPool, [ClaudePath]()
	{
		int32 ReturnCode = -1;
		FPlatformProcess::ExecProcess(*ClaudePath, TEXT("auth logout"), &ReturnCode, nullptr, nullptr);

		AsyncTask(ENamedThreads::GameThread, [ReturnCode]()
		{
			UE_LOG(LogUnrealClaude, Log, TEXT("claude auth logout exited with code %d"), ReturnCode);
			FClaudeAuthManager& Manager = FClaudeAuthManager::Get();
			Manager.bIsChecking = false;
			Manager.RefreshStatus();
		});
	});
}

FString FClaudeAuthManager::GetAccountDescription() const
{
	FString Description = !Status.Email.IsEmpty() ? Status.Email : Status.AuthMethod;
	if (!Status.SubscriptionType.IsEmpty())
	{
		Description += FString::Printf(TEXT(" (%s)"), *Status.SubscriptionType);
	}
	return Description;
}
