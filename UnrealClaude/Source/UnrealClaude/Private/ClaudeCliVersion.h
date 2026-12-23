// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

/**
 * Compares the installed Claude Code CLI (`claude --version`) with the latest release published
 * on npm (@anthropic-ai/claude-code) and offers `claude update` when the CLI is behind.
 * Checked once per editor session, shortly after startup; "Não avisar desta versão" is remembered
 * per user in EditorPerProjectUserSettings.ini.
 */
class FClaudeCliVersion
{
public:
	static FClaudeCliVersion& Get();

	/** Schedule the startup check (skipped when the setting is off) */
	void Start();
	void Stop();

	/** Run `claude --version` and fetch the latest version again; bNotify shows the notification when behind */
	void Refresh(bool bNotify);

	/** Open a terminal running `claude update`, then re-check until the version changes */
	void LaunchUpdate();

	bool IsChecking() const { return bIsChecking; }
	const FString& GetInstalledVersion() const { return InstalledVersion; }
	const FString& GetLatestVersion() const { return LatestVersion; }

	/** True when both versions are known and the installed one is older */
	bool IsUpdateAvailable() const;

	/** -1 / 0 / 1 comparing dotted numeric versions ("2.1.312" < "2.1.357"); non-numeric parts count as 0 */
	static int32 CompareVersions(const FString& A, const FString& B);

	/** "2.1.312 (Claude Code)" -> "2.1.312"; empty if the output has no version */
	static FString ParseVersionOutput(const FString& Output);

private:
	FClaudeCliVersion() = default;

	void OnCheckFinished(bool bNotify);
	void ShowUpdateNotification();
	bool PollAfterUpdate(float DeltaTime);

	FString InstalledVersion;
	FString LatestVersion;
	bool bIsChecking = false;

	/** Results still missing for the current check (version command + npm request) */
	int32 PendingResults = 0;

	FTSTicker::FDelegateHandle StartupHandle;
	FTSTicker::FDelegateHandle UpdatePollHandle;
	FString VersionBeforeUpdate;
	double UpdatePollDeadline = 0.0;
};
