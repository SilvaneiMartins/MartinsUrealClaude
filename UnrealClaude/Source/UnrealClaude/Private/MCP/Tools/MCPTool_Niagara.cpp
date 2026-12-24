// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_Niagara.h"
#include "MCP/MCPParamValidator.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeUtils.h"

#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraActor.h"
#include "NiagaraTypes.h"
#include "NiagaraVariant.h"
#include "NiagaraParameterStore.h"
#include "NiagaraUserRedirectionParameterStore.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Dom/JsonValue.h"

namespace NiagaraTool
{
	const TCHAR* ValidOperations = TEXT("list_templates, create_system, get_parameters, set_parameters, spawn_system");
	const TCHAR* EngineTemplates = TEXT("/Niagara/DefaultAssets/Templates/Systems");
	const FString UserPrefix = TEXT("User.");

	/** "Speed" and "User.Speed" both name the user parameter User.Speed */
	FString ToUserName(const FString& Name)
	{
		return Name.StartsWith(UserPrefix) ? Name : UserPrefix + Name;
	}

	FString TypeLabel(const FNiagaraTypeDefinition& Type)
	{
		if (Type == FNiagaraTypeDefinition::GetFloatDef()) return TEXT("float");
		if (Type == FNiagaraTypeDefinition::GetIntDef()) return TEXT("int");
		if (Type == FNiagaraTypeDefinition::GetBoolDef()) return TEXT("bool");
		if (Type == FNiagaraTypeDefinition::GetVec2Def()) return TEXT("vector2");
		if (Type == FNiagaraTypeDefinition::GetVec3Def()) return TEXT("vector3");
		if (Type == FNiagaraTypeDefinition::GetVec4Def()) return TEXT("vector4");
		if (Type == FNiagaraTypeDefinition::GetPositionDef()) return TEXT("position");
		if (Type == FNiagaraTypeDefinition::GetColorDef()) return TEXT("color");
		if (Type.IsDataInterface()) return FString::Printf(TEXT("data interface (%s, not editable here)"), *Type.GetName());
		if (Type.IsUObject()) return FString::Printf(TEXT("asset (%s)"), Type.GetClass() ? *Type.GetClass()->GetName() : TEXT("Object"));
		return FString::Printf(TEXT("%s (not editable here)"), *Type.GetName());
	}

	TArray<double> ReadNumbers(const TSharedPtr<FJsonValue>& Value, const TArray<FString>& Keys)
	{
		TArray<double> Numbers;
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (Value->TryGetArray(Array))
		{
			for (const TSharedPtr<FJsonValue>& Item : *Array)
			{
				Numbers.Add(Item->AsNumber());
			}
		}
		else if (Value->TryGetObject(Object))
		{
			for (const FString& Key : Keys)
			{
				double Number = 0.0;
				if (!(*Object)->TryGetNumberField(Key, Number))
				{
					break;
				}
				Numbers.Add(Number);
			}
		}
		return Numbers;
	}

