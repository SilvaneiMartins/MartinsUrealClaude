// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the open-Blueprint context (FOpenBlueprintContext::Describe): the summary sent with
 * "+ Incluir BP_Xyz" / "/blueprint". Uses a transient Blueprint with a variable and a component.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "OpenBlueprintContext.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FOpenBlueprintContextSpec,
	"UnrealClaude.Composer.OpenBlueprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FOpenBlueprintContextSpec)

void FOpenBlueprintContextSpec::Define()
{
	It("describes path, parent class, variables, components and graphs", [this]()
	{
		const FName Name = MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_ClaudeContextTest"));
		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), GetTransientPackage(), Name,
			BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!TestNotNull(TEXT("blueprint"), Blueprint))
		{
			return;
		}

		FEdGraphPinType BoolType;
		BoolType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
		FBlueprintEditorUtils::AddMemberVariable(Blueprint, TEXT("PortaAberta"), BoolType);

		USCS_Node* MeshNode = Blueprint->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("Malha"));
		Blueprint->SimpleConstructionScript->AddNode(MeshNode);

		const FString Description = FOpenBlueprintContext::Describe(Blueprint);
		TestTrue(TEXT("name"), Description.Contains(TEXT("## Blueprint aberto no editor: ") + Name.ToString()));
		TestTrue(TEXT("path for blueprint_query"), Description.Contains(Blueprint->GetPathName()));
		TestTrue(TEXT("parent class"), Description.Contains(TEXT("Classe pai: Actor")));
		TestTrue(TEXT("variable"), Description.Contains(TEXT("PortaAberta")));
		TestTrue(TEXT("component"), Description.Contains(TEXT("Malha (StaticMeshComponent)")));
		TestTrue(TEXT("event graph"), Description.Contains(TEXT("Grafo de eventos EventGraph")));

		TestEqual(TEXT("chip key"), FOpenBlueprintContext::MakeContextKey(Blueprint), TEXT("blueprint:") + Blueprint->GetPathName());
		TestTrue(TEXT("null"), FOpenBlueprintContext::Describe(nullptr).IsEmpty());

		Blueprint->MarkAsGarbage();
	});
}

#endif
