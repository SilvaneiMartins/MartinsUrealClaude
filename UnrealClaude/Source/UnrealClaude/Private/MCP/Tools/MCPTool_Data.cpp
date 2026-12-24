// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_Data.h"
#include "UnrealClaudeModule.h"

#include "Engine/DataTable.h"
#include "Engine/DataAsset.h"
#include "Engine/Blueprint.h"
#include "StructUtils/UserDefinedStruct.h"
#include "DataTableUtils.h"
#include "DataTableEditorUtils.h"
#include "JsonObjectConverter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "Dom/JsonValue.h"

namespace DataTool
{
	const TCHAR* ValidOperations = TEXT("create_table, get_table, set_row, remove_row, rename_row, create_data_asset, get_data_asset, set_data_asset");

	constexpr int32 DefaultRowLimit = 100;
	constexpr int32 MaxRowLimit = 1000;

	/** Row struct from "/Script/Module.Name", a user-defined struct asset path or a short name (FMyRow / MyRow) */
	UScriptStruct* ResolveRowStruct(const FString& Name, FString& OutError)
	{
		UScriptStruct* Struct = nullptr;
		if (Name.StartsWith(TEXT("/")))
		{
			Struct = LoadObject<UScriptStruct>(nullptr, *Name);
		}
		else
		{
			const FString Short = Name.StartsWith(TEXT("F")) && Name.Len() > 1 && FChar::IsUpper(Name[1]) ? Name.Mid(1) : Name;
			Struct = FindFirstObject<UScriptStruct>(*Short, EFindFirstObjectOptions::NativeFirst);
		}

		if (!Struct)
		{
			OutError = FString::Printf(TEXT("Row struct not found: %s. Use a struct derived from FTableRowBase (\"/Script/Module.Name\" or short name) or a User Defined Struct asset path."), *Name);
			return nullptr;
		}
		if (!Struct->IsChildOf(FTableRowBase::StaticStruct()) && !Struct->IsA<UUserDefinedStruct>())
		{
			OutError = FString::Printf(TEXT("%s can't be a Data Table row: it must derive from FTableRowBase or be a User Defined Struct"), *Struct->GetName());
			return nullptr;
		}
		return Struct;
	}

	/** UDataAsset class from "/Script/Module.Name", a Blueprint asset path or a short name */
	UClass* ResolveDataAssetClass(const FString& Name, FString& OutError)
	{
		UClass* Class = nullptr;
		if (Name.StartsWith(TEXT("/Script/")))
		{
			Class = LoadClass<UObject>(nullptr, *Name);
		}
		else if (Name.StartsWith(TEXT("/")))
		{
			if (UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *Name))
			{
				Class = Blueprint->GeneratedClass;
			}
			else
			{
				Class = LoadClass<UObject>(nullptr, *Name);
			}
		}
		else
		{
			const FString Short = Name.StartsWith(TEXT("U")) && Name.Len() > 1 && FChar::IsUpper(Name[1]) ? Name.Mid(1) : Name;
			Class = FindFirstObject<UClass>(*Short, EFindFirstObjectOptions::NativeFirst);
		}

