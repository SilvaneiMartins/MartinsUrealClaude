// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "@" mention search of the composer (FComposerMentions): reference format and
 * finding level actors by label and by class. Spawns a temporary actor in the editor world.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ComposerMentions.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/PointLight.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FComposerMentionsSpec,
	"UnrealClaude.Composer.Mentions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	TWeakObjectPtr<AActor> TestActor;
	FComposerMentions Mentions;

	TSharedPtr<FComposerMention> FindByLabel(const FString& Query, const FString& Label)
	{
		for (const TSharedPtr<FComposerMention>& Mention : Mentions.Find(Query))
		{
			if (Mention->Label == Label)
			{
				return Mention;
			}
		}
		return nullptr;
	}

END_DEFINE_SPEC(FComposerMentionsSpec)

void FComposerMentionsSpec::Define()
{
	BeforeEach([this]()
	{
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!TestNotNull(TEXT("editor world"), World))
		{
			return;
		}
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		APointLight* Light = World->SpawnActor<APointLight>(Params);
		if (TestNotNull(TEXT("spawned actor"), Light))
		{
			Light->SetActorLabel(TEXT("ClaudeMentionTestLight"));
			TestActor = Light;
		}
		Mentions.Begin();
	});

	AfterEach([this]()
	{
		Mentions.End();
		if (AActor* Actor = TestActor.Get())
		{
			Actor->GetWorld()->EditorDestroyActor(Actor, false);
		}
		TestActor.Reset();
	});

	It("finds a level actor by the start of its label", [this]()
	{
		const TSharedPtr<FComposerMention> Mention = FindByLabel(TEXT("ClaudeMentionTest"), TEXT("ClaudeMentionTestLight"));
		if (TestTrue(TEXT("found"), Mention.IsValid()))
		{
			TestTrue(TEXT("actor kind"), Mention->Kind == FComposerMention::EKind::Actor);
			TestTrue(TEXT("reference names the actor"), Mention->Reference.StartsWith(TEXT("Ator ClaudeMentionTestLight (PointLight")));
		}
	});

	It("matches case-insensitively and in the middle of the label", [this]()
	{
		TestTrue(TEXT("found"), FindByLabel(TEXT("mentiontestlight"), TEXT("ClaudeMentionTestLight")).IsValid());
	});

	It("does not list the actor for an unrelated query", [this]()
	{
		TestFalse(TEXT("not found"), FindByLabel(TEXT("zzzNadaParecido"), TEXT("ClaudeMentionTestLight")).IsValid());
	});

	It("includes the internal name when it differs from the label", [this]()
	{
		if (const AActor* Actor = TestActor.Get())
		{
			const FString Reference = FComposerMentions::MakeActorReference(*Actor);
			TestTrue(TEXT("label"), Reference.Contains(TEXT("ClaudeMentionTestLight")));
			TestTrue(TEXT("internal name"), Reference.Contains(FString::Printf(TEXT("nome interno %s"), *Actor->GetName())));
		}
	});

	It("only lists project assets from the second character on", [this]()
	{
		for (const TSharedPtr<FComposerMention>& Mention : Mentions.Find(TEXT("a")))
		{
			TestFalse(TEXT("no project assets for one character"), Mention->Kind == FComposerMention::EKind::Asset);
		}
	});

	It("formats asset references with path and class", [this]()
	{
		FAssetData Asset;
		Asset.PackageName = TEXT("/Game/Props/SM_Door");
		Asset.PackagePath = TEXT("/Game/Props");
		Asset.AssetName = TEXT("SM_Door");
		Asset.AssetClassPath = FTopLevelAssetPath(TEXT("/Script/Engine"), TEXT("StaticMesh"));
		TestEqual(TEXT("reference"), FComposerMentions::MakeAssetReference(Asset), FString(TEXT("Asset /Game/Props/SM_Door.SM_Door (StaticMesh)")));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