	/** Value bytes for a parameter type from JSON; objects are returned in OutObject */
	bool ParseValue(const FNiagaraTypeDefinition& Type, const TSharedPtr<FJsonValue>& Value, TArray<uint8>& OutBytes, UObject*& OutObject, FString& OutError)
	{
		auto Store = [&OutBytes](const auto& Data)
		{
			OutBytes.SetNumUninitialized(sizeof(Data));
			FMemory::Memcpy(OutBytes.GetData(), &Data, sizeof(Data));
		};
		auto NeedNumbers = [&](const TArray<FString>& Keys, TArray<double>& Out)
		{
			Out = ReadNumbers(Value, Keys);
			if (Out.Num() < Keys.Num())
			{
				OutError = FString::Printf(TEXT("expected {%s} or an array of %d numbers"), *FString::Join(Keys, TEXT(",")), Keys.Num());
				return false;
			}
			return true;
		};

		TArray<double> N;
		if (Type == FNiagaraTypeDefinition::GetFloatDef())
		{
			double Number = 0.0;
			if (!Value->TryGetNumber(Number)) { OutError = TEXT("expected a number"); return false; }
			Store(static_cast<float>(Number));
		}
		else if (Type == FNiagaraTypeDefinition::GetIntDef())
		{
			double Number = 0.0;
			if (!Value->TryGetNumber(Number)) { OutError = TEXT("expected a number"); return false; }
			Store(static_cast<int32>(FMath::RoundToDouble(Number)));
		}
		else if (Type == FNiagaraTypeDefinition::GetBoolDef())
		{
			bool bValue = false;
			if (!Value->TryGetBool(bValue)) { OutError = TEXT("expected true or false"); return false; }
			Store(FNiagaraBool(bValue));
		}
		else if (Type == FNiagaraTypeDefinition::GetVec2Def())
		{
			if (!NeedNumbers({ TEXT("x"), TEXT("y") }, N)) return false;
			Store(FVector2f(N[0], N[1]));
		}
		else if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
		{
			if (!NeedNumbers({ TEXT("x"), TEXT("y"), TEXT("z") }, N)) return false;
			Store(FVector3f(N[0], N[1], N[2]));
		}
		else if (Type == FNiagaraTypeDefinition::GetVec4Def())
		{
			if (!NeedNumbers({ TEXT("x"), TEXT("y"), TEXT("z"), TEXT("w") }, N)) return false;
			Store(FVector4f(N[0], N[1], N[2], N[3]));
		}
		else if (Type == FNiagaraTypeDefinition::GetColorDef())
		{
			FString Hex;
			if (Value->TryGetString(Hex))
			{
				Hex.RemoveFromStart(TEXT("#"));
				if (Hex.Len() != 6 && Hex.Len() != 8) { OutError = TEXT("expected {r,g,b,a} or \"#RRGGBB\""); return false; }
				Store(FLinearColor::FromSRGBColor(FColor::FromHex(Hex)));
			}
			else
			{
				N = ReadNumbers(Value, { TEXT("r"), TEXT("g"), TEXT("b"), TEXT("a") });
				if (N.Num() < 3) { OutError = TEXT("expected {r,g,b,a} (0-1, values above 1 glow) or \"#RRGGBB\""); return false; }
				Store(FLinearColor(N[0], N[1], N[2], N.Num() > 3 ? N[3] : 1.0));
			}
		}
		else if (Type.IsUObject() && !Type.IsDataInterface())
		{
			FString Path;
			if (!Value->TryGetString(Path)) { OutError = TEXT("expected an asset path"); return false; }
			OutObject = Path.IsEmpty() ? nullptr : LoadObject<UObject>(nullptr, *Path);
			if (!Path.IsEmpty() && !OutObject) { OutError = FString::Printf(TEXT("asset not found: %s"), *Path); return false; }
			if (OutObject && Type.GetClass() && !OutObject->IsA(Type.GetClass()))
			{
				OutError = FString::Printf(TEXT("%s is not a %s"), *Path, *Type.GetClass()->GetName());
				return false;
			}
		}
		else
		{
			OutError = FString::Printf(TEXT("type %s can't be set by this tool"), *TypeLabel(Type));
			return false;
		}
		return true;
	}

