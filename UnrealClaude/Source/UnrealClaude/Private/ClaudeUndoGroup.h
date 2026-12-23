// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/**
 * Groups every editor change Claude makes during one chat response into a single undo step,
 * so one Ctrl+Z reverts the whole response.
 *
 * The chat panel brackets each response with BeginResponse / EndResponse. The transaction itself
 * opens lazily on the first modifying tool call, so read-only responses leave no undo entry.
 * Tool calls outside a response (Quick Ask, external MCP clients) get one undo step per tool.
 * All methods must be called on the game thread.
 */
class FClaudeUndoGroup
{
public:
	static FClaudeUndoGroup& Get();

	/** A chat response started; Prompt names the undo entry */
	void BeginResponse(const FString& Prompt);

	/** The response finished or was cancelled: close the transaction if one was opened */
	void EndResponse();

	/** RAII scope around one tool execution (see FMCPToolRegistry::ExecuteTool) */
	class FToolScope
	{
	public:
		FToolScope(const FString& ToolName, bool bReadOnly);
		~FToolScope();

	private:
		/** True when this scope opened a per-tool transaction it must end */
		bool bOwnsTransaction = false;
	};

private:
	/** Open the response transaction if it isn't open (or was purged by an undo buffer reset) */
	void EnsureGroupOpen();

	/** End the response transaction if it is still open */
	void CloseGroup();

	bool bResponseActive = false;
	bool bGroupOpen = false;
	FText GroupDescription;
};