		if (!Class || !Class->IsChildOf(UDataAsset::StaticClass()))
		{
			OutError = FString::Printf(TEXT("Data Asset class not found: %s. Use a UDataAsset / UPrimaryDataAsset subclass (native name, \"/Script/Module.Name\" or Blueprint path)."), *Name);
			return nullptr;
		}
		if (Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated))
		{
			OutError = FString::Printf(TEXT("%s is abstract; pick a concrete subclass"), *Class->GetName());
			return nullptr;
		}
		return Class;
	}

	/** JSON scalar as Unreal text; objects/arrays return false (handled by the JSON converter) */
	bool JsonScalarToText(const TSharedPtr<FJsonValue>& Value, FString& OutText)
	{
		switch (Value->Type)
		{
		case EJson::String:
			OutText = Value->AsString();
			return true;
		case EJson::Boolean:
			OutText = Value->AsBool() ? TEXT("True") : TEXT("False");
			return true;
		case EJson::Number:
		{
			const double Number = Value->AsNumber();
			OutText = FMath::IsNearlyEqual(Number, FMath::RoundToDouble(Number)) && FMath::Abs(Number) < 1e15
				? FString::Printf(TEXT("%lld"), static_cast<int64>(FMath::RoundToDouble(Number)))
				: FString::SanitizeFloat(Number);
			return true;
		}
		case EJson::Null:
			OutText.Reset();
			return true;
		default:
			return false;
		}
	}

	/**
	 * Set one property of a row / object from a JSON value.
	 * Table rows go through DataTableUtils (same parsing as CSV/JSON import); objects use ImportText.
	 */
	bool AssignValue(const FProperty* Property, void* Container, UObject* Owner, const TSharedPtr<FJsonValue>& Value, bool bTableRow, FString& OutError)
	{
		FString Text;
		if (!JsonScalarToText(Value, Text))
		{
			if (!FJsonObjectConverter::JsonValueToUProperty(Value, const_cast<FProperty*>(Property), Property->ContainerPtrToValuePtr<void>(Container)))
			{
				OutError = TEXT("the JSON value doesn't match the property type");
				return false;
			}
			return true;
		}

		if (bTableRow)
		{
			const FString Problem = DataTableUtils::AssignStringToProperty(Text, Property, static_cast<uint8*>(Container));
			if (!Problem.IsEmpty())
			{
				OutError = Problem.TrimStartAndEnd();
				return false;
			}
			return true;
		}

		if (!Property->ImportText_InContainer(*Text, Container, Owner, PPF_None))
		{
			OutError = FString::Printf(TEXT("'%s' is not a valid %s"), *Text, *Property->GetCPPType());
			return false;
		}
		return true;
	}

	FString ValueAsText(const FProperty* Property, const void* Container, const UObject* Owner, bool bTableRow)
	{
		if (bTableRow)
		{
			return DataTableUtils::GetPropertyValueAsString(Property, static_cast<const uint8*>(Container), EDataTableExportFlags::None);
		}
		FString Text;
		Property->ExportText_InContainer(0, Text, Container, Container, const_cast<UObject*>(Owner), PPF_None);
		return Text;
	}

	/** Editable properties of a Data Asset (UObject internals and transient data left out) */
	TArray<FProperty*> GetEditableProperties(const UClass* Class)
	{
		TArray<FProperty*> Result;
		for (TFieldIterator<FProperty> It(Class); It; ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_Edit) && !It->HasAnyPropertyFlags(CPF_Deprecated | CPF_Transient | CPF_EditConst | CPF_DisableEditOnInstance))
			{
				Result.Add(*It);
			}
		}
		return Result;
	}

	FProperty* FindEditableProperty(const UClass* Class, const FString& Name)
	{
		for (FProperty* Property : GetEditableProperties(Class))
		{
			if (Property->GetName().Equals(Name, ESearchCase::IgnoreCase) || Property->GetAuthoredName().Equals(Name, ESearchCase::IgnoreCase))
			{
				return Property;
			}
		}
		return nullptr;
	}

	TSharedPtr<FJsonObject> RowJson(const UDataTable* Table, const uint8* Row)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		for (TFieldIterator<FProperty> It(Table->GetRowStruct()); It; ++It)
		{
			if (DataTableUtils::IsSupportedTableProperty(*It))
			{
				Json->SetStringField(DataTableUtils::GetPropertyExportName(*It), ValueAsText(*It, Row, nullptr, true));
			}
		}
		return Json;
	}

	/** Apply "values" to one table row; the names of the changed columns go to OutChanged */
	bool ApplyRowValues(UDataTable* Table, uint8* Row, const TSharedPtr<FJsonObject>& Values, TArray<FString>& OutChanged, FString& OutError)
	{
		for (const auto& Pair : Values->Values)
		{
			const FString Column(*Pair.Key);
			const FProperty* Property = Table->FindTableProperty(FName(*Column));
			if (!Property)
			{
				TArray<FString> Columns;
				for (TFieldIterator<FProperty> It(Table->GetRowStruct()); It; ++It)
				{
					if (DataTableUtils::IsSupportedTableProperty(*It))
					{
						Columns.Add(DataTableUtils::GetPropertyExportName(*It));
					}
				}
				OutError = FString::Printf(TEXT("Column '%s' not found. Columns: %s"), *Column, *FString::Join(Columns, TEXT(", ")));
				return false;
			}
			FString Problem;
			if (!AssignValue(Property, Row, nullptr, Pair.Value, true, Problem))
			{
				OutError = FString::Printf(TEXT("Column '%s': %s"), *Column, *Problem);
				return false;
			}
			OutChanged.Add(Column);
		}
		return true;
	}

	bool ApplyObjectValues(UObject* Object, const TSharedPtr<FJsonObject>& Values, TArray<FString>& OutChanged, FString& OutError)
	{
		for (const auto& Pair : Values->Values)
		{
			const FString Name(*Pair.Key);
			FProperty* Property = FindEditableProperty(Object->GetClass(), Name);
			if (!Property)
			{
				OutError = FString::Printf(TEXT("%s has no editable property '%s'"), *Object->GetClass()->GetName(), *Name);
				return false;
			}
			FString Problem;
			if (!AssignValue(Property, Object, Object, Pair.Value, false, Problem))
			{
				OutError = FString::Printf(TEXT("Property '%s': %s"), *Name, *Problem);
				return false;
			}
			OutChanged.Add(Property->GetName());
		}
		return true;
	}

	TArray<TSharedPtr<FJsonValue>> StringArray(const TArray<FString>& Strings)
	{
		TArray<TSharedPtr<FJsonValue>> Array;
		for (const FString& String : Strings)
		{
			Array.Add(MakeShared<FJsonValueString>(String));
		}
		return Array;
	}
}

