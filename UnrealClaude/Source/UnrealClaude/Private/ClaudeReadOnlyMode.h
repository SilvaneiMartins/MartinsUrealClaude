// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/**
 * "Somente leitura": Claude may look but not change anything. While enabled, only MCP tools annotated
 * read-only are listed and run (any client, any path including task_submit), and the chat's Claude Code
 * requests get Read/Grep/Glob only. Saved per user and project.
 */
class FClaudeReadOnlyMode
{
public:
	static bool IsEnabled();
	static void SetEnabled(bool bEnabled);

	/** True when a tool may run now: the mode is off, or the tool only reads */
	static bool AllowsTool(bool bToolIsReadOnly);

	/** Error returned to Claude for a tool blocked by the mode */
	static FString MakeBlockedError(const FString& ToolName);

	/** Claude Code tools the chat allows / blocks while the mode is on */
	static const TArray<FString>& GetCliAllowedTools();
	static const TArray<FString>& GetCliBlockedTools();

	/** Appended to the system prompt while the mode is on, so Claude doesn't plan changes it can't make */
	static FString GetSystemPromptNote();
};
