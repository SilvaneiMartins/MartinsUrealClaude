// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "ScriptTypes.h"

/**
 * Modal dialog for requesting user permission before script execution.
 * Implements the principle of least privilege for Claude-generated scripts.
 * Uses FClaudeApprovalDialog, so "Permitir sempre nesta sessão" is remembered per script type.
 */
class FScriptPermissionDialog
{
public:
	/**
	 * Show a modal permission dialog for script execution.
	 * Must be called from the game thread.
	 *
	 * @param ScriptPreview The script content to display for review
	 * @param Type The type of script being executed
	 * @param Description Human-readable description of what the script does
	 * @return true if user approved (now or earlier in this editor session), false if denied or error
	 */
	static bool Show(
		const FString& ScriptPreview,
		EScriptType Type,
		const FString& Description);
};
