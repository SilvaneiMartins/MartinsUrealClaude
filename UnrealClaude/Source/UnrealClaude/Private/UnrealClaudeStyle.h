// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Textures/SlateIcon.h"

class FSlateStyleSet;

/** The plugin's own icon (Resources/Icons), for the tab, menus and toolbar */
class FUnrealClaudeStyle
{
public:
	static void Register();
	static void Unregister();
	static FSlateIcon GetIcon();

private:
	static TSharedPtr<FSlateStyleSet> StyleSet;
};
