// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeCliVersion.h"
#include "ClaudeLanguage.h"
#include "ClaudeAuthManager.h"
#include "ClaudeCodeRunner.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeSettings.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/ConfigCacheIni.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace
{
	/** Wait a bit after startup so the check never competes with the editor loading */
	constexpr float StartupDelaySeconds = 20.0f;

	/** After "Atualizar": poll `claude --version` this often, for this long */
	constexpr float UpdatePollIntervalSeconds = 10.0f;
	constexpr double UpdatePollTimeoutSeconds = 600.0;

	const TCHAR* LatestVersionUrl = TEXT("https://registry.npmjs.org/@anthropic-ai/claude-code/latest");
	const TCHAR* ConfigSection = TEXT("UnrealClaude.Chat");
	const TCHAR* SkippedVersionKey = TEXT("SkippedClaudeCodeVersion");
}

FClaudeCliVersion& FClaudeCliVersion::Get()
{
	static FClaudeCliVersion Instance;
	return Instance;
}

void FClaudeCliVersion::Start()
{
	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	if (Settings && !Settings->bCheckForClaudeCodeUpdates)
	{
		return;
	}

	StartupHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
	{
		StartupHandle.Reset();
		Refresh(true);
		return false;
	}), StartupDelaySeconds);
}

void FClaudeCliVersion::Stop()
{
	if (StartupHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(StartupHandle);
		StartupHandle.Reset();
	}
	if (UpdatePollHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(UpdatePollHandle);
		UpdatePollHandle.Reset();
	}
}

FString FClaudeCliVersion::ParseVersionOutput(const FString& Output)
{
	// First token that starts with a digit and contains a dot: "2.1.312 (Claude Code)" -> "2.1.312"
	TArray<FString> Tokens;
	Output.ParseIntoArrayWS(Tokens);
	for (const FString& Token : Tokens)
	{
		if (Token.Len() > 0 && FChar::IsDigit(Token[0]) && Token.Contains(TEXT(".")))
		{
			return Token;
		}
	}
	return FString();
}

int32 FClaudeCliVersion::CompareVersions(const FString& A, const FString& B)
{
	// Pre-release suffixes ("2.1.0-beta") are ignored: only the numeric core is compared
	auto Parts = [](const FString& Version)
	{
		FString Core = Version;
		int32 DashIndex;
		if (Core.FindChar(TEXT('-'), DashIndex))
		{
			Core.LeftInline(DashIndex);
		}
		TArray<FString> Strings;
		Core.ParseIntoArray(Strings, TEXT("."));
		TArray<int32> Numbers;
		for (const FString& S : Strings)
		{
			Numbers.Add(S.IsNumeric() ? FCString::Atoi(*S) : 0);
		}
		return Numbers;
	};

	const TArray<int32> PartsA = Parts(A);
	const TArray<int32> PartsB = Parts(B);
	for (int32 i = 0; i < FMath::Max(PartsA.Num(), PartsB.Num()); ++i)
	{
		const int32 NumA = PartsA.IsValidIndex(i) ? PartsA[i] : 0;
		const int32 NumB = PartsB.IsValidIndex(i) ? PartsB[i] : 0;
		if (NumA != NumB)
		{
			return NumA < NumB ? -1 : 1;
		}
	}
	return 0;
}

bool FClaudeCliVersion::IsUpdateAvailable() const
{
	return !InstalledVersion.IsEmpty() && !LatestVersion.IsEmpty() && CompareVersions(InstalledVersion, LatestVersion) < 0;
}

void FClaudeCliVersion::Refresh(bool bNotify)
{
	if (bIsChecking)
	{
		return;
	}

	const FString ClaudePath = FClaudeCodeRunner::GetClaudePath();
	if (ClaudePath.IsEmpty())
	{
		// The toolbar already shows "CLI não encontrada"
		return;
	}

	bIsChecking = true;
	PendingResults = 2;

	Async(EAsyncExecution::ThreadPool, [this, ClaudePath, bNotify]()
	{
		FString StdOut;
		FString StdErr;
		int32 ReturnCode = -1;
		FPlatformProcess::ExecProcess(*ClaudePath, TEXT("--version"), &ReturnCode, &StdOut, &StdErr);
		const FString Version = ParseVersionOutput(StdOut);

		AsyncTask(ENamedThreads::GameThread, [this, Version, bNotify]()
		{
			InstalledVersion = Version;
			OnCheckFinished(bNotify);
		});
	});

	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(LatestVersionUrl);
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	Request->SetTimeout(15.0f);
	Request->OnProcessRequestComplete().BindLambda([this, bNotify](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		FString Latest;
		if (bConnected && Response.IsValid() && Response->GetResponseCode() == 200)
		{
			TSharedPtr<FJsonObject> Json;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
			if (FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid())
			{
				Json->TryGetStringField(TEXT("version"), Latest);
			}
		}
		if (Latest.IsEmpty())
		{
			UE_LOG(LogUnrealClaude, Log, TEXT("Could not fetch the latest Claude Code version from npm (offline?)"));
		}

		// HTTP completion runs on the game thread
		LatestVersion = Latest;
		OnCheckFinished(bNotify);
	});
	Request->ProcessRequest();
}

