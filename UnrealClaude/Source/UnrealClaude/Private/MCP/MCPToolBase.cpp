// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPToolBase.h"
#include "Misc/PackageName.h"
#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "EngineUtils.h"

TOptional<FMCPToolResult> FMCPToolBase::ValidateEditorContext(UWorld*& OutWorld) const
{
	OutWorld = nullptr;

	if (!GEditor)
	{
		return FMCPToolResult::Error(TEXT("Editor not available"));
	}

	OutWorld = GEditor->GetEditorWorldContext().World();
	if (!OutWorld)
	{
		return FMCPToolResult::Error(TEXT("No active world"));
	}

	return TOptional<FMCPToolResult>();
}

AActor* FMCPToolBase::FindActorByNameOrLabel(UWorld* World, const FString& NameOrLabel) const
{
	if (!World || NameOrLabel.IsEmpty())
	{
		return nullptr;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor && (Actor->GetName() == NameOrLabel || Actor->GetActorLabel() == NameOrLabel))
		{
			return Actor;
		}
	}

	return nullptr;
}

void FMCPToolBase::MarkWorldDirty(UWorld* World) const
{
	if (World)
	{
		World->MarkPackageDirty();
	}
}

void FMCPToolBase::MarkActorDirty(AActor* Actor) const
{
	if (Actor)
	{
		Actor->MarkPackageDirty();
		if (UWorld* World = Actor->GetWorld())
		{
			World->MarkPackageDirty();
		}
	}
}

bool FMCPToolBase::ValidateNewAsset(const TSharedRef<FJsonObject>& Params, const FString& DefaultFolder, FString& OutAssetName,
	FString& OutPackageName, TOptional<FMCPToolResult>& OutError) const
{
	if (!ExtractRequiredString(Params, TEXT("asset_name"), OutAssetName, OutError))
	{
		return false;
	}
	FText NameError;
	if (!FName::IsValidXName(OutAssetName, INVALID_OBJECTNAME_CHARACTERS INVALID_LONGPACKAGE_CHARACTERS, &NameError))
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("Invalid asset name '%s': %s"), *OutAssetName, *NameError.ToString()));
		return false;
	}

	FString PackagePath = ExtractOptionalString(Params, TEXT("package_path"), DefaultFolder);
	if (!ValidateBlueprintPathParam(PackagePath, OutError))
	{
		return false;
	}
	PackagePath.RemoveFromEnd(TEXT("/"));
	OutPackageName = PackagePath / OutAssetName;

	if (FPackageName::DoesPackageExist(OutPackageName) || FindObject<UObject>(nullptr, *(OutPackageName + TEXT(".") + OutAssetName)))
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("An asset already exists at %s"), *OutPackageName));
		return false;
	}
	return true;
}
