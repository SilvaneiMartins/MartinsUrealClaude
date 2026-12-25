// Copyright Silvanei Martins. Todos os direitos reservados.

#include "UnrealClaudeStyle.h"
#include "Brushes/SlateImageBrush.h"
#include "Interfaces/IPluginManager.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"

namespace
{
	const FName StyleName("UnrealClaudeStyle");
	const FName IconName("UnrealClaude.Icon");
	const FName SmallIconName("UnrealClaude.Icon.Small");
}

TSharedPtr<FSlateStyleSet> FUnrealClaudeStyle::StyleSet;

void FUnrealClaudeStyle::Register()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UnrealClaude"));
	if (StyleSet.IsValid() || !Plugin.IsValid())
	{
		return;
	}
	StyleSet = MakeShared<FSlateStyleSet>(StyleName);
	StyleSet->SetContentRoot(Plugin->GetBaseDir() / TEXT("Resources/Icons"));
	const FString IconPath = StyleSet->RootToContentDir(TEXT("MartinsClaude"), TEXT(".svg"));
	StyleSet->Set(IconName, new FSlateVectorImageBrush(IconPath, FVector2f(20.0f, 20.0f)));
	StyleSet->Set(SmallIconName, new FSlateVectorImageBrush(IconPath, FVector2f(16.0f, 16.0f)));
	FSlateStyleRegistry::RegisterSlateStyle(*StyleSet);
}

void FUnrealClaudeStyle::Unregister()
{
	if (StyleSet.IsValid())
	{
		FSlateStyleRegistry::UnRegisterSlateStyle(*StyleSet);
		StyleSet.Reset();
	}
}

FSlateIcon FUnrealClaudeStyle::GetIcon()
{
	return FSlateIcon(StyleName, IconName, SmallIconName);
}
