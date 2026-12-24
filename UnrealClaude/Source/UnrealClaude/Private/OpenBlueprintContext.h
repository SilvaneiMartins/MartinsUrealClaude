// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

class UBlueprint;

/**
 * The Blueprint the user is working on, as context for the next message: the composer offers an
 * "Incluir BP_Xyz" chip for the Blueprint editor that was used last
 */
class FOpenBlueprintContext
{
public:
	/** Blueprint whose editor was activated most recently; null when no Blueprint editor is open */
	static UBlueprint* FindActiveBlueprint();

	/**
	 * Markdown summary for Claude: path (for the blueprint_query tool), parent class, compile status,
	 * components, variables, functions and each graph with its events
	 */
	static FString Describe(UBlueprint* Blueprint);

	/** Chip key, one per Blueprint ("blueprint:/Game/...") */
	static FString MakeContextKey(const UBlueprint* Blueprint);
};
