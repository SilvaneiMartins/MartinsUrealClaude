// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

/**
 * Compares this plugin's version (VersionName in UnrealClaude.uplugin) with the latest release
 * published on GitHub, in the repository named by the .uplugin DocsURL, and links to the release page
 * when the plugin is behind. Checked once per editor session, shortly after startup; "Não avisar desta
 * versão" is remembered per user in EditorPerProjectUserSettings.ini.
 */
class FClaudePluginVersion
{
public:
	static FClaudePluginVersion& Get();

	/** Schedule the startup check (skipped when the setting is off) */
	void Start();
	void Stop();

	/** Fetch the latest release again; bNotify shows the notification when behind */
	void Refresh(bool bNotify);

	/** Open the latest release page (or the repository's releases page) in the browser */
	void OpenReleasePage() const;

	bool IsChecking() const { return bIsChecking; }
	const FString& GetInstalledVersion() const { return InstalledVersion; }
	const FString& GetLatestVersion() const { return LatestVersion; }

	/** True when both versions are known and the installed one is older */
	bool IsUpdateAvailable() const;

	/** "https://github.com/Owner/Repo/..." -> "Owner/Repo"; empty when the URL isn't a GitHub repository */
	static FString ParseGitHubRepo(const FString& Url);

	/** Tag "v1.2.0" / "V1.2.0" / "1.2.0" -> "1.2.0" */
	static FString TagToVersion(const FString& Tag);

	/** GitHub "latest release" JSON -> version (from tag_name) and page URL (html_url); false when it has no tag */
	static bool ParseLatestRelease(const FString& Json, FString& OutVersion, FString& OutUrl);

private:
	FClaudePluginVersion() = default;

	void ShowUpdateNotification();

	FString InstalledVersion;
	FString LatestVersion;
	FString ReleaseUrl;
	FString Repo;
	bool bIsChecking = false;

	FTSTicker::FDelegateHandle StartupHandle;
};
