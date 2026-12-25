// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ComposerMentions.h"
#include "ClaudeLanguage.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "UObject/ObjectRedirector.h"

namespace
{
	constexpr int32 MaxOpenAssets = 8;
	constexpr int32 MaxActors = 15;
	constexpr int32 MaxAssets = 15;

	/** Project assets are only listed once the query has this many characters (there can be thousands) */
	constexpr int32 MinQueryForAssets = 2;

	/** 0 = prefix match, 1 = substring match, INDEX_NONE = no match */
	int32 MatchRank(const FString& Text, const FString& Query)
	{
		if (Query.IsEmpty())
		{
			return 0;
		}
		const int32 Index = Text.Find(Query, ESearchCase::IgnoreCase);
		return Index == INDEX_NONE ? INDEX_NONE : (Index == 0 ? 0 : 1);
	}

	/** Keep the best-ranked matches (stable within a rank), at most Max */
	void AddRanked(TArray<TSharedPtr<FComposerMention>>& Out, TArray<TPair<int32, TSharedPtr<FComposerMention>>>& Ranked, int32 Max)
	{
		Ranked.StableSort([](const TPair<int32, TSharedPtr<FComposerMention>>& A, const TPair<int32, TSharedPtr<FComposerMention>>& B)
		{
			return A.Key < B.Key;
		});
		for (int32 i = 0; i < Ranked.Num() && i < Max; ++i)
		{
			Out.Add(Ranked[i].Value);
		}
	}

	TSharedPtr<FComposerMention> MakeAssetMention(const FAssetData& Asset, FComposerMention::EKind Kind)
	{
		TSharedPtr<FComposerMention> Mention = MakeShared<FComposerMention>();
		Mention->Kind = Kind;
		Mention->Label = Asset.AssetName.ToString();
		Mention->Detail = FString::Printf(TEXT("%s · %s"), *Asset.AssetClassPath.GetAssetName().ToString(), *Asset.PackagePath.ToString());
		Mention->Reference = FComposerMentions::MakeAssetReference(Asset);
		return Mention;
	}
}

FString FComposerMentions::MakeActorReference(const AActor& Actor)
{
	// MCP tools resolve actors by label or internal name; labels aren't unique, so include both when they differ
	const FString Label = Actor.GetActorLabel();
	const FString ClassName = Actor.GetClass()->GetName();
	return Label == Actor.GetName()
		? CLAUDE_TEXT("ActorReference", "Ator {0} ({1})", Label, ClassName)
		: CLAUDE_TEXT("ActorReferenceNamed", "Ator {0} ({1}, nome interno {2})", Label, ClassName, Actor.GetName());
}

FString FComposerMentions::MakeAssetReference(const FAssetData& Asset)
{
	return FString::Printf(TEXT("Asset %s (%s)"), *Asset.GetObjectPathString(), *Asset.AssetClassPath.GetAssetName().ToString());
}

void FComposerMentions::Begin()
{
	ProjectAssets.Reset();

	FARFilter Filter;
	Filter.PackagePaths.Add(TEXT("/Game"));
	Filter.bRecursivePaths = true;
	Filter.bIncludeOnlyOnDiskAssets = true;
	IAssetRegistry::GetChecked().GetAssets(Filter, ProjectAssets);

	ProjectAssets.RemoveAll([](const FAssetData& Asset)
	{
		return Asset.AssetClassPath == UObjectRedirector::StaticClass()->GetClassPathName();
	});
}

void FComposerMentions::End()
{
	ProjectAssets.Empty();
}

TArray<TSharedPtr<FComposerMention>> FComposerMentions::Find(const FString& Query) const
{
	TArray<TSharedPtr<FComposerMention>> Result;
	TSet<FSoftObjectPath> Listed;

	// Assets open in an editor (Blueprints, materials...) are the most likely subject
	if (GEditor)
	{
		TArray<TPair<int32, TSharedPtr<FComposerMention>>> Ranked;
		if (UAssetEditorSubsystem* AssetEditors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>())
		{
			for (UObject* Asset : AssetEditors->GetAllEditedAssets())
			{
				if (!Asset || !Asset->IsAsset())
				{
					continue;
				}
				const FAssetData Data(Asset);
				const int32 Rank = MatchRank(Data.AssetName.ToString(), Query);
				if (Rank != INDEX_NONE && !Listed.Contains(Data.GetSoftObjectPath()))
				{
					Listed.Add(Data.GetSoftObjectPath());
					Ranked.Emplace(Rank, MakeAssetMention(Data, FComposerMention::EKind::OpenAsset));
				}
			}
		}
		AddRanked(Result, Ranked, MaxOpenAssets);
	}

	// Actors of the level open in the editor (as listed in the Outliner)
	if (GEditor)
	{
		TArray<TPair<int32, TSharedPtr<FComposerMention>>> Ranked;
		if (UWorld* World = GEditor->GetEditorWorldContext().World())
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				const AActor* Actor = *It;
				if (!Actor || !Actor->IsListedInSceneOutliner() || Actor->IsTemplate())
				{
					continue;
				}
				const FString Label = Actor->GetActorLabel();
				int32 Rank = MatchRank(Label, Query);
				if (Rank == INDEX_NONE)
				{
					// Also find actors by class ("@PointLight")
					Rank = MatchRank(Actor->GetClass()->GetName(), Query);
					Rank = Rank == INDEX_NONE ? INDEX_NONE : 2;
				}
				if (Rank == INDEX_NONE)
				{
					continue;
				}

				TSharedPtr<FComposerMention> Mention = MakeShared<FComposerMention>();
				Mention->Kind = FComposerMention::EKind::Actor;
				Mention->Label = Label;
				Mention->Detail = Actor->GetClass()->GetName();
				Mention->Reference = MakeActorReference(*Actor);
				Ranked.Emplace(Rank, Mention);
			}
		}
		AddRanked(Result, Ranked, MaxActors);
	}

	// Project assets
	if (Query.Len() >= MinQueryForAssets)
	{
		TArray<TPair<int32, TSharedPtr<FComposerMention>>> Ranked;
		for (const FAssetData& Asset : ProjectAssets)
		{
			const int32 Rank = MatchRank(Asset.AssetName.ToString(), Query);
			if (Rank != INDEX_NONE && !Listed.Contains(Asset.GetSoftObjectPath()))
			{
				Ranked.Emplace(Rank, MakeAssetMention(Asset, FComposerMention::EKind::Asset));
			}
		}
		AddRanked(Result, Ranked, MaxAssets);
	}

	return Result;
}
