// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"

class AActor;

/** One entry of the "@" list in the composer */
struct FComposerMention
{
	enum class EKind : uint8
	{
		OpenAsset,
		Actor,
		Asset
	};

	EKind Kind = EKind::Actor;

	/** Main text, e.g. the actor label or asset name */
	FString Label;

	/** Secondary text, e.g. the class name or package path */
	FString Detail;

	/** Text inserted into the message (same format as drag and drop) */
	FString Reference;
};

/**
 * Candidates for "@" mentions: assets open in editors (Blueprints...), actors of the editor level
 * and project assets. Project assets are read from the Asset Registry once per mention (Begin) and
 * filtered in memory while the user types.
 */
class FComposerMentions
{
public:
	/** Start a mention: snapshot the project's assets */
	void Begin();

	/** Drop the snapshot */
	void End();

	/** Matches for Query (case-insensitive; prefix matches first), grouped open assets / actors / assets */
	TArray<TSharedPtr<FComposerMention>> Find(const FString& Query) const;

	/** "Ator Label (Class[, nome interno Name])" - what Claude's tools need to find the actor */
	static FString MakeActorReference(const AActor& Actor);

	/** "Asset /Game/Path.Name (Class)" */
	static FString MakeAssetReference(const FAssetData& Asset);

private:
	TArray<FAssetData> ProjectAssets;
};
