// Copyright Silvanei Martins. Todos os direitos reservados.

#include "EditorSelectionContext.h"
#include "ClaudeLanguage.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"

namespace
{
	// Keep the context small: a huge selection would crowd out the actual question
	constexpr int32 MaxActors = 30;
	constexpr int32 MaxComponentsPerActor = 12;
	constexpr int32 MaxAssets = 30;

	FString DescribeComponent(const UActorComponent* Component)
	{
		FString Description = FString::Printf(TEXT("%s (%s"), *Component->GetName(), *Component->GetClass()->GetName());
		if (const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Component))
		{
			if (const UStaticMesh* Mesh = MeshComponent->GetStaticMesh())
			{
				Description += FString::Printf(TEXT(", mesh %s"), *Mesh->GetPathName());
			}
		}
		return Description + TEXT(")");
	}

	void DescribeActor(const AActor* Actor, FString& Out)
	{
		const FString Label = Actor->GetActorLabel();
		const FString ClassName = Actor->GetClass()->GetName();
		Out += Label == Actor->GetName()
			? FString::Printf(TEXT("- %s (%s)\n"), *Label, *ClassName)
			: CLAUDE_TEXT("SelActorNamed", "- {0} ({1}, nome interno {2})\n", Label, ClassName, Actor->GetName());

		const FTransform Transform = Actor->GetActorTransform();
		const FVector Location = Transform.GetLocation();
		const FRotator Rotation = Transform.Rotator();
		const FVector Scale = Transform.GetScale3D();
		Out += CLAUDE_TEXT("SelTransform", "  Posição {0} | Rotação {1} | Escala {2}\n",
			FString::Printf(TEXT("X=%.1f Y=%.1f Z=%.1f"), Location.X, Location.Y, Location.Z),
			FString::Printf(TEXT("Pitch=%.1f Yaw=%.1f Roll=%.1f"), Rotation.Pitch, Rotation.Yaw, Rotation.Roll),
			FString::Printf(TEXT("X=%.2f Y=%.2f Z=%.2f"), Scale.X, Scale.Y, Scale.Z));

		if (!Actor->GetFolderPath().IsNone())
		{
			Out += CLAUDE_TEXT("SelFolder", "  Pasta no Outliner: {0}\n", Actor->GetFolderPath().ToString());
		}

		TInlineComponentArray<UActorComponent*> Components(Actor);
		if (Components.Num() > 0)
		{
			TArray<FString> Descriptions;
			for (const UActorComponent* Component : Components)
			{
				if (Descriptions.Num() == MaxComponentsPerActor)
				{
					Descriptions.Add(CLAUDE_TEXT("AndMore", "... e mais {0}", Components.Num() - MaxComponentsPerActor));
					break;
				}
				Descriptions.Add(DescribeComponent(Component));
			}
			Out += CLAUDE_TEXT("SelComponents", "  Componentes: {0}\n", FString::Join(Descriptions, TEXT(", ")));
		}
	}
}

FEditorSelectionSnapshot FEditorSelectionContext::Capture()
{
	FEditorSelectionSnapshot Snapshot;

	TArray<AActor*> Actors;
	if (GEditor)
	{
		GEditor->GetSelectedActors()->GetSelectedObjects<AActor>(Actors);
	}

	TArray<FAssetData> Assets;
	FContentBrowserModule& ContentBrowser = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"));
	ContentBrowser.Get().GetSelectedAssets(Assets);

	Snapshot.ActorCount = Actors.Num();
	Snapshot.AssetCount = Assets.Num();
	if (Snapshot.IsEmpty())
	{
		return Snapshot;
	}

	FString& Context = Snapshot.PromptContext;
	Context = CLAUDE_TEXT("SelHeader", "## Seleção atual no editor do Unreal\nQuando eu disser \"isto\", \"estes\" ou \"a seleção\", estou falando destes itens.\n");

	if (Actors.Num() > 0)
	{
		Context += CLAUDE_TEXT("SelActors", "\nAtores selecionados no nível ({0}):\n", Actors.Num());
		for (int32 i = 0; i < Actors.Num() && i < MaxActors; ++i)
		{
			DescribeActor(Actors[i], Context);
		}
		if (Actors.Num() > MaxActors)
		{
			Context += CLAUDE_TEXT("SelActorsMore", "- ... e mais {0} atores\n", Actors.Num() - MaxActors);
		}
	}

	if (Assets.Num() > 0)
	{
		Context += CLAUDE_TEXT("SelAssets", "\nAssets selecionados no Content Browser ({0}):\n", Assets.Num());
		for (int32 i = 0; i < Assets.Num() && i < MaxAssets; ++i)
		{
			Context += FString::Printf(TEXT("- %s (%s)\n"),
				*Assets[i].GetObjectPathString(), *Assets[i].AssetClassPath.GetAssetName().ToString());
		}
		if (Assets.Num() > MaxAssets)
		{
			Context += CLAUDE_TEXT("SelAssetsMore", "- ... e mais {0} assets\n", Assets.Num() - MaxAssets);
		}
	}

	TArray<FString> Parts;
	if (Actors.Num() > 0)
	{
		Parts.Add(Actors.Num() == 1 ? CLAUDE_TEXT("OneActor", "1 ator") : CLAUDE_TEXT("Actors", "{0} atores", Actors.Num()));
	}
	if (Assets.Num() > 0)
	{
		Parts.Add(Assets.Num() == 1 ? CLAUDE_TEXT("OneAsset", "1 asset") : CLAUDE_TEXT("Assets", "{0} assets", Assets.Num()));
	}
	Snapshot.Summary = FString::Join(Parts, TEXT(", "));

	return Snapshot;
}
