// Copyright Silvanei Martins. Todos os direitos reservados.

#include "UnrealClaudeCommands.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

void FUnrealClaudeCommands::RegisterCommands()
{
	UI_COMMAND(
		OpenClaudePanel,
		"Martins Unreal Claude",
		"Open the Claude AI Assistant panel for Unreal Engine help",
		EUserInterfaceActionType::Button,
		// Ctrl+Shift+C is taken by the engine (viewport pilot camera, Details collapse all, Content Browser copy path)
		FInputChord(EModifierKey::Control | EModifierKey::Shift, EKeys::Y)
	);

	UI_COMMAND(
		QuickAsk,
		"Quick Ask Claude",
		"Quickly ask Claude a question",
		EUserInterfaceActionType::Button,
		FInputChord()
	);
}

#undef LOCTEXT_NAMESPACE