	TSharedPtr<FJsonValue> ValueJson(const FNiagaraTypeDefinition& Type, const uint8* Data, const UObject* Object)
	{
		auto Vector = [](std::initializer_list<TPair<const TCHAR*, double>> Fields)
		{
			TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
			for (const auto& Field : Fields)
			{
				Json->SetNumberField(Field.Key, Field.Value);
			}
			return MakeShared<FJsonValueObject>(Json);
		};

		if (Type.IsUObject() && !Type.IsDataInterface())
		{
			return MakeShared<FJsonValueString>(Object ? Object->GetPathName() : FString());
		}
		if (!Data)
		{
			return MakeShared<FJsonValueNull>();
		}
		if (Type == FNiagaraTypeDefinition::GetFloatDef()) return MakeShared<FJsonValueNumber>(*reinterpret_cast<const float*>(Data));
		if (Type == FNiagaraTypeDefinition::GetIntDef()) return MakeShared<FJsonValueNumber>(*reinterpret_cast<const int32*>(Data));
		if (Type == FNiagaraTypeDefinition::GetBoolDef()) return MakeShared<FJsonValueBoolean>(reinterpret_cast<const FNiagaraBool*>(Data)->GetValue());
		if (Type == FNiagaraTypeDefinition::GetVec2Def())
		{
			const FVector2f& V = *reinterpret_cast<const FVector2f*>(Data);
			return Vector({ { TEXT("x"), V.X }, { TEXT("y"), V.Y } });
		}
		if (Type == FNiagaraTypeDefinition::GetVec3Def() || Type == FNiagaraTypeDefinition::GetPositionDef())
		{
			const FVector3f& V = *reinterpret_cast<const FVector3f*>(Data);
			return Vector({ { TEXT("x"), V.X }, { TEXT("y"), V.Y }, { TEXT("z"), V.Z } });
		}
		if (Type == FNiagaraTypeDefinition::GetVec4Def())
		{
			const FVector4f& V = *reinterpret_cast<const FVector4f*>(Data);
			return Vector({ { TEXT("x"), V.X }, { TEXT("y"), V.Y }, { TEXT("z"), V.Z }, { TEXT("w"), V.W } });
		}
		if (Type == FNiagaraTypeDefinition::GetColorDef())
		{
			const FLinearColor& C = *reinterpret_cast<const FLinearColor*>(Data);
			return Vector({ { TEXT("r"), C.R }, { TEXT("g"), C.G }, { TEXT("b"), C.B }, { TEXT("a"), C.A } });
		}
		return MakeShared<FJsonValueNull>();
	}

	const FNiagaraVariableWithOffset* FindUserParameter(const FNiagaraParameterStore& Store, const FString& Name)
	{
		const FString FullName = ToUserName(Name);
		for (const FNiagaraVariableWithOffset& Variable : Store.ReadParameterVariables())
		{
			if (Variable.GetName().ToString().Equals(FullName, ESearchCase::IgnoreCase))
			{
				return &Variable;
			}
		}
		return nullptr;
	}

	FString ListNames(const FNiagaraParameterStore& Store)
	{
		TArray<FString> Names;
		for (const FNiagaraVariableWithOffset& Variable : Store.ReadParameterVariables())
		{
			FString Name = Variable.GetName().ToString();
			Name.RemoveFromStart(UserPrefix);
			Names.Add(Name);
		}
		return Names.Num() > 0 ? FString::Join(Names, TEXT(", ")) : FString(TEXT("(none)"));
	}
}

