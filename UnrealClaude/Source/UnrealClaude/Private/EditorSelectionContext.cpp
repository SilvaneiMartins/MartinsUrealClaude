// Copyright Silvanei Martins. Todos os direitos reservados.

#include "EditorSelectionContext.h"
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
			: FString::Printf(TEXT("- %s (%s, nome interno %s)\n"), *Label, *ClassName, *Actor->GetName());

		const FTransform Transform = Actor->GetActorTransform();
		const FVector Location = Transform.GetLocation();
		const FRotator Rotation = Transform.Rotator();
		const FVector Scale = Transform.GetScale3D();
		Out += FString::Printf(TEXT("  Posição X=%.1f Y=%.1f Z=%.1f | Rotação Pitch=%.1f Yaw=%.1f Roll=%.1f | Escala X=%.2f Y=%.2f Z=%.2f\n"),
			Location.X, Location.Y, Location.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll, Scale.X, Scale.Y, Scale.Z);

		if (!Actor->GetFolderPath().IsNone())
		{
			Out += FString::Printf(TEXT("  Pasta no Outliner: %s\n"), *Actor->GetFolderPath().ToString());
		}

		TInlineComponentArray<UActorComponent*> Components(Actor);
		if (Components.Num() > 0)
		{
			TArray<FString> Descriptions;
			for (const UActorComponent* Component : Components)
			{
				if (Descriptions.Num() == MaxComponentsPerActor)
				{
					Descriptions.Add(FString::Printf(TEXT("... e mais %d"), Components.Num() - MaxComponentsPerActor));
					break;
				}
				Descriptions.Add(DescribeComponent(Component));
			}
			Out += FString::Printf(TEXT("  Componentes: %s\n"), *FString::Join(Descriptions, TEXT(", ")));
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
	Context = TEXT("## Seleção atual no editor do Unreal\n");
	Context += TEXT("Quando eu disser \"isto\", \"estes\" ou \"a seleção\", estou falando destes itens.\n");

	if (Actors.Num() > 0)
	{
		Context += FString::Printf(TEXT("\nAtores selecionados no nível (%d):\n"), Actors.Num());
		for (int32 i = 0; i < Actors.Num() && i < MaxActors; ++i)
		{
			DescribeActor(Actors[i], Context);
		}
		if (Actors.Num() > MaxActors)
		{
			Context += FString::Printf(TEXT("- ... e mais %d atores\n"), Actors.Num() - MaxActors);
		}
	}

	if (Assets.Num() > 0)
	{
		Context += FString::Printf(TEXT("\nAssets selecionados no Content Browser (%d):\n"), Assets.Num());
		for (int32 i = 0; i < Assets.Num() && i < MaxAssets; ++i)
		{
			Context += FString::Printf(TEXT("- %s (%s)\n"),
				*Assets[i].GetObjectPathString(), *Assets[i].AssetClassPath.GetAssetName().ToString());
		}
		if (Assets.Num() > MaxAssets)
		{
			Context += FString::Printf(TEXT("- ... e mais %d assets\n"), Assets.Num() - MaxAssets);
		}
	}

	TArray<FString> Parts;
	if (Actors.Num() > 0)
	{
		Parts.Add(FString::FromInt(Actors.Num()) + (Actors.Num() == 1 ? TEXT(" ator") : TEXT(" atores")));
	}
	if (Assets.Num() > 0)
	{
		Parts.Add(FString::FromInt(Assets.Num()) + (Assets.Num() == 1 ? TEXT(" asset") : TEXT(" assets")));
	}
	Snapshot.Summary = FString::Join(Parts, TEXT(", "));

	return Snapshot;
}
