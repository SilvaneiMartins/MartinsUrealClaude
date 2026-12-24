// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudePluginVersion.h"
#include "ClaudeCliVersion.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeSettings.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace
{
	/** A bit later than the Claude Code check, so the two notifications don't arrive together */
	constexpr float StartupDelaySeconds = 30.0f;

	const TCHAR* PluginName = TEXT("UnrealClaude");
	const TCHAR* ConfigSection = TEXT("UnrealClaude.Chat");
	const TCHAR* SkippedVersionKey = TEXT("SkippedPluginVersion");
}

FClaudePluginVersion& FClaudePluginVersion::Get()
{
	static FClaudePluginVersion Instance;
	return Instance;
}

void FClaudePluginVersion::Start()
{
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName))
	{
		InstalledVersion = Plugin->GetDescriptor().VersionName;
		Repo = ParseGitHubRepo(Plugin->GetDescriptor().DocsURL);
	}

	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	if (Settings && !Settings->bCheckForPluginUpdates)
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

void FClaudePluginVersion::Stop()
{
	if (StartupHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(StartupHandle);
		StartupHandle.Reset();
	}
}

FString FClaudePluginVersion::ParseGitHubRepo(const FString& Url)
{
	FString Path = Url.TrimStartAndEnd();
	if (!Path.RemoveFromStart(TEXT("https://github.com/")) && !Path.RemoveFromStart(TEXT("http://github.com/")))
	{
		return FString();
	}

	TArray<FString> Parts;
	Path.ParseIntoArray(Parts, TEXT("/"));
	if (Parts.Num() < 2)
	{
		return FString();
	}
	Parts[1].RemoveFromEnd(TEXT(".git"));
	return Parts[0] + TEXT("/") + Parts[1];
}

FString FClaudePluginVersion::TagToVersion(const FString& Tag)
{
	FString Version = Tag.TrimStartAndEnd();
	if (Version.StartsWith(TEXT("v"), ESearchCase::IgnoreCase))
	{
		Version.RightChopInline(1);
	}
	return Version;
}

bool FClaudePluginVersion::ParseLatestRelease(const FString& Json, FString& OutVersion, FString& OutUrl)
{
	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	FString Tag;
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid() || !Object->TryGetStringField(TEXT("tag_name"), Tag))
	{
		return false;
	}
	OutVersion = TagToVersion(Tag);
	Object->TryGetStringField(TEXT("html_url"), OutUrl);
	return !OutVersion.IsEmpty();
}

bool FClaudePluginVersion::IsUpdateAvailable() const
{
	return !InstalledVersion.IsEmpty() && !LatestVersion.IsEmpty() && FClaudeCliVersion::CompareVersions(InstalledVersion, LatestVersion) < 0;
}

void FClaudePluginVersion::Refresh(bool bNotify)
{
	if (bIsChecking || Repo.IsEmpty())
	{
		return;
	}
	bIsChecking = true;

	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(FString::Printf(TEXT("https://api.github.com/repos/%s/releases/latest"), *Repo));
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Accept"), TEXT("application/vnd.github+json"));
	Request->SetHeader(TEXT("User-Agent"), TEXT("MartinsUnrealClaude"));
	Request->SetTimeout(15.0f);
	Request->OnProcessRequestComplete().BindLambda([this, bNotify](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
	{
		// HTTP completion runs on the game thread
		bIsChecking = false;

		FString Latest;
		FString Url;
		if (bConnected && Response.IsValid() && Response->GetResponseCode() == 200)
		{
			ParseLatestRelease(Response->GetContentAsString(), Latest, Url);
		}
		else
		{
			// 404 means the repository has no published release yet
			UE_LOG(LogUnrealClaude, Log, TEXT("Could not fetch the latest plugin release from GitHub (%s)"),
				Response.IsValid() ? *FString::Printf(TEXT("HTTP %d"), Response->GetResponseCode()) : TEXT("offline?"));
		}
		LatestVersion = Latest;
		ReleaseUrl = Url;

		UE_LOG(LogUnrealClaude, Log, TEXT("Martins Unreal Claude version: installed=%s latest=%s"),
			InstalledVersion.IsEmpty() ? TEXT("?") : *InstalledVersion, LatestVersion.IsEmpty() ? TEXT("?") : *LatestVersion);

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
	});
	Request->ProcessRequest();
}

void FClaudePluginVersion::OpenReleasePage() const
{
	const FString Url = !ReleaseUrl.IsEmpty() ? ReleaseUrl
		: !Repo.IsEmpty() ? FString::Printf(TEXT("https://github.com/%s/releases"), *Repo)
		: FString();
	if (!Url.IsEmpty())
	{
		FPlatformProcess::LaunchURL(*Url, nullptr, nullptr);
	}
}

void FClaudePluginVersion::ShowUpdateNotification()
{
	FNotificationInfo Info(FText::Format(LOCTEXT("PluginUpdateAvailable", "Nova versão do Martins Unreal Claude: {0}"), FText::FromString(LatestVersion)));
	Info.SubText = FText::Format(LOCTEXT("PluginUpdateSub", "Instalada: {0}. Veja as novidades e baixe a versão nova no GitHub."), FText::FromString(InstalledVersion));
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
		LOCTEXT("PluginUpdateOpen", "Ver novidades"),
		LOCTEXT("PluginUpdateOpenTip", "Abre a página da release no GitHub"),
		FSimpleDelegate::CreateLambda([this, Dismiss]()
		{
			Dismiss();
			OpenReleasePage();
		}),
		SNotificationItem::CS_None));

	const FString Latest = LatestVersion;
	Info.ButtonDetails.Add(FNotificationButtonInfo(
		LOCTEXT("PluginUpdateSkip", "Não avisar desta versão"),
		LOCTEXT("PluginUpdateSkipTip", "Volta a avisar quando sair uma versão mais nova"),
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

#undef LOCTEXT_NAMESPACE