FMCPToolInfo FMCPTool_Niagara::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("niagara");
	Info.Description = TEXT(
		"Niagara VFX: start systems from engine templates and tune their exposed User parameters.\n"
		"Operations: list_templates, create_system, get_parameters, set_parameters, spawn_system.\n"
		"get/set_parameters work on a system asset (system_path: changes the defaults) or on a level actor (actor_name: per-actor overrides). "
		"Parameter types: float, int, bool, vector2/3/4 ({x,y,z,w} or array), position, color ({r,g,b,a} or \"#RRGGBB\"), asset path.");

	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"),
		TEXT("Operation: list_templates, create_system, get_parameters, set_parameters, spawn_system"), true));
	Info.Parameters.Add(FMCPToolParameter(TEXT("path_filter"), TEXT("string"),
		TEXT("list_templates: folder to list Niagara Systems from (default: engine templates /Niagara/DefaultAssets/Templates/Systems)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("template"), TEXT("string"), TEXT("create_system: template or existing system path to copy")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_name"), TEXT("string"), TEXT("create_system: new asset name, e.g. NS_Fogo")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("package_path"), TEXT("string"), TEXT("create_system: folder (default /Game/VFX)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("system_path"), TEXT("string"), TEXT("Niagara System asset path (get/set_parameters, spawn_system)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("actor_name"), TEXT("string"),
		TEXT("Level actor with a Niagara component (get/set_parameters: per-actor overrides; spawn_system: label of the new actor)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("values"), TEXT("object"),
		TEXT("set_parameters: {ParameterName: value}; names with or without the 'User.' prefix")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("location"), TEXT("object"), TEXT("spawn_system: {x,y,z}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("rotation"), TEXT("object"), TEXT("spawn_system: {pitch,yaw,roll}")));

	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_Niagara::Execute(const TSharedRef<FJsonObject>& Params)
{
	FString Operation;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("operation"), Operation, Error))
	{
		return Error.GetValue();
	}

	Operation = Operation.ToLower();
	if (Operation == TEXT("list_templates"))
	{
		return ExecuteListTemplates(Params);
	}
	if (Operation == TEXT("create_system"))
	{
		return ExecuteCreateSystem(Params);
	}
	if (Operation == TEXT("get_parameters"))
	{
		return ExecuteGetParameters(Params);
	}
	if (Operation == TEXT("set_parameters"))
	{
		return ExecuteSetParameters(Params);
	}
	if (Operation == TEXT("spawn_system"))
	{
		return ExecuteSpawnSystem(Params);
	}

	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: %s"), *Operation, NiagaraTool::ValidOperations));
}

UNiagaraSystem* FMCPTool_Niagara::LoadSystem(const FString& Path, TOptional<FMCPToolResult>& OutError) const
{
	if (Path.Contains(TEXT("..")))
	{
		OutError = FMCPToolResult::Error(TEXT("Path cannot contain '..'"));
		return nullptr;
	}
	UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *Path);
	if (!System)
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("Niagara System not found: %s. Use list_templates to find one."), *Path));
	}
	return System;
}

bool FMCPTool_Niagara::ResolveTarget(const TSharedRef<FJsonObject>& Params, UNiagaraSystem*& OutSystem, UNiagaraComponent*& OutComponent,
	TOptional<FMCPToolResult>& OutError) const
{
	OutSystem = nullptr;
	OutComponent = nullptr;

	const FString ActorName = ExtractOptionalString(Params, TEXT("actor_name"));
	if (!ActorName.IsEmpty())
	{
		UWorld* World = nullptr;
		if (TOptional<FMCPToolResult> ContextError = ValidateEditorContext(World))
		{
			OutError = ContextError;
			return false;
		}
		AActor* Actor = FindActorByNameOrLabel(World, ActorName);
		if (!Actor)
		{
			OutError = FMCPToolResult::Error(FString::Printf(TEXT("Actor not found: %s"), *ActorName));
			return false;
		}
		OutComponent = Actor->FindComponentByClass<UNiagaraComponent>();
		if (!OutComponent || !OutComponent->GetAsset())
		{
			OutError = FMCPToolResult::Error(FString::Printf(TEXT("'%s' has no Niagara component with a system"), *ActorName));
			return false;
		}
		OutSystem = OutComponent->GetAsset();
		return true;
	}

	FString Path;
	if (!ExtractRequiredString(Params, TEXT("system_path"), Path, OutError))
	{
		OutError = FMCPToolResult::Error(TEXT("Pass system_path (asset defaults) or actor_name (overrides on a level actor)"));
		return false;
	}
	OutSystem = LoadSystem(Path, OutError);
	return OutSystem != nullptr;
}

