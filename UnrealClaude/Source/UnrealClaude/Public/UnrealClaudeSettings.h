// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UnrealClaudeSettings.generated.h"

/**
 * Project-level settings for the UnrealClaude plugin.
 *
 * Edit in: Project Settings -> Plugins -> Unreal Claude.
 * Stored in: Config/DefaultEditor.ini under [/Script/UnrealClaude.UnrealClaudeSettings].
 */
UCLASS(Config=Editor, DefaultConfig, meta=(DisplayName="Unreal Claude"))
class UNREALCLAUDE_API UUnrealClaudeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UUnrealClaudeSettings() = default;

	/**
	 * Auto-approve all script execution requests instead of showing the per-call permission dialog.
	 *
	 * When OFF (default), every Python / C++ / Console / Editor Utility script triggered through the
	 * MCP bridge or the in-editor Claude Assistant chat must be approved by the user via a modal dialog.
	 * That is the safest default and matches the existing behaviour.
	 *
	 * Turn ON to opt into a "trusted" workflow where the host (Claude Code session, an MCP-driven agent,
	 * or an automated test harness) drives many scripts in sequence and the per-script confirmation is
	 * the dominant friction. Approvals are skipped silently and an INFO log line is written instead so
	 * the audit trail is preserved.
	 *
	 * WARNING: enabling this means every script the connected agent submits runs immediately without
	 * human confirmation. Only enable on machines and projects where the connected agent is trusted.
	 */
	UPROPERTY(EditAnywhere, Config, Category="Scripts", meta=(DisplayName="Auto-approve script execution"))
	bool bAutoApproveScripts = false;

	/**
	 * Skip the approval dialog for destructive tool calls: delete_actors, asset delete / rename / move /
	 * reimport / set_asset_property, and material changes that edit shared assets.
	 *
	 * When OFF (default) each such call asks "Permitir / Permitir sempre nesta sessão / Negar".
	 * Approvals are logged either way.
	 */
	UPROPERTY(EditAnywhere, Config, Category="Tools", meta=(DisplayName="Auto-approve destructive tools"))
	bool bAutoApproveDestructiveTools = false;

	/**
	 * Skip the approval dialog for Claude Code's own tools: Write / Edit / MultiEdit / NotebookEdit
	 * (changing project files) and Bash (running shell commands).
	 *
	 * When OFF (default) each call asks "Permitir / Permitir sempre nesta sessão / Negar" through a
	 * PreToolUse hook that calls back into the editor. Takes effect on the next message.
	 */
	UPROPERTY(EditAnywhere, Config, Category="Tools", meta=(DisplayName="Auto-approve Claude Code file edits and commands"))
	bool bAutoApproveClaudeCodeEdits = false;

	/** Shortly after the editor starts, compare the installed Claude Code CLI with the latest release on npm and offer "claude update" when it is behind. */
	UPROPERTY(EditAnywhere, Config, Category="Claude Code", meta=(DisplayName="Check for Claude Code updates"))
	bool bCheckForClaudeCodeUpdates = true;

	/** Shortly after the editor starts, compare this plugin's version with the latest release on GitHub and link to it when there is a newer one. */
	UPROPERTY(EditAnywhere, Config, Category="Claude Code", meta=(DisplayName="Check for plugin updates"))
	bool bCheckForPluginUpdates = true;

	/** When a Live Coding compile fails, show a notification offering to open the chat with the compiler errors attached. */
	UPROPERTY(EditAnywhere, Config, Category="Errors", meta=(DisplayName="Offer help when Live Coding fails"))
	bool bOfferHelpOnLiveCodingErrors = true;

	/** When a Play In Editor session logs errors (or Blueprint runtime warnings such as "Accessed None"), offer to open the chat with them attached. */
	UPROPERTY(EditAnywhere, Config, Category="Errors", meta=(DisplayName="Offer help when PIE logs errors"))
	bool bOfferHelpOnPIEErrors = true;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

#if WITH_EDITOR
	virtual FText GetSectionText() const override { return NSLOCTEXT("UnrealClaude", "SettingsSectionText", "Unreal Claude"); }
#endif
};
