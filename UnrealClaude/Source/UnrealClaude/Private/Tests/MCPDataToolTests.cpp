// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "data" MCP tool: a Data Table of FCharacterStatsRow (add, change, read, rename and
 * remove rows) and a UCharacterConfigDataAsset (create with values, read, change). Assets are created
 * under /Game/__UnrealClaudeTests and deleted at the end, never saved.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "MCP/Tools/MCPTool_Data.h"
#include "CharacterDataTypes.h"
#include "Engine/DataTable.h"
#include "EditorAssetLibrary.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DataToolTest
{
	const TCHAR* Folder = TEXT("/Game/__UnrealClaudeTests");

	TSharedRef<FJsonObject> Params(const FString& Operation)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("operation"), Operation);
		return Json;
	}

	FString UniqueName(const TCHAR* Prefix)
	{
		return FString::Printf(TEXT("%s_%s"), Prefix, *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8));
	}
}

BEGIN_DEFINE_SPEC(
	FMCPDataToolSpec,
	"UnrealClaude.MCP.Tools.Data",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FMCPTool_Data Tool;
	TArray<FString> CreatedAssets;
END_DEFINE_SPEC(FMCPDataToolSpec)

void FMCPDataToolSpec::Define()
{
	using namespace DataToolTest;

	AfterEach([this]()
	{
		for (const FString& Path : CreatedAssets)
		{
			if (UObject* Asset = LoadObject<UObject>(nullptr, *Path))
			{
				UEditorAssetLibrary::DeleteLoadedAsset(Asset);
			}
		}
		CreatedAssets.Reset();
	});

	It("creates a Data Table and adds, changes, renames and removes rows", [this]()
	{
		TSharedRef<FJsonObject> Create = Params(TEXT("create_table"));
		Create->SetStringField(TEXT("asset_name"), UniqueName(TEXT("DT_ClaudeTest")));
		Create->SetStringField(TEXT("package_path"), Folder);
		Create->SetStringField(TEXT("row_struct"), TEXT("CharacterStatsRow"));
		const FMCPToolResult Created = Tool.Execute(Create);
		if (!TestTrue(TEXT("create: ") + Created.Message, Created.bSuccess))
		{
			return;
		}
		const FString TablePath = Created.Data->GetStringField(TEXT("table_path"));
		CreatedAssets.Add(TablePath);

		TSharedRef<FJsonObject> Add = Params(TEXT("set_row"));
		Add->SetStringField(TEXT("table_path"), TablePath);
		Add->SetStringField(TEXT("row_name"), TEXT("Guarda"));
		TSharedPtr<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetStringField(TEXT("DisplayName"), TEXT("Guarda da cidade"));
		Values->SetNumberField(TEXT("BaseHealth"), 150.5);
		Values->SetNumberField(TEXT("Level"), 3);
		TArray<TSharedPtr<FJsonValue>> Tags = { MakeShared<FJsonValueString>(TEXT("npc")), MakeShared<FJsonValueString>(TEXT("guarda")) };
		Values->SetArrayField(TEXT("Tags"), Tags);
		Add->SetObjectField(TEXT("values"), Values);
		const FMCPToolResult Added = Tool.Execute(Add);
		TestTrue(TEXT("add row: ") + Added.Message, Added.bSuccess);

		UDataTable* Table = LoadObject<UDataTable>(nullptr, *TablePath);
		const FCharacterStatsRow* Row = Table ? Table->FindRow<FCharacterStatsRow>(TEXT("Guarda"), TEXT("test")) : nullptr;
		if (TestNotNull(TEXT("row"), Row))
		{
			TestEqual(TEXT("display name"), Row->DisplayName, FString(TEXT("Guarda da cidade")));
			TestEqual(TEXT("health"), Row->BaseHealth, 150.5f);
			TestEqual(TEXT("level"), Row->Level, 3);
			TestEqual(TEXT("tags"), Row->Tags.Num(), 2);
			TestEqual(TEXT("untouched default"), Row->WalkSpeed, 600.0f);
		}

		TSharedRef<FJsonObject> Change = Params(TEXT("set_row"));
		Change->SetStringField(TEXT("table_path"), TablePath);
		Change->SetStringField(TEXT("row_name"), TEXT("Guarda"));
		TSharedPtr<FJsonObject> NewValues = MakeShared<FJsonObject>();
		NewValues->SetStringField(TEXT("WalkSpeed"), TEXT("320"));
		Change->SetObjectField(TEXT("values"), NewValues);
		TestTrue(TEXT("change row"), Tool.Execute(Change).bSuccess);
		Row = Table->FindRow<FCharacterStatsRow>(TEXT("Guarda"), TEXT("test"));
		TestTrue(TEXT("walk speed changed, health kept"), Row && Row->WalkSpeed == 320.0f && Row->BaseHealth == 150.5f);

		TSharedRef<FJsonObject> BadColumn = Params(TEXT("set_row"));
		BadColumn->SetStringField(TEXT("table_path"), TablePath);
		BadColumn->SetStringField(TEXT("row_name"), TEXT("Guarda"));
		TSharedPtr<FJsonObject> BadValues = MakeShared<FJsonObject>();
		BadValues->SetNumberField(TEXT("Mana"), 10);
		BadColumn->SetObjectField(TEXT("values"), BadValues);
		const FMCPToolResult Bad = Tool.Execute(BadColumn);
		TestFalse(TEXT("unknown column"), Bad.bSuccess);
		TestTrue(TEXT("lists the columns"), Bad.Message.Contains(TEXT("BaseHealth")));

		TSharedRef<FJsonObject> Get = Params(TEXT("get_table"));
		Get->SetStringField(TEXT("table_path"), TablePath);
		const FMCPToolResult Got = Tool.Execute(Get);
		TestTrue(TEXT("get_table"), Got.bSuccess);
		const TSharedPtr<FJsonObject>* Rows = nullptr;
		const TSharedPtr<FJsonObject>* GuardaRow = nullptr;
		if (TestTrue(TEXT("rows"), Got.Data.IsValid() && Got.Data->TryGetObjectField(TEXT("rows"), Rows) && (*Rows)->TryGetObjectField(TEXT("Guarda"), GuardaRow)))
		{
			TestEqual(TEXT("read back"), (*GuardaRow)->GetStringField(TEXT("WalkSpeed")), FString(TEXT("320.000000")));
		}

		TSharedRef<FJsonObject> Rename = Params(TEXT("rename_row"));
		Rename->SetStringField(TEXT("table_path"), TablePath);
		Rename->SetStringField(TEXT("row_name"), TEXT("Guarda"));
		Rename->SetStringField(TEXT("new_name"), TEXT("GuardaNoturno"));
		TestTrue(TEXT("rename"), Tool.Execute(Rename).bSuccess);
		TestTrue(TEXT("renamed"), Table->GetRowNames().Contains(FName(TEXT("GuardaNoturno"))));

		TSharedRef<FJsonObject> Remove = Params(TEXT("remove_row"));
		Remove->SetStringField(TEXT("table_path"), TablePath);
		Remove->SetStringField(TEXT("row_name"), TEXT("GuardaNoturno"));
		TestTrue(TEXT("remove"), Tool.Execute(Remove).bSuccess);
		TestEqual(TEXT("empty"), Table->GetRowNames().Num(), 0);
	});

	It("refuses a struct that isn't a table row and a missing row without create_if_missing", [this]()
	{
		TSharedRef<FJsonObject> Create = Params(TEXT("create_table"));
		Create->SetStringField(TEXT("asset_name"), UniqueName(TEXT("DT_ClaudeBad")));
		Create->SetStringField(TEXT("package_path"), Folder);
		Create->SetStringField(TEXT("row_struct"), TEXT("Vector"));
		TestFalse(TEXT("FVector is not a row"), Tool.Execute(Create).bSuccess);

		Create->SetStringField(TEXT("row_struct"), TEXT("FCharacterStatsRow"));
		const FMCPToolResult Created = Tool.Execute(Create);
		if (!TestTrue(TEXT("create"), Created.bSuccess))
		{
			return;
		}
		CreatedAssets.Add(Created.Data->GetStringField(TEXT("table_path")));

		TSharedRef<FJsonObject> Set = Params(TEXT("set_row"));
		Set->SetStringField(TEXT("table_path"), CreatedAssets.Last());
		Set->SetStringField(TEXT("row_name"), TEXT("Nada"));
		Set->SetBoolField(TEXT("create_if_missing"), false);
		TestFalse(TEXT("missing row"), Tool.Execute(Set).bSuccess);
	});

	It("creates, reads and changes a Data Asset", [this]()
	{
		TSharedRef<FJsonObject> Create = Params(TEXT("create_data_asset"));
		Create->SetStringField(TEXT("asset_name"), UniqueName(TEXT("DA_ClaudeTest")));
		Create->SetStringField(TEXT("package_path"), Folder);
		Create->SetStringField(TEXT("asset_class"), TEXT("CharacterConfigDataAsset"));
		TSharedPtr<FJsonObject> Values = MakeShared<FJsonObject>();
		Values->SetStringField(TEXT("DisplayName"), TEXT("Herói"));
		Create->SetObjectField(TEXT("values"), Values);
		const FMCPToolResult Created = Tool.Execute(Create);
		if (!TestTrue(TEXT("create: ") + Created.Message, Created.bSuccess))
		{
			return;
		}
		const FString AssetPath = Created.Data->GetStringField(TEXT("asset_path"));
		CreatedAssets.Add(AssetPath);

		UCharacterConfigDataAsset* Asset = LoadObject<UCharacterConfigDataAsset>(nullptr, *AssetPath);
		TestTrue(TEXT("value at creation"), Asset && Asset->DisplayName == TEXT("Herói"));

		TSharedRef<FJsonObject> Set = Params(TEXT("set_data_asset"));
		Set->SetStringField(TEXT("asset_path"), AssetPath);
		TSharedPtr<FJsonObject> NewValues = MakeShared<FJsonObject>();
		NewValues->SetStringField(TEXT("ConfigId"), TEXT("Heroi_01"));
		Set->SetObjectField(TEXT("values"), NewValues);
		TestTrue(TEXT("set"), Tool.Execute(Set).bSuccess);
		TestTrue(TEXT("config id"), Asset && Asset->ConfigId == FName(TEXT("Heroi_01")));

		TSharedRef<FJsonObject> Get = Params(TEXT("get_data_asset"));
		Get->SetStringField(TEXT("asset_path"), AssetPath);
		const FMCPToolResult Got = Tool.Execute(Get);
		const TSharedPtr<FJsonObject>* Properties = nullptr;
		if (TestTrue(TEXT("get"), Got.bSuccess && Got.Data->TryGetObjectField(TEXT("properties"), Properties)))
		{
			TestEqual(TEXT("read back"), (*Properties)->GetStringField(TEXT("ConfigId")), FString(TEXT("Heroi_01")));
		}

		TSharedRef<FJsonObject> Bad = Params(TEXT("set_data_asset"));
		Bad->SetStringField(TEXT("asset_path"), AssetPath);
		TSharedPtr<FJsonObject> BadValues = MakeShared<FJsonObject>();
		BadValues->SetStringField(TEXT("NaoExiste"), TEXT("x"));
		Bad->SetObjectField(TEXT("values"), BadValues);
		TestFalse(TEXT("unknown property"), Tool.Execute(Bad).bSuccess);
	});
}

#endif