void FClaudeCliVersion::OnCheckFinished(bool bNotify)
{
	if (--PendingResults > 0)
	{
		return;
	}
	bIsChecking = false;

	UE_LOG(LogUnrealClaude, Log, TEXT("Claude Code CLI version: installed=%s latest=%s"),
		InstalledVersion.IsEmpty() ? TEXT("?") : *InstalledVersion,
		LatestVersion.IsEmpty() ? TEXT("?") : *LatestVersion);

	if (!bNotify || !IsUpdateAvailable())
	{
		return;
	}

	FString Skipped;
	if (GConfig)
	{
		GConfig->GetString(ConfigSection, SkippedVersionKey, Skipped, GEditorPerProjectIni);
	}
	if (Skipped != LatestVersion)
	{
		ShowUpdateNotification();
	}
}

void FClaudeCliVersion::ShowUpdateNotification()
{
	FNotificationInfo Info(FText::Format(LOCTEXT("CliUpdateAvailable", "Atualização do Claude Code disponível: {0}"), FText::FromString(LatestVersion)));
	Info.SubText = FText::Format(LOCTEXT("CliUpdateSub", "Instalada: {0}. Versões novas trazem correções e os modelos mais recentes."), FText::FromString(InstalledVersion));
	Info.ExpireDuration = 20.0f;
	Info.bFireAndForget = true;
	Info.bUseSuccessFailIcons = false;

	// The buttons need the item to dismiss it, but the item only exists after AddNotification
	TSharedPtr<TWeakPtr<SNotificationItem>> ItemRef = MakeShared<TWeakPtr<SNotificationItem>>();
	auto Dismiss = [ItemRef]()
	{
		if (TSharedPtr<SNotificationItem> Item = ItemRef->Pin())
		{
			Item->ExpireAndFadeout();
		}
	};

	Info.ButtonDetails.Add(FNotificationButtonInfo(
		LOCTEXT("CliUpdateNow", "Atualizar"),
		LOCTEXT("CliUpdateNowTip", "Abre um terminal com 'claude update'"),
		FSimpleDelegate::CreateLambda([this, Dismiss]()
		{
			Dismiss();
			LaunchUpdate();
		}),
		SNotificationItem::CS_None));

	const FString Latest = LatestVersion;
	Info.ButtonDetails.Add(FNotificationButtonInfo(
		LOCTEXT("CliUpdateSkip", "Não avisar desta versão"),
		LOCTEXT("CliUpdateSkipTip", "Volta a avisar quando sair uma versão mais nova"),
		FSimpleDelegate::CreateLambda([Dismiss, Latest]()
		{
			Dismiss();
			if (GConfig)
			{
				GConfig->SetString(ConfigSection, SkippedVersionKey, *Latest, GEditorPerProjectIni);
				GConfig->Flush(false, GEditorPerProjectIni);
			}
		}),
		SNotificationItem::CS_None));

	*ItemRef = FSlateNotificationManager::Get().AddNotification(Info);
}

void FClaudeCliVersion::LaunchUpdate()
{
	if (!FClaudeAuthManager::OpenClaudeInTerminal(TEXT("update"), CLAUDE_TEXT("CliUpdateWindow", "Claude Code - Atualizar"), TEXT("claude-update"),
		TEXT("Update finished. You can close this window and return to Unreal.")))
	{
		return;
	}

	// `claude update` replaces the binary; pick up the new version once it is there
	VersionBeforeUpdate = InstalledVersion;
	UpdatePollDeadline = FPlatformTime::Seconds() + UpdatePollTimeoutSeconds;
	if (!UpdatePollHandle.IsValid())
	{
		UpdatePollHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateRaw(this, &FClaudeCliVersion::PollAfterUpdate), UpdatePollIntervalSeconds);
	}
}

bool FClaudeCliVersion::PollAfterUpdate(float DeltaTime)
{
	if (FPlatformTime::Seconds() > UpdatePollDeadline || (!bIsChecking && InstalledVersion != VersionBeforeUpdate))
	{
		UpdatePollHandle.Reset();
		return false;
	}

	Refresh(false);
	return true;
}

#undef LOCTEXT_NAMESPACE