FMCPToolResult FMCPTool_Niagara::ExecuteListTemplates(const TSharedRef<FJsonObject>& Params)
{
	FString Folder = ExtractOptionalString(Params, TEXT("path_filter"), NiagaraTool::EngineTemplates);
	Folder.RemoveFromEnd(TEXT("/"));
	if (Folder.Contains(TEXT("..")))
	{
		return FMCPToolResult::Error(TEXT("Path cannot contain '..'"));
	}

	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	FARFilter Filter;
	Filter.ClassPaths.Add(UNiagaraSystem::StaticClass()->GetClassPathName());
	Filter.PackagePaths.Add(FName(*Folder));
	Filter.bRecursivePaths = true;
	TArray<FAssetData> Assets;
	Registry.GetAssets(Filter, Assets);
	Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });

	TArray<TSharedPtr<FJsonValue>> List;
	FString Lines;
	for (const FAssetData& Asset : Assets)
	{
		const FString Path = Asset.GetObjectPathString();
		FString Description;
		Asset.GetTagValue(TEXT("TemplateAssetDescription"), Description);

		TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("name"), Asset.AssetName.ToString());
		Entry->SetStringField(TEXT("path"), Path);
		if (!Description.IsEmpty())
		{
			Entry->SetStringField(TEXT("description"), Description);
		}
		List.Add(MakeShared<FJsonValueObject>(Entry));
		Lines += FString::Printf(TEXT("- %s (%s)\n"), *Asset.AssetName.ToString(), *Path);
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("path_filter"), Folder);
	Data->SetArrayField(TEXT("systems"), List);
	return FMCPToolResult::Success(List.Num() > 0
		? FString::Printf(TEXT("%d Niagara System(s) in %s:\n%s"), List.Num(), *Folder, *Lines)
		: FString::Printf(TEXT("No Niagara Systems in %s"), *Folder), Data);
}

FMCPToolResult FMCPTool_Niagara::ExecuteCreateSystem(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString TemplatePath, AssetName;
	if (!ExtractRequiredString(Params, TEXT("template"), TemplatePath, Error) || !ExtractRequiredString(Params, TEXT("asset_name"), AssetName, Error))
	{
		return Error.GetValue();
	}
	FText NameError;
	if (!FName::IsValidXName(AssetName, INVALID_OBJECTNAME_CHARACTERS INVALID_LONGPACKAGE_CHARACTERS, &NameError))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Invalid asset name '%s': %s"), *AssetName, *NameError.ToString()));
	}
	FString PackagePath = ExtractOptionalString(Params, TEXT("package_path"), TEXT("/Game/VFX"));
	if (!ValidateBlueprintPathParam(PackagePath, Error))
	{
		return Error.GetValue();
	}
	PackagePath.RemoveFromEnd(TEXT("/"));
	if (FPackageName::DoesPackageExist(PackagePath / AssetName) || FindObject<UObject>(nullptr, *(PackagePath / AssetName + TEXT(".") + AssetName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("An asset already exists at %s"), *(PackagePath / AssetName)));
	}

	UNiagaraSystem* Template = LoadSystem(TemplatePath, Error);
	if (!Template)
	{
		return Error.GetValue();
	}

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
	UNiagaraSystem* System = Cast<UNiagaraSystem>(AssetTools.DuplicateAsset(AssetName, PackagePath, Template));
	if (!System)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Could not copy %s"), *TemplatePath));
	}

	// A copy of an engine template would otherwise show up as a template in the "new system" wizard
	if (FEnumProperty* Visibility = FindFProperty<FEnumProperty>(UNiagaraSystem::StaticClass(), TEXT("LibraryVisibility")))
	{
		const int64 Unexposed = Visibility->GetEnum()->GetValueByNameString(TEXT("Unexposed"));
		if (Unexposed != INDEX_NONE)
		{
			Visibility->GetUnderlyingProperty()->SetIntPropertyValue(Visibility->ContainerPtrToValuePtr<void>(System), Unexposed);
		}
	}
	System->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("system_path"), System->GetPathName());
	Data->SetStringField(TEXT("template"), Template->GetPathName());
	Data->SetStringField(TEXT("user_parameters"), NiagaraTool::ListNames(System->GetExposedParameters()));
	return FMCPToolResult::Success(FString::Printf(TEXT("Created %s from %s. User parameters: %s"), *System->GetPathName(), *Template->GetName(),
		*NiagaraTool::ListNames(System->GetExposedParameters())), Data);
}

