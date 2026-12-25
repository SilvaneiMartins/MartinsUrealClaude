// Copyright Silvanei Martins. Todos os direitos reservados.

#include "UnrealClaudeSettings.h"
#include "UnrealClaudeConstants.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

TArray<FString> UUnrealClaudeSettings::GetModelOptions()
{
	// Same choices as the chat's model picker; empty = Claude Code's default
	return { FString(), TEXT("opus"), TEXT("sonnet"), TEXT("haiku"), TEXT("fable") };
}

TArray<FString> UUnrealClaudeSettings::GetEffortOptions()
{
	return { FString(), TEXT("low"), TEXT("medium"), TEXT("high"), TEXT("xhigh"), TEXT("max") };
}

FString UUnrealClaudeSettings::ResolveModel(const FString& ChosenModel)
{
	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	return ChosenModel.IsEmpty() && Settings ? Settings->DefaultModel.TrimStartAndEnd() : ChosenModel;
}

FString UUnrealClaudeSettings::ResolveEffort(const FString& ChosenEffort)
{
	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	return ChosenEffort.IsEmpty() && Settings ? Settings->DefaultEffort.TrimStartAndEnd() : ChosenEffort;
}

uint32 UUnrealClaudeUserSettings::GetMCPServerPort()
{
	const UUnrealClaudeUserSettings* Settings = GetDefault<UUnrealClaudeUserSettings>();
	if (Settings && Settings->MCPServerPort >= 1024 && Settings->MCPServerPort <= 65535)
	{
		return static_cast<uint32>(Settings->MCPServerPort);
	}
	return UnrealClaudeConstants::MCPServer::DefaultPort;
}

FString UUnrealClaudeUserSettings::GetClaudeCliOverride()
{
	const UUnrealClaudeUserSettings* Settings = GetDefault<UUnrealClaudeUserSettings>();
	if (!Settings || Settings->ClaudeCliPath.FilePath.TrimStartAndEnd().IsEmpty())
	{
		return FString();
	}
	const FString Path = FPaths::ConvertRelativePathToFull(Settings->ClaudeCliPath.FilePath.TrimStartAndEnd().TrimQuotes());
	return IFileManager::Get().FileExists(*Path) ? Path : FString();
}

#if WITH_EDITOR
void UUnrealClaudeUserSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UUnrealClaudeUserSettings, PanelLanguage))
	{
		FClaudeLanguage::Apply(PanelLanguage);
	}
}
#endif
