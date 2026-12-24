// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "ClaudeFileDiff.h"

/**
 * Modal "Permitir / Permitir sempre nesta sessão / Negar" dialog shared by script execution and
 * destructive MCP tools. "Sempre nesta sessão" lasts until the editor closes and is remembered per
 * SessionKey (e.g. "script.python", "delete_actors", "asset.delete").
 * Must be called on the game thread.
 */
class FClaudeApprovalDialog
{
public:
	struct FRequest
	{
		/** Window title */
		FText Title;

		/** Bold line at the top, e.g. "O Claude quer excluir atores do nível." */
		FText Headline;

		/** What exactly will happen (wrapped text) */
		FString Details;

		/** Optional monospace block (script source, parameters) */
		FString Preview;

		/** Key remembered by "Permitir sempre nesta sessão"; empty hides that button */
		FString SessionKey;

		/** Short name of what "sempre" covers, shown on the button tooltip */
		FText SessionScope;

		/** File edit shown as a colored line diff instead of Preview */
		TSharedPtr<FClaudeFileDiff::FPreview> Diff;

		/** Button labels; empty uses "Permitir" / "Negar" */
		FText AllowLabel;
		FText DenyLabel;
	};

	/** Returns true if approved (now, or earlier for the whole session) */
	static bool Request(const FRequest& Request);

	/**
	 * Gate for destructive MCP tools, called before the tool runs. Returns true when the call
	 * needs no approval or the user allowed it; otherwise fills OutError for the tool result.
	 */
	static bool ApproveTool(const FString& ToolName, const TSharedRef<FJsonObject>& Params, FString& OutError);

	/**
	 * Gate for Claude Code's own tools (Write, Edit, MultiEdit, NotebookEdit, Bash), called from the
	 * PreToolUse hook. Returns true when allowed; otherwise fills OutReason for the CLI.
	 */
	static bool ApproveCliTool(const FString& ToolName, const TSharedPtr<FJsonObject>& ToolInput, FString& OutReason);

private:
	/** Keys the user chose "Permitir sempre nesta sessão" for */
	static TSet<FString> SessionApprovals;
};