FMCPToolResult FMCPTool_Niagara::ExecuteGetParameters(const TSharedRef<FJsonObject>& Params)
{
	UNiagaraSystem* System = nullptr;
	UNiagaraComponent* Component = nullptr;
	TOptional<FMCPToolResult> Error;
	if (!ResolveTarget(Params, System, Component, Error))
	{
		return Error.GetValue();
	}

	const FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();
	TArray<TSharedPtr<FJsonValue>> List;
	FString Lines;
	for (const FNiagaraVariableWithOffset& Variable : Store.ReadParameterVariables())
	{
		const FNiagaraTypeDefinition& Type = Variable.GetType();
		FString Name = Variable.GetName().ToString();
		Name.RemoveFromStart(NiagaraTool::UserPrefix);

		TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("name"), Name);
		Entry->SetStringField(TEXT("type"), NiagaraTool::TypeLabel(Type));
		const bool bObject = Type.IsUObject() && !Type.IsDataInterface();
		Entry->SetField(TEXT("default"), NiagaraTool::ValueJson(Type, bObject ? nullptr : Store.GetParameterData(Variable),
			bObject ? Store.GetUObject(Variable.Offset).Get() : nullptr));

		if (Component && Component->HasParameterOverride(Variable))
		{
			const FNiagaraVariant Override = Component->FindParameterOverride(Variable);
			Entry->SetField(TEXT("override"), bObject
				? NiagaraTool::ValueJson(Type, nullptr, Override.GetUObject().Get())
				: NiagaraTool::ValueJson(Type, Override.GetBytes(), nullptr));
		}
		List.Add(MakeShared<FJsonValueObject>(Entry));
		Lines += FString::Printf(TEXT("- %s: %s%s\n"), *Name, *NiagaraTool::TypeLabel(Type), Entry->HasField(TEXT("override")) ? TEXT(" (overridden on this actor)") : TEXT(""));
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("system_path"), System->GetPathName());
	if (Component)
	{
		Data->SetStringField(TEXT("actor_name"), Component->GetOwner()->GetActorLabel());
	}
	Data->SetArrayField(TEXT("parameters"), List);
	return FMCPToolResult::Success(List.Num() > 0
		? FString::Printf(TEXT("%s has %d User parameter(s):\n%s"), *System->GetName(), List.Num(), *Lines)
		: FString::Printf(TEXT("%s exposes no User parameters (add them in the Niagara editor's User Parameters panel)"), *System->GetName()), Data);
}

