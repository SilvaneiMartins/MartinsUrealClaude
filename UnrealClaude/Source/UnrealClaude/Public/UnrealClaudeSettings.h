// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "ClaudeLanguage.h"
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

	/**
	 * Model used when the chat's model picker is left on "Padrão" (--model). Empty: Claude Code's own default.
	 * Shared with everyone working on the project; each person can still pick another model in the chat.
	 */
	UPROPERTY(EditAnywhere, Config, Category="Claude Code", meta=(DisplayName="Default model", GetOptions="GetModelOptions"))
	FString DefaultModel;

	/** Effort used when the chat's effort picker is left on "Padrão" (--effort). Empty: Claude Code's own default. */
	UPROPERTY(EditAnywhere, Config, Category="Claude Code", meta=(DisplayName="Default effort", GetOptions="GetEffortOptions"))
	FString DefaultEffort;

	UFUNCTION()
	static TArray<FString> GetModelOptions();

	UFUNCTION()
	static TArray<FString> GetEffortOptions();

	/** The model to pass to the CLI: the chat's choice, else the project default (empty = CLI default) */
	static FString ResolveModel(const FString& ChosenModel);

	/** Same for the effort level */
	static FString ResolveEffort(const FString& ChosenEffort);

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

/**
 * Settings that depend on the machine, so they are kept per user instead of in the project's config.
 *
 * Edit in: Project Settings -> Plugins -> Unreal Claude (Local).
 * Stored in: Saved/Config/<Platform>/EditorPerProjectUserSettings.ini (not committed).
 */
UCLASS(Config=EditorPerProjectUserSettings, meta=(DisplayName="Unreal Claude (Local)"))
class UNREALCLAUDE_API UUnrealClaudeUserSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UUnrealClaudeUserSettings() = default;

	/**
	 * Language of the plugin's own texts (chat panel, menus, dialogs, help). Applied right away.
	 * It doesn't change the editor's language or the language Claude replies in.
	 */
	UPROPERTY(EditAnywhere, Config, Category="Panel", meta=(DisplayName="Panel language (Idioma do painel)"))
	EClaudePanelLanguage PanelLanguage = EClaudePanelLanguage::Portuguese;

	/**
	 * Claude Code CLI to run (claude.exe / claude.cmd / claude). Empty: found automatically in the
	 * native installer and npm locations and on the PATH. Use it when the CLI is installed somewhere else.
	 */
	UPROPERTY(EditAnywhere, Config, Category="Claude Code", meta=(DisplayName="Claude Code CLI path"))
	FFilePath ClaudeCliPath;

	/**
	 * Port of the editor's MCP server, used by the bridge and the approval hook (default 3000).
	 * Change it when another program already uses the port. Takes effect after restarting the editor;
	 * an MCP config written by hand (e.g. .mcp.json with UNREAL_MCP_URL) has to be updated too.
	 */
	UPROPERTY(EditAnywhere, Config, Category="MCP", meta=(DisplayName="MCP server port", ClampMin="1024", ClampMax="65535", ConfigRestartRequired="true"))
	int32 MCPServerPort = 3000;

	/** The port the MCP server listens on (the setting, or 3000 when it is out of range) */
	static uint32 GetMCPServerPort();

	/** The CLI path from the setting when it points to an existing file, else empty */
	static FString GetClaudeCliOverride();

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

#if WITH_EDITOR
	virtual FText GetSectionText() const override { return NSLOCTEXT("UnrealClaude", "UserSettingsSectionText", "Unreal Claude (Local)"); }
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif
};