FMCPToolInfo FMCPTool_Data::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("data");
	Info.Description = TEXT(
		"Data Tables and Data Assets of any row struct / class (native or user-defined): create them, read rows and properties, add, change, rename and remove rows.\n"
		"Operations: create_table, get_table, set_row, remove_row, rename_row, create_data_asset, get_data_asset, set_data_asset.\n"
		"Values are Unreal text (\"12.5\", \"True\", \"(X=1,Y=2,Z=0)\", \"/Game/Path/Asset.Asset\", enum names); JSON numbers/booleans/objects/arrays are converted. "
		"Call get_table / get_data_asset first to see column and property names. Changes are undoable and not saved to disk.");

	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"),
		TEXT("Operation: create_table, get_table, set_row, remove_row, rename_row, create_data_asset, get_data_asset, set_data_asset"), true));
	Info.Parameters.Add(FMCPToolParameter(TEXT("table_path"), TEXT("string"), TEXT("Data Table asset path (get_table, set_row, remove_row, rename_row)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_path"), TEXT("string"), TEXT("Data Asset path (get_data_asset, set_data_asset)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_name"), TEXT("string"), TEXT("Name of the new asset (create_table, create_data_asset)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("package_path"), TEXT("string"), TEXT("Folder for the new asset (default /Game/Data)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("row_struct"), TEXT("string"),
		TEXT("Row struct for create_table: FTableRowBase subclass (\"/Script/Module.Name\" or short name) or a User Defined Struct asset path")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_class"), TEXT("string"),
		TEXT("UDataAsset / UPrimaryDataAsset subclass for create_data_asset (native name, \"/Script/Module.Name\" or Blueprint path)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("row_name"), TEXT("string"), TEXT("Row name (set_row, remove_row, rename_row)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("new_name"), TEXT("string"), TEXT("New row name (rename_row)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("values"), TEXT("object"),
		TEXT("{Column or Property: value} for set_row, create_data_asset, set_data_asset; only the given ones change")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("create_if_missing"), TEXT("boolean"), TEXT("set_row: add the row when it doesn't exist (default true)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("row_names"), TEXT("array"), TEXT("get_table: only these rows")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("limit"), TEXT("integer"), TEXT("get_table: max rows returned (default 100, max 1000)")));

	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_Data::Execute(const TSharedRef<FJsonObject>& Params)
{
	FString Operation;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("operation"), Operation, Error))
	{
		return Error.GetValue();
	}

	Operation = Operation.ToLower();
	if (Operation == TEXT("create_table"))
	{
		return ExecuteCreateTable(Params);
	}
	if (Operation == TEXT("get_table"))
	{
		return ExecuteGetTable(Params);
	}
	if (Operation == TEXT("set_row"))
	{
		return ExecuteSetRow(Params);
	}
	if (Operation == TEXT("remove_row"))
	{
		return ExecuteRemoveRow(Params);
	}
	if (Operation == TEXT("rename_row"))
	{
		return ExecuteRenameRow(Params);
	}
	if (Operation == TEXT("create_data_asset"))
	{
		return ExecuteCreateDataAsset(Params);
	}
	if (Operation == TEXT("get_data_asset"))
	{
		return ExecuteGetDataAsset(Params);
	}
	if (Operation == TEXT("set_data_asset"))
	{
		return ExecuteSetDataAsset(Params);
	}

	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: %s"), *Operation, DataTool::ValidOperations));
}

UDataTable* FMCPTool_Data::LoadTable(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const
{
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("table_path"), Path, OutError) || !ValidateBlueprintPathParam(Path, OutError))
	{
		return nullptr;
	}
	UDataTable* Table = LoadObject<UDataTable>(nullptr, *Path);
	if (!Table)
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("Data Table not found: %s"), *Path));
		return nullptr;
	}
	if (!Table->GetRowStruct())
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("%s has no row struct (missing or deleted)"), *Path));
		return nullptr;
	}
	return Table;
}

