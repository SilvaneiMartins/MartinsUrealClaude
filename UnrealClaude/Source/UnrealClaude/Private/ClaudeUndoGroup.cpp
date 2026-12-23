// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeUndoGroup.h"
#include "UnrealClaudeModule.h"
#include "Editor.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace
{
	const TCHAR* UndoContext = TEXT("UnrealClaude");

	/** Tools that must never run inside an open transaction */
	bool IsUngroupedTool(const FString& ToolName)
	{
		// Loading a level resets the undo buffer; the task_* tools only manage the async queue
		return ToolName == TEXT("open_level") || ToolName.StartsWith(TEXT("task_"));
	}
}

FClaudeUndoGroup& FClaudeUndoGroup::Get()
{
	static FClaudeUndoGroup Instance;
	return Instance;
}

void FClaudeUndoGroup::BeginResponse(const FString& Prompt)
{
	check(IsInGameThread());

	// A response that never ended (e.g. panel closed mid-stream) must not leak its transaction
	CloseGroup();

	FString Title = Prompt.TrimStartAndEnd().Replace(TEXT("\n"), TEXT(" "));
	if (Title.Len() > 60)
	{
		Title = Title.Left(57) + TEXT("...");
	}
	GroupDescription = FText::Format(LOCTEXT("UndoGroupTitle", "Claude: {0}"), FText::FromString(Title));
	bResponseActive = true;
}

void FClaudeUndoGroup::EndResponse()
{
	check(IsInGameThread());
	CloseGroup();
	bResponseActive = false;
}

void FClaudeUndoGroup::EnsureGroupOpen()
{
	if (!GEditor)
	{
		return;
	}
	// A level load or console "open" purges the undo buffer, including our open transaction;
	// start a fresh one so later changes in the same response stay undoable
	if (bGroupOpen && !GEditor->IsTransactionActive())
	{
		bGroupOpen = false;
	}
	if (!bGroupOpen)
	{
		GEditor->BeginTransaction(UndoContext, GroupDescription, nullptr);
		bGroupOpen = true;
		UE_LOG(LogUnrealClaude, Log, TEXT("Undo group opened: %s"), *GroupDescription.ToString());
	}
}

void FClaudeUndoGroup::CloseGroup()
{
	if (!bGroupOpen)
	{
		return;
	}
	bGroupOpen = false;
	if (GEditor && GEditor->IsTransactionActive())
	{
		GEditor->EndTransaction();
		UE_LOG(LogUnrealClaude, Log, TEXT("Undo group closed: %s"), *GroupDescription.ToString());
	}
}

FClaudeUndoGroup::FToolScope::FToolScope(const FString& ToolName, bool bReadOnly)
{
	check(IsInGameThread());

	if (bReadOnly || !GEditor)
	{
		return;
	}

	FClaudeUndoGroup& Group = FClaudeUndoGroup::Get();
	if (IsUngroupedTool(ToolName))
	{
		// Changes made before the level switch become their own undo step
		Group.CloseGroup();
		return;
	}

	if (Group.bResponseActive)
	{
		Group.EnsureGroupOpen();
	}
	else
	{
		GEditor->BeginTransaction(UndoContext,
			FText::Format(LOCTEXT("UndoToolTitle", "Claude: {0}"), FText::FromString(ToolName)), nullptr);
		bOwnsTransaction = true;
	}
}

FClaudeUndoGroup::FToolScope::~FToolScope()
{
	if (bOwnsTransaction && GEditor && GEditor->IsTransactionActive())
	{
		GEditor->EndTransaction();
	}
}

#undef LOCTEXT_NAMESPACE