FMCPToolResult FMCPTool_Niagara::ExecuteSetParameters(const TSharedRef<FJsonObject>& Params)
{
	UNiagaraSystem* System = nullptr;
	UNiagaraComponent* Component = nullptr;
	TOptional<FMCPToolResult> Error;
	if (!ResolveTarget(Params, System, Component, Error))
	{
		return Error.GetValue();
	}
	const TSharedPtr<FJsonObject>* Values = nullptr;
	if (!Params->TryGetObjectField(TEXT("values"), Values) || (*Values)->Values.Num() == 0)
	{
		return FMCPToolResult::Error(TEXT("Nothing to change: pass 'values' with {ParameterName: value}"));
	}

	FNiagaraUserRedirectionParameterStore& Store = System->GetExposedParameters();

	// Validate everything first so a bad value changes nothing
	struct FPending
	{
		FNiagaraVariable Variable;
		TArray<uint8> Bytes;
		UObject* Object = nullptr;
		bool bObject = false;
	};
	TArray<FPending> Pending;
	for (const auto& Pair : (*Values)->Values)
	{
		const FString Name(*Pair.Key);
		const FNiagaraVariableWithOffset* Variable = NiagaraTool::FindUserParameter(Store, Name);
		if (!Variable)
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("%s has no User parameter '%s'. Parameters: %s"), *System->GetName(), *Name, *NiagaraTool::ListNames(Store)));
		}
		FPending Item;
		Item.Variable = FNiagaraVariable(*Variable);
		Item.bObject = Variable->GetType().IsUObject() && !Variable->GetType().IsDataInterface();
		FString Problem;
		if (!NiagaraTool::ParseValue(Variable->GetType(), Pair.Value, Item.Bytes, Item.Object, Problem))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("'%s' (%s): %s"), *Name, *NiagaraTool::TypeLabel(Variable->GetType()), *Problem));
		}
		Pending.Add(MoveTemp(Item));
	}

	TArray<FString> Changed;
	if (Component)
	{
		Component->Modify();
		for (const FPending& Item : Pending)
		{
			Component->SetParameterOverride(Item.Variable, Item.bObject ? FNiagaraVariant(TObjectPtr<UObject>(Item.Object)) : FNiagaraVariant(Item.Bytes));
			Changed.Add(Item.Variable.GetName().ToString());
		}
		Component->GetOwner()->MarkPackageDirty();
	}
	else
	{
		System->Modify();
		for (const FPending& Item : Pending)
		{
			if (Item.bObject)
			{
				Store.SetUObject(Item.Object, Item.Variable);
			}
			else
			{
				const int32 Offset = Store.IndexOf(Item.Variable);
				Store.SetParameterData(Item.Bytes.GetData(), Offset, Item.Bytes.Num());
			}
			Changed.Add(Item.Variable.GetName().ToString());
		}
		Store.OnParameterChange();
		System->MarkPackageDirty();
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("system_path"), System->GetPathName());
	Data->SetStringField(TEXT("target"), Component ? TEXT("actor override") : TEXT("asset default"));
	TArray<TSharedPtr<FJsonValue>> ChangedJson;
	for (const FString& Name : Changed)
	{
		ChangedJson.Add(MakeShared<FJsonValueString>(Name));
	}
	Data->SetArrayField(TEXT("changed"), ChangedJson);
	return FMCPToolResult::Success(Component
		? FString::Printf(TEXT("Overrode on '%s': %s"), *Component->GetOwner()->GetActorLabel(), *FString::Join(Changed, TEXT(", ")))
		: FString::Printf(TEXT("Changed defaults of %s: %s"), *System->GetName(), *FString::Join(Changed, TEXT(", "))), Data);
}

FMCPToolResult FMCPTool_Niagara::ExecuteSpawnSystem(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("system_path"), Path, Error))
	{
		return Error.GetValue();
	}
	UNiagaraSystem* System = LoadSystem(Path, Error);
	if (!System)
	{
		return Error.GetValue();
	}
	UWorld* World = nullptr;
	if (TOptional<FMCPToolResult> ContextError = ValidateEditorContext(World))
	{
		return ContextError.GetValue();
	}

	const FVector Location = ExtractVectorParam(Params, TEXT("location"), FVector::ZeroVector);
	const FRotator Rotation = ExtractRotatorParam(Params, TEXT("rotation"), FRotator::ZeroRotator);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANiagaraActor* Actor = World->SpawnActor<ANiagaraActor>(ANiagaraActor::StaticClass(), FTransform(Rotation, Location), SpawnParams);
	if (!Actor || !Actor->GetNiagaraComponent())
	{
		return FMCPToolResult::Error(TEXT("Failed to spawn the Niagara actor"));
	}
	Actor->GetNiagaraComponent()->SetAsset(System);

	const FString Label = ExtractOptionalString(Params, TEXT("actor_name"));
	Actor->SetActorLabel(Label.IsEmpty() ? System->GetName() : Label);
	MarkWorldDirty(World);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("actor_name"), Actor->GetActorLabel());
	Data->SetStringField(TEXT("system_path"), System->GetPathName());
	Data->SetObjectField(TEXT("location"), UnrealClaudeJsonUtils::VectorToJson(Location));
	return FMCPToolResult::Success(FString::Printf(TEXT("Placed '%s' (%s) at %s"), *Actor->GetActorLabel(), *System->GetName(), *Location.ToCompactString()), Data);
}