bool FMCPTool_Data::ValidateNewAsset(const TSharedRef<FJsonObject>& Params, const FString& DefaultFolder, FString& OutAssetName,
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

FMCPToolResult FMCPTool_Data::ExecuteCreateTable(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString AssetName, PackageName, StructName;
	if (!ValidateNewAsset(Params, TEXT("/Game/Data"), AssetName, PackageName, Error)
		|| !ExtractRequiredString(Params, TEXT("row_struct"), StructName, Error))
	{
		return Error.GetValue();
	}

	FString StructError;
	UScriptStruct* RowStruct = DataTool::ResolveRowStruct(StructName, StructError);
	if (!RowStruct)
	{
		return FMCPToolResult::Error(StructError);
	}

	UPackage* Package = CreatePackage(*PackageName);
	UDataTable* Table = NewObject<UDataTable>(Package, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	Table->RowStruct = RowStruct;
	FAssetRegistryModule::AssetCreated(Table);
	Package->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("table_path"), Table->GetPathName());
	Data->SetStringField(TEXT("row_struct"), RowStruct->GetPathName());
	return FMCPToolResult::Success(FString::Printf(TEXT("Created Data Table %s (rows: %s)"), *Table->GetPathName(), *RowStruct->GetName()), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteGetTable(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UDataTable* Table = LoadTable(Params, Error);
	if (!Table)
	{
		return Error.GetValue();
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("table_path"), Table->GetPathName());
	Data->SetStringField(TEXT("row_struct"), Table->GetRowStruct()->GetPathName());

	TArray<TSharedPtr<FJsonValue>> Columns;
	for (TFieldIterator<FProperty> It(Table->GetRowStruct()); It; ++It)
	{
		if (DataTableUtils::IsSupportedTableProperty(*It))
		{
			TSharedPtr<FJsonObject> Column = MakeShared<FJsonObject>();
			Column->SetStringField(TEXT("name"), DataTableUtils::GetPropertyExportName(*It));
			Column->SetStringField(TEXT("type"), It->GetCPPType());
			Columns.Add(MakeShared<FJsonValueObject>(Column));
		}
	}
	Data->SetArrayField(TEXT("columns"), Columns);

	TArray<FName> Names = Table->GetRowNames();
	Data->SetNumberField(TEXT("total_rows"), Names.Num());

	const TArray<TSharedPtr<FJsonValue>>* Wanted = nullptr;
	if (Params->TryGetArrayField(TEXT("row_names"), Wanted))
	{
		TArray<FName> Filtered;
		TArray<FString> Missing;
		for (const TSharedPtr<FJsonValue>& Value : *Wanted)
		{
			const FName Name(*Value->AsString());
			if (Names.Contains(Name))
			{
				Filtered.Add(Name);
			}
			else
			{
				Missing.Add(Value->AsString());
			}
		}
		if (Missing.Num() > 0)
		{
			Data->SetArrayField(TEXT("missing_rows"), DataTool::StringArray(Missing));
		}
		Names = MoveTemp(Filtered);
	}

	const int32 Limit = FMath::Clamp(ExtractOptionalNumber<int32>(Params, TEXT("limit"), DataTool::DefaultRowLimit), 1, DataTool::MaxRowLimit);
	TSharedPtr<FJsonObject> Rows = MakeShared<FJsonObject>();
	for (int32 Index = 0; Index < Names.Num() && Index < Limit; ++Index)
	{
		Rows->SetObjectField(Names[Index].ToString(), DataTool::RowJson(Table, Table->FindRowUnchecked(Names[Index])));
	}
	Data->SetObjectField(TEXT("rows"), Rows);
	Data->SetBoolField(TEXT("truncated"), Names.Num() > Limit);

	return FMCPToolResult::Success(FString::Printf(TEXT("%s: %d row(s), %d column(s)%s"), *Table->GetName(), Table->GetRowNames().Num(), Columns.Num(),
		Names.Num() > Limit ? *FString::Printf(TEXT(", showing %d"), Limit) : TEXT("")), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteSetRow(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UDataTable* Table = LoadTable(Params, Error);
	FString RowNameText;
	if (!Table || !ExtractRequiredString(Params, TEXT("row_name"), RowNameText, Error))
	{
		return Error.GetValue();
	}
	const FName RowName(*RowNameText);

	const TSharedPtr<FJsonObject>* Values = nullptr;
	Params->TryGetObjectField(TEXT("values"), Values);

	uint8* Row = Table->FindRowUnchecked(RowName);
	const bool bCreated = Row == nullptr;
	if (bCreated)
	{
		if (!ExtractOptionalBool(Params, TEXT("create_if_missing"), true))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("Row '%s' not found in %s"), *RowNameText, *Table->GetName()));
		}
		Table->Modify();
		Row = FDataTableEditorUtils::AddRow(Table, RowName);
		if (!Row)
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("Could not add row '%s'"), *RowNameText));
		}
	}
	else if (!Values || (*Values)->Values.Num() == 0)
	{
		return FMCPToolResult::Error(TEXT("Nothing to change: pass 'values' with {Column: value}"));
	}

	TArray<FString> Changed;
	if (Values)
	{
		FDataTableEditorUtils::BroadcastPreChange(Table, FDataTableEditorUtils::EDataTableChangeInfo::RowData);
		Table->Modify();
		FString ValueError;
		const bool bApplied = DataTool::ApplyRowValues(Table, Row, *Values, Changed, ValueError);
		Table->HandleDataTableChanged(RowName);
		FDataTableEditorUtils::BroadcastPostChange(Table, FDataTableEditorUtils::EDataTableChangeInfo::RowData);
		if (!bApplied)
		{
			return FMCPToolResult::Error(bCreated
				? FString::Printf(TEXT("Added row '%s' but %s"), *RowNameText, *ValueError)
				: ValueError);
		}
	}
	Table->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("row_name"), RowNameText);
	Data->SetBoolField(TEXT("created"), bCreated);
	Data->SetArrayField(TEXT("changed"), DataTool::StringArray(Changed));
	Data->SetObjectField(TEXT("row"), DataTool::RowJson(Table, Row));
	return FMCPToolResult::Success(bCreated
		? FString::Printf(TEXT("Added row '%s' to %s%s"), *RowNameText, *Table->GetName(), Changed.Num() ? *(TEXT(" with ") + FString::Join(Changed, TEXT(", "))) : TEXT(""))
		: FString::Printf(TEXT("Updated row '%s' in %s: %s"), *RowNameText, *Table->GetName(), *FString::Join(Changed, TEXT(", "))), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteRemoveRow(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UDataTable* Table = LoadTable(Params, Error);
	FString RowName;
	if (!Table || !ExtractRequiredString(Params, TEXT("row_name"), RowName, Error))
	{
		return Error.GetValue();
	}
	if (!Table->FindRowUnchecked(FName(*RowName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Row '%s' not found in %s"), *RowName, *Table->GetName()));
	}

	Table->Modify();
	if (!FDataTableEditorUtils::RemoveRow(Table, FName(*RowName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Could not remove row '%s'"), *RowName));
	}
	Table->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("row_name"), RowName);
	Data->SetNumberField(TEXT("total_rows"), Table->GetRowNames().Num());
	return FMCPToolResult::Success(FString::Printf(TEXT("Removed row '%s' from %s"), *RowName, *Table->GetName()), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteRenameRow(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UDataTable* Table = LoadTable(Params, Error);
	FString OldName, NewName;
	if (!Table || !ExtractRequiredString(Params, TEXT("row_name"), OldName, Error) || !ExtractRequiredString(Params, TEXT("new_name"), NewName, Error))
	{
		return Error.GetValue();
	}
	if (!Table->FindRowUnchecked(FName(*OldName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Row '%s' not found in %s"), *OldName, *Table->GetName()));
	}
	if (Table->FindRowUnchecked(FName(*NewName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("A row named '%s' already exists"), *NewName));
	}

	Table->Modify();
	if (!FDataTableEditorUtils::RenameRow(Table, FName(*OldName), FName(*NewName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Could not rename row '%s'"), *OldName));
	}
	Table->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("row_name"), NewName);
	return FMCPToolResult::Success(FString::Printf(TEXT("Renamed row '%s' to '%s'"), *OldName, *NewName), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteCreateDataAsset(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString AssetName, PackageName, ClassName;
	if (!ValidateNewAsset(Params, TEXT("/Game/Data"), AssetName, PackageName, Error)
		|| !ExtractRequiredString(Params, TEXT("asset_class"), ClassName, Error))
	{
		return Error.GetValue();
	}

	FString ClassError;
	UClass* AssetClass = DataTool::ResolveDataAssetClass(ClassName, ClassError);
	if (!AssetClass)
	{
		return FMCPToolResult::Error(ClassError);
	}

	UPackage* Package = CreatePackage(*PackageName);
	UDataAsset* Asset = NewObject<UDataAsset>(Package, AssetClass, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	FAssetRegistryModule::AssetCreated(Asset);
	Package->MarkPackageDirty();

	TArray<FString> Changed;
	const TSharedPtr<FJsonObject>* Values = nullptr;
	if (Params->TryGetObjectField(TEXT("values"), Values))
	{
		FString ValueError;
		if (!DataTool::ApplyObjectValues(Asset, *Values, Changed, ValueError))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("Created %s but %s"), *Asset->GetPathName(), *ValueError));
		}
		Asset->PostEditChange();
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), Asset->GetPathName());
	Data->SetStringField(TEXT("asset_class"), AssetClass->GetPathName());
	Data->SetArrayField(TEXT("changed"), DataTool::StringArray(Changed));
	return FMCPToolResult::Success(FString::Printf(TEXT("Created Data Asset %s (%s)"), *Asset->GetPathName(), *AssetClass->GetName()), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteGetDataAsset(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("asset_path"), Path, Error) || !ValidateBlueprintPathParam(Path, Error))
	{
		return Error.GetValue();
	}
	UDataAsset* Asset = LoadObject<UDataAsset>(nullptr, *Path);
	if (!Asset)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Data Asset not found: %s"), *Path));
	}

	TSharedPtr<FJsonObject> Properties = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Types;
	for (const FProperty* Property : DataTool::GetEditableProperties(Asset->GetClass()))
	{
		Properties->SetStringField(Property->GetName(), DataTool::ValueAsText(Property, Asset, Asset, false));
		TSharedPtr<FJsonObject> Type = MakeShared<FJsonObject>();
		Type->SetStringField(TEXT("name"), Property->GetName());
		Type->SetStringField(TEXT("type"), Property->GetCPPType());
		Types.Add(MakeShared<FJsonValueObject>(Type));
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), Asset->GetPathName());
	Data->SetStringField(TEXT("asset_class"), Asset->GetClass()->GetPathName());
	Data->SetArrayField(TEXT("property_types"), Types);
	Data->SetObjectField(TEXT("properties"), Properties);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s (%s): %d editable properties"), *Asset->GetName(), *Asset->GetClass()->GetName(), Types.Num()), Data);
}

FMCPToolResult FMCPTool_Data::ExecuteSetDataAsset(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("asset_path"), Path, Error) || !ValidateBlueprintPathParam(Path, Error))
	{
		return Error.GetValue();
	}
	UDataAsset* Asset = LoadObject<UDataAsset>(nullptr, *Path);
	if (!Asset)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Data Asset not found: %s"), *Path));
	}
	const TSharedPtr<FJsonObject>* Values = nullptr;
	if (!Params->TryGetObjectField(TEXT("values"), Values) || (*Values)->Values.Num() == 0)
	{
		return FMCPToolResult::Error(TEXT("Nothing to change: pass 'values' with {Property: value}"));
	}

	Asset->Modify();
	TArray<FString> Changed;
	FString ValueError;
	if (!DataTool::ApplyObjectValues(Asset, *Values, Changed, ValueError))
	{
		return FMCPToolResult::Error(ValueError);
	}
	Asset->PostEditChange();
	Asset->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("asset_path"), Asset->GetPathName());
	Data->SetArrayField(TEXT("changed"), DataTool::StringArray(Changed));
	return FMCPToolResult::Success(FString::Printf(TEXT("Updated %s: %s"), *Asset->GetName(), *FString::Join(Changed, TEXT(", "))), Data);
}
