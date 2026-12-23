// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/** Snapshot of what is selected in the editor, formatted as prompt context */
struct FEditorSelectionSnapshot
{
	/** Markdown block prepended to the next prompt */
	FString PromptContext;

	/** Short label for the composer chip and the chat bubble, e.g. "3 atores, 1 asset" */
	FString Summary;

	int32 ActorCount = 0;
	int32 AssetCount = 0;

	bool IsEmpty() const { return ActorCount == 0 && AssetCount == 0; }
};

/**
 * Captures the level selection (actors with class, transform and components) and the
 * Content Browser selection (assets) so Claude knows what "this" refers to
 */
class FEditorSelectionContext
{
public:
	static FEditorSelectionSnapshot Capture();
};
