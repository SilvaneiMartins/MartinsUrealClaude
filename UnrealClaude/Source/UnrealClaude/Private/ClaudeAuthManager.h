// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

/** Snapshot of `claude auth status --json` */
struct FClaudeAuthStatus
{
	/** True once at least one status check has completed */
	bool bChecked = false;

	/** True if the CLI reports a usable login (subscription, console or API key) */
	bool bLoggedIn = false;

	/** Auth method reported by the CLI (e.g. "claude.ai", "console", "apiKey") */
	FString AuthMethod;

	/** Account email (may be empty for API key auth) */
	FString Email;

	/** Subscription tier (e.g. "pro", "max"), empty when not a subscription login */
	FString SubscriptionType;

	/** Error text when the status check itself failed */
	FString Error;
};

/**
 * Tracks Claude Code CLI authentication for the editor panel.
 * Wraps `claude auth status|login|logout`. All CLI calls run off the game thread;
 * state is only mutated on the game thread so Slate attribute lambdas can read it directly.
 */
class FClaudeAuthManager
{
public:
	static FClaudeAuthManager& Get();

	/** Re-run `claude auth status` in the background */
	void RefreshStatus();

	/** Open a terminal running `claude auth login` and poll until the login completes */
	bool LaunchLogin(bool bUseConsoleAccount);

	/** Run `claude auth logout` in the background, then refresh the status */
	void Logout();

	const FClaudeAuthStatus& GetStatus() const { return Status; }
	bool IsChecking() const { return bIsChecking; }
	bool IsWaitingForLogin() const { return LoginPollHandle.IsValid(); }

	/** Short human-readable account description, e.g. "you@mail.com (pro)" */
	FString GetAccountDescription() const;

	/**
	 * Open a visible terminal running `claude <Args>` (for interactive commands such as login and
	 * update). ScriptName names the helper script in Saved/UnrealClaude. Returns false if no terminal opened.
	 */
	static bool OpenClaudeInTerminal(const FString& Args, const FString& Title, const FString& ScriptName, const FString& DoneMessage);

private:
	FClaudeAuthManager() = default;
	~FClaudeAuthManager();

	bool PollLogin(float DeltaTime);
	void StopLoginPolling();

	static FClaudeAuthStatus ParseStatusJson(const FString& Output, int32 ReturnCode);

	FClaudeAuthStatus Status;
	bool bIsChecking = false;

	/** Status captured when login was launched; polling ends once the status differs */
	FClaudeAuthStatus StatusBeforeLogin;
	FTSTicker::FDelegateHandle LoginPollHandle;
	double LoginPollDeadline = 0.0;
};
