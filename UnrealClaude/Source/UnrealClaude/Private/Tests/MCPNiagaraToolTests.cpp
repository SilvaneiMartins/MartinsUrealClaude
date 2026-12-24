// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "niagara" MCP tool: list the engine templates, copy one into the project, change
 * User parameter defaults, place the system in the level and override a parameter on that actor.
 * The system goes to /Game/__UnrealClaudeTests and is deleted at the end with the actor, never saved.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "MCP/Tools/MCPTool_Niagara.h"
#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraActor.h"
#include "NiagaraTypes.h"
#include "NiagaraUserRedirectionParameterStore.h"
#include "EditorAssetLibrary.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace NiagaraToolTest
{
	TSharedRef<FJsonObject> Params(const FString& Operation)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("operation"), Operation);
		return Json;
	}
}

BEGIN_DEFINE_SPEC(
	FMCPNiagaraToolSpec,
	"UnrealClaude.MCP.Tools.Niagara",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FMCPTool_Niagara Tool;
	FString TemplatePath;
END_DEFINE_SPEC(FMCPNiagaraToolSpec)

void FMCPNiagaraToolSpec::Define()
{
	using namespace NiagaraToolTest;

	It("lists the engine system templates", [this]()
	{
		const FMCPToolResult Result = Tool.Execute(Params(TEXT("list_templates")));
		TestTrue(TEXT("list"), Result.bSuccess);
		const TArray<TSharedPtr<FJsonValue>>* Systems = nullptr;
		if (TestTrue(TEXT("has templates"), Result.Data.IsValid() && Result.Data->TryGetArrayField(TEXT("systems"), Systems) && Systems->Num() > 0))
		{
			TestTrue(TEXT("SimpleExplosion listed"), Result.Message.Contains(TEXT("SimpleExplosion")));
		}
	});

	It("creates a system from a template, sets defaults, spawns it and overrides on the actor", [this]()
	{
		const FString AssetName = FString::Printf(TEXT("NS_ClaudeTest_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8));
		TSharedRef<FJsonObject> Create = Params(TEXT("create_system"));
		Create->SetStringField(TEXT("template"), TEXT("/Niagara/DefaultAssets/Templates/Systems/SimpleExplosion.SimpleExplosion"));
		Create->SetStringField(TEXT("asset_name"), AssetName);
		Create->SetStringField(TEXT("package_path"), TEXT("/Game/__UnrealClaudeTests"));
		const FMCPToolResult Created = Tool.Execute(Create);
		if (!TestTrue(TEXT("create: ") + Created.Message, Created.bSuccess))
		{
			return;
		}
		const FString SystemPath = Created.Data->GetStringField(TEXT("system_path"));
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *SystemPath);
		if (!TestNotNull(TEXT("system"), System))
		{
			return;
		}

		// Give the copy known User parameters to edit
		FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();
		const FNiagaraVariable Speed(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.ClaudeSpeed"));
		const FNiagaraVariable Tint(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.ClaudeTint"));
		Store.AddParameter(Speed, true);
		Store.AddParameter(Tint, true);

		TSharedRef<FJsonObject> Set = Params(TEXT("set_parameters"));
		Set->SetStringField(TEXT("system_path"), SystemPath);
		TSharedPtr<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetNumberField(TEXT("ClaudeSpeed"), 250.0);
		Values->SetStringField(TEXT("User.ClaudeTint"), TEXT("#FF8000"));
		Set->SetObjectField(TEXT("values"), Values);
		const FMCPToolResult SetResult = Tool.Execute(Set);
		TestTrue(TEXT("set defaults: ") + SetResult.Message, SetResult.bSuccess);
		TestEqual(TEXT("speed default"), Store.GetParameterValue<float>(Speed), 250.0f);
		TestTrue(TEXT("tint default"), Store.GetParameterValue<FLinearColor>(Tint).Equals(FLinearColor::FromSRGBColor(FColor(255, 128, 0)), 0.001f));

		TSharedRef<FJsonObject> BadType = Params(TEXT("set_parameters"));
		BadType->SetStringField(TEXT("system_path"), SystemPath);
		TSharedPtr<FJsonObject> BadValues = MakeShared<FJsonObject>();
		BadValues->SetStringField(TEXT("ClaudeSpeed"), TEXT("rápido"));
		BadType->SetObjectField(TEXT("values"), BadValues);
		TestFalse(TEXT("wrong type refused"), Tool.Execute(BadType).bSuccess);

		TSharedRef<FJsonObject> Unknown = Params(TEXT("set_parameters"));
		Unknown->SetStringField(TEXT("system_path"), SystemPath);
		TSharedPtr<FJsonObject> UnknownValues = MakeShared<FJsonObject>();
		UnknownValues->SetNumberField(TEXT("NaoExiste"), 1);
		Unknown->SetObjectField(TEXT("values"), UnknownValues);
		const FMCPToolResult UnknownResult = Tool.Execute(Unknown);
		TestFalse(TEXT("unknown parameter"), UnknownResult.bSuccess);
		TestTrue(TEXT("lists parameters"), UnknownResult.Message.Contains(TEXT("ClaudeSpeed")));

		const FString Label = AssetName + TEXT("_Actor");
		TSharedRef<FJsonObject> Spawn = Params(TEXT("spawn_system"));
		Spawn->SetStringField(TEXT("system_path"), SystemPath);
		Spawn->SetStringField(TEXT("actor_name"), Label);
		TSharedPtr<FJsonObject> Location = MakeShared<FJsonObject>();
		Location->SetNumberField(TEXT("x"), 100);
		Location->SetNumberField(TEXT("y"), 0);
		Location->SetNumberField(TEXT("z"), 50);
		Spawn->SetObjectField(TEXT("location"), Location);
		const FMCPToolResult Spawned = Tool.Execute(Spawn);
		TestTrue(TEXT("spawn: ") + Spawned.Message, Spawned.bSuccess);

		ANiagaraActor* Actor = nullptr;
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		for (TActorIterator<ANiagaraActor> It(World); World && It; ++It)
		{
			if (It->GetActorLabel() == Label)
			{
				Actor = *It;
			}
		}
		if (TestNotNull(TEXT("actor"), Actor))
		{
			TestEqual(TEXT("system on actor"), Actor->GetNiagaraComponent()->GetAsset(), System);

			TSharedRef<FJsonObject> Override = Params(TEXT("set_parameters"));
			Override->SetStringField(TEXT("actor_name"), Label);
			TSharedPtr<FJsonObject> OverrideValues = MakeShared<FJsonObject>();
			OverrideValues->SetNumberField(TEXT("ClaudeSpeed"), 10.0);
			Override->SetObjectField(TEXT("values"), OverrideValues);
			TestTrue(TEXT("override"), Tool.Execute(Override).bSuccess);
			TestTrue(TEXT("has override"), Actor->GetNiagaraComponent()->HasParameterOverride(Speed));
			TestEqual(TEXT("asset default kept"), Store.GetParameterValue<float>(Speed), 250.0f);

			TSharedRef<FJsonObject> Get = Params(TEXT("get_parameters"));
			Get->SetStringField(TEXT("actor_name"), Label);
			const FMCPToolResult Got = Tool.Execute(Get);
			TestTrue(TEXT("get shows override"), Got.bSuccess && Got.Message.Contains(TEXT("ClaudeSpeed: float (overridden on this actor)")));

			World->EditorDestroyActor(Actor, true);
		}

		UEditorAssetLibrary::DeleteLoadedAsset(System);
	});
}

#endif
