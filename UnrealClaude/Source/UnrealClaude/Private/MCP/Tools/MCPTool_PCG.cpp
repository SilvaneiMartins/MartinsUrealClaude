// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_PCG.h"
#include "MCP/MCPParamValidator.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeUtils.h"

#include "PCGComponent.h"
#include "PCGEdge.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "PCGSettings.h"
#include "PCGVolume.h"

#include "ActorFactories/ActorFactory.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Builders/CubeBuilder.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "JsonObjectConverter.h"
#include "UObject/UObjectIterator.h"

namespace PCGTool
{
	const TCHAR* ValidOperations = TEXT("create_graph, get_graph, list_node_types, add_node, set_node, remove_node, connect, disconnect, spawn_volume, generate, cleanup, get_status");
	constexpr int32 MaxValueLength = 400;

	/** "UPCGSurfaceSamplerSettings", "Surface Sampler" and "SurfaceSampler" compare equal */
	FString Normalize(const FString& Name)
	{
		FString Result = Name.Replace(TEXT(" "), TEXT("")).ToLower();
		Result.RemoveFromStart(TEXT("upcg"));
		Result.RemoveFromStart(TEXT("pcg"));
		Result.RemoveFromEnd(TEXT("settings"));
		return Result;
	}

	FString TypeTitle(const UClass* Class)
	{
		const FString Title = Class->GetDefaultObject<UPCGSettings>()->GetDefaultNodeTitle().ToString();
		return Title.IsEmpty() || Title == TEXT("None") ? Class->GetName() : Title;
	}

	TArray<UClass*> GetNodeTypes()
	{
		TArray<UClass*> Result;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			if (It->IsChildOf(UPCGSettings::StaticClass()) && !It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists | CLASS_Hidden)
				&& It->GetDefaultObject<UPCGSettings>()->GetType() != EPCGSettingsType::InputOutput)
			{
				Result.Add(*It);
			}
		}
		Result.Sort([](const UClass& A, const UClass& B) { return A.GetName() < B.GetName(); });
		return Result;
	}

	UClass* FindNodeType(const FString& Name)
	{
		const FString Wanted = Normalize(Name);
		UClass* ByTitle = nullptr;
		for (UClass* Class : GetNodeTypes())
		{
			if (Normalize(Class->GetName()) == Wanted || Class->GetPathName() == Name)
			{
				return Class;
			}
			if (!ByTitle && Normalize(TypeTitle(Class)) == Wanted)
			{
				ByTitle = Class;
			}
		}
		return ByTitle;
	}

	FString NodeId(const UPCGGraph* Graph, const UPCGNode* Node)
	{
		return Node == Graph->GetInputNode() ? TEXT("input") : Node == Graph->GetOutputNode() ? TEXT("output") : Node->GetName();
	}

	FString PinNames(const TArray<TObjectPtr<UPCGPin>>& Pins)
	{
		TArray<FString> Names;
		for (const UPCGPin* Pin : Pins)
		{
			Names.Add(Pin->Properties.Label.ToString());
		}
		return Names.Num() > 0 ? FString::Join(Names, TEXT(", ")) : FString(TEXT("(none)"));
	}

	bool IsEditable(const FProperty* Property)
	{
		return Property->HasAnyPropertyFlags(CPF_Edit) && !Property->HasAnyPropertyFlags(CPF_Deprecated | CPF_Transient | CPF_EditConst);
	}

	/** Settings object created inside the node (its reference is read-only, its content isn't) */
	UObject* GetInnerSettings(const FProperty* Property, const void* Container, const UObject* Settings)
	{
		const FObjectProperty* ObjectProperty = CastField<FObjectProperty>(Property);
		UObject* Object = ObjectProperty && Property->HasAnyPropertyFlags(CPF_Edit) ? ObjectProperty->GetObjectPropertyValue_InContainer(Container) : nullptr;
		// Anything else is a shared asset
		return Object && Object->IsIn(Settings) ? Object : nullptr;
	}

	/** A setting to change: "Name", or "Name.Inner" through structs and instanced objects */
	struct FSetting
	{
		FProperty* Property = nullptr;
		void* Container = nullptr;
		/** Object that holds the property, and its property in the node settings (what the change is reported for) */
		UObject* Owner = nullptr;
		FProperty* TopProperty = nullptr;
	};

	bool FindSetting(UPCGSettings* Settings, const FString& Path, FSetting& Out, FString& OutError)
	{
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("."));
		const UStruct* Struct = Settings->GetClass();
		Out.Container = Settings;
		Out.Owner = Settings;
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			Out.Property = FindFProperty<FProperty>(Struct, *Parts[Index]);
			const bool bLast = Index == Parts.Num() - 1;
			UObject* Inner = Out.Property && !bLast ? GetInnerSettings(Out.Property, Out.Container, Settings) : nullptr;
			if (!Out.Property || (!Inner && !IsEditable(Out.Property)))
			{
				TArray<FString> Names;
				for (TFieldIterator<FProperty> It(Struct); It; ++It)
				{
					if (IsEditable(*It))
					{
						Names.Add(It->GetName());
					}
					else if (GetInnerSettings(*It, Out.Container, Settings))
					{
						Names.Add(It->GetName() + TEXT(".*"));
					}
				}
				OutError = FString::Printf(TEXT("%s has no setting '%s'. Available: %s"), *Struct->GetName(), *Parts[Index], *FString::Join(Names, TEXT(", ")));
				return false;
			}
			if (Index == 0)
			{
				Out.TopProperty = Out.Property;
			}
			if (bLast)
			{
				return true;
			}

			void* Value = Out.Property->ContainerPtrToValuePtr<void>(Out.Container);
			if (const FStructProperty* StructProperty = CastField<FStructProperty>(Out.Property))
			{
				Struct = StructProperty->Struct;
				Out.Container = Value;
				continue;
			}
			if (!Inner)
			{
				OutError = FString::Printf(TEXT("'%s' has no inner settings"), *Parts[Index]);
				return false;
			}
			Struct = Inner->GetClass();
			Out.Container = Inner;
			Out.Owner = Inner;
		}
		OutError = TEXT("empty setting name");
		return false;
	}

	/** Read a JSON value into a buffer of the property's type, without touching the settings */
	bool ParseValue(const FSetting& Setting, const TSharedPtr<FJsonValue>& Json, void* OutValue, FString& OutError)
	{
		FString Text;
		if (UnrealClaudeJsonUtils::JsonScalarToText(Json, Text))
		{
			if (!Setting.Property->ImportText_Direct(*Text, OutValue, Setting.Owner, PPF_None))
			{
				OutError = FString::Printf(TEXT("'%s' is not a valid %s"), *Text, *Setting.Property->GetCPPType());
				return false;
			}
			return true;
		}
		if (!FJsonObjectConverter::JsonValueToUProperty(Json, Setting.Property, OutValue))
		{
			OutError = FString::Printf(TEXT("the JSON value doesn't match %s"), *Setting.Property->GetCPPType());
			return false;
		}
		return true;
	}

	/** Change settings of a node; nothing is changed when a name or value is wrong */
	bool ApplyValues(UPCGSettings* Settings, const TSharedRef<FJsonObject>& Params, TArray<FString>& OutChanged, FString& OutError)
	{
		const TSharedPtr<FJsonObject>* Values = nullptr;
		if (!Params->TryGetObjectField(TEXT("values"), Values))
		{
			return true;
		}

		struct FPending
		{
			FSetting Setting;
			void* Value = nullptr;
		};
		TArray<FPending> Pending;
		ON_SCOPE_EXIT
		{
			for (const FPending& Item : Pending)
			{
				Item.Setting.Property->DestroyValue(Item.Value);
				FMemory::Free(Item.Value);
			}
		};
		for (const auto& Pair : (*Values)->Values)
		{
			const FString Name(*Pair.Key);
			FPending Item;
			if (!FindSetting(Settings, Name, Item.Setting, OutError))
			{
				return false;
			}
			const FProperty* Property = Item.Setting.Property;
			Item.Value = FMemory::Malloc(Property->GetElementSize() * Property->ArrayDim, Property->GetMinAlignment());
			Property->InitializeValue(Item.Value);
			// Struct texts may name only some fields: start from the current value
			Property->CopyCompleteValue(Item.Value, Property->ContainerPtrToValuePtr<void>(Item.Setting.Container));
			Pending.Add(Item);
			if (!ParseValue(Item.Setting, Pair.Value, Item.Value, OutError))
			{
				OutError = Name + TEXT(": ") + OutError;
				return false;
			}
			OutChanged.Add(Name);
		}

		Settings->Modify();
		for (const FPending& Item : Pending)
		{
			Item.Setting.Owner->Modify();
			Settings->PreEditChange(Item.Setting.TopProperty);
			Item.Setting.Property->CopyCompleteValue(Item.Setting.Property->ContainerPtrToValuePtr<void>(Item.Setting.Container), Item.Value);
			FPropertyChangedEvent Event(Item.Setting.TopProperty, EPropertyChangeType::ValueSet);
			// Protected in UPCGSettings
			static_cast<UObject*>(Settings)->PostEditChangeProperty(Event);
		}
		return true;
	}

	/** Whether To already leads to From (an edge From -> To would close a loop) */
	bool Leads(const UPCGNode* Start, const UPCGNode* Target, TSet<const UPCGNode*>& Visited)
	{
		if (Start == Target)
		{
			return true;
		}
		bool bAlready = false;
		Visited.Add(Start, &bAlready);
		if (bAlready)
		{
			return false;
		}
		for (const UPCGPin* Pin : Start->GetOutputPins())
		{
			for (const UPCGEdge* Edge : Pin->Edges)
			{
				if (Edge && Edge->OutputPin && Edge->OutputPin->Node && Leads(Edge->OutputPin->Node, Target, Visited))
				{
					return true;
				}
			}
		}
		return false;
	}

	void Changed(UPCGGraph* Graph)
	{
		// Redraws the graph if its editor is open
		Graph->ForceNotificationForEditor(EPCGChangeType::Structural);
		Graph->MarkPackageDirty();
	}
}

FMCPToolInfo FMCPTool_PCG::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("pcg");
	Info.Description = TEXT(
		"Read and edit PCG (Procedural Content Generation) graphs and generate them in the level.\n\n"
		"Operations:\n"
		"- 'create_graph': asset_name, package_path (default /Game/PCG)\n"
		"- 'get_graph': graph_path; nodes with pins, and edges. With node: that node's settings and values\n"
		"- 'list_node_types': optional filter\n"
		"- 'add_node': graph_path, node_type, optional title, values, position {x,y}\n"
		"- 'set_node': graph_path, node, values and/or title\n"
		"- 'remove_node': graph_path, node\n"
		"- 'connect' / 'disconnect': graph_path, from_node, to_node, optional from_pin, to_pin (default: the first pin)\n"
		"- 'spawn_volume': graph_path, location, size {x,y,z} in cm (default 2000 x 2000 x 2000), actor_name (label)\n"
		"- 'generate' / 'cleanup' / 'get_status': actor_name (actor with a PCG component)\n\n"
		"Nodes are named as in get_graph; 'input' and 'output' are the graph's own nodes. "
		"values: {Setting: value} with Unreal text or JSON; 'Setting.Inner' reaches inner settings, e.g. MeshSelectorParameters.MeshEntries of a Static Mesh Spawner. "
		"Generation runs in the background: call get_status afterwards. Assets are not saved."
	);
	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"), FString(TEXT("One of: ")) + PCGTool::ValidOperations, true));
	Info.Parameters.Add(FMCPToolParameter(TEXT("graph_path"), TEXT("string"), TEXT("PCG Graph asset path")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_name"), TEXT("string"), TEXT("create_graph: name of the new asset")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("package_path"), TEXT("string"), TEXT("create_graph: folder (default /Game/PCG)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("filter"), TEXT("string"), TEXT("list_node_types: text in the name")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("node_type"), TEXT("string"), TEXT("add_node: type from list_node_types, e.g. SurfaceSampler")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("node"), TEXT("string"), TEXT("get_graph, set_node, remove_node: node name")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("title"), TEXT("string"), TEXT("add_node, set_node: node title")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("values"), TEXT("object"), TEXT("add_node, set_node: {Setting: value}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("position"), TEXT("object"), TEXT("add_node: {x,y} in the graph (default: right of the last node)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("from_node"), TEXT("string"), TEXT("connect, disconnect: source node")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("from_pin"), TEXT("string"), TEXT("connect, disconnect: output pin")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("to_node"), TEXT("string"), TEXT("connect, disconnect: destination node")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("to_pin"), TEXT("string"), TEXT("connect, disconnect: input pin")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("actor_name"), TEXT("string"), TEXT("Actor with a PCG component; spawn_volume: label of the new volume")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("location"), TEXT("object"), TEXT("spawn_volume: center {x,y,z}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("size"), TEXT("object"), TEXT("spawn_volume: {x,y,z} in cm")));
	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_PCG::Execute(const TSharedRef<FJsonObject>& Params)
{
	FString Operation;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("operation"), Operation, Error))
	{
		return Error.GetValue();
	}

	Operation = Operation.ToLower();
	if (Operation == TEXT("create_graph")) { return ExecuteCreateGraph(Params); }
	if (Operation == TEXT("get_graph")) { return ExecuteGetGraph(Params); }
	if (Operation == TEXT("list_node_types")) { return ExecuteListNodeTypes(Params); }
	if (Operation == TEXT("add_node")) { return ExecuteAddNode(Params); }
	if (Operation == TEXT("set_node")) { return ExecuteSetNode(Params); }
	if (Operation == TEXT("remove_node")) { return ExecuteRemoveNode(Params); }
	if (Operation == TEXT("connect")) { return ExecuteConnect(Params, true); }
	if (Operation == TEXT("disconnect")) { return ExecuteConnect(Params, false); }
	if (Operation == TEXT("spawn_volume")) { return ExecuteSpawnVolume(Params); }
	if (Operation == TEXT("generate")) { return ExecuteGenerate(Params, true); }
	if (Operation == TEXT("cleanup")) { return ExecuteGenerate(Params, false); }
	if (Operation == TEXT("get_status")) { return ExecuteGetStatus(Params); }

	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: %s"), *Operation, PCGTool::ValidOperations));
}

UPCGGraph* FMCPTool_PCG::LoadGraph(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const
{
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("graph_path"), Path, OutError))
	{
		return nullptr;
	}
	UPCGGraph* Graph = Path.Contains(TEXT("..")) ? nullptr : LoadObject<UPCGGraph>(nullptr, *Path);
	if (!Graph)
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("PCG Graph not found: %s"), *Path));
	}
	return Graph;
}

UPCGNode* FMCPTool_PCG::FindNode(UPCGGraph* Graph, const TSharedRef<FJsonObject>& Params, const FString& ParamName, TOptional<FMCPToolResult>& OutError) const
{
	FString Name;
	if (!ExtractRequiredString(Params, ParamName, Name, OutError))
	{
		return nullptr;
	}
	if (Name.Equals(TEXT("input"), ESearchCase::IgnoreCase))
	{
		return Graph->GetInputNode();
	}
	if (Name.Equals(TEXT("output"), ESearchCase::IgnoreCase))
	{
		return Graph->GetOutputNode();
	}
	TArray<UPCGNode*> ByTitle;
	for (UPCGNode* Node : Graph->GetNodes())
	{
		if (Node && Node->GetName().Equals(Name, ESearchCase::IgnoreCase))
		{
			return Node;
		}
		if (Node && Node->GetNodeTitle(EPCGNodeTitleType::ListView).ToString().Equals(Name, ESearchCase::IgnoreCase))
		{
			ByTitle.Add(Node);
		}
	}
	if (ByTitle.Num() == 1)
	{
		return ByTitle[0];
	}
	OutError = FMCPToolResult::Error(ByTitle.Num() > 1
		? FString::Printf(TEXT("More than one node is titled '%s'. Use the node name from get_graph."), *Name)
		: FString::Printf(TEXT("Node not found: %s. Use get_graph to list them."), *Name));
	return nullptr;
}

UPCGComponent* FMCPTool_PCG::FindComponent(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const
{
	FString Name;
	UWorld* World = nullptr;
	if (!ExtractRequiredString(Params, TEXT("actor_name"), Name, OutError))
	{
		return nullptr;
	}
	OutError = ValidateEditorContext(World);
	if (OutError.IsSet())
	{
		return nullptr;
	}
	const AActor* Actor = FindActorByNameOrLabel(World, Name);
	UPCGComponent* Component = Actor ? Actor->FindComponentByClass<UPCGComponent>() : nullptr;
	if (!Component || !Component->GetGraph())
	{
		OutError = FMCPToolResult::Error(!Actor ? FString::Printf(TEXT("Actor not found: %s"), *Name)
			: FString::Printf(TEXT("'%s' has no PCG component with a graph"), *Name));
		return nullptr;
	}
	return Component;
}

FMCPToolResult FMCPTool_PCG::ExecuteCreateGraph(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString AssetName, PackageName;
	if (!ValidateNewAsset(Params, TEXT("/Game/PCG"), AssetName, PackageName, Error))
	{
		return Error.GetValue();
	}
	UPackage* Package = CreatePackage(*PackageName);
	UPCGGraph* Graph = NewObject<UPCGGraph>(Package, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	FAssetRegistryModule::AssetCreated(Graph);
	Package->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("graph_path"), Graph->GetPathName());
	return FMCPToolResult::Success(FString::Printf(TEXT("Created PCG Graph %s"), *Graph->GetPathName()), Data);
}

FMCPToolResult FMCPTool_PCG::ExecuteGetGraph(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UPCGGraph* Graph = LoadGraph(Params, Error);
	if (!Graph)
	{
		return Error.GetValue();
	}
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("graph_path"), Graph->GetPathName());
	FString Text;

	if (Params->HasField(TEXT("node")))
	{
		const UPCGNode* Node = FindNode(Graph, Params, TEXT("node"), Error);
		if (!Node)
		{
			return Error.GetValue();
		}
		const UPCGSettings* Settings = Node->GetSettings();
		TSharedPtr<FJsonObject> Values = MakeShared<FJsonObject>();
		const auto List = [&Values, &Text](const UObject* Object, const FString& Prefix)
		{
			for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
			{
				if (PCGTool::IsEditable(*It))
				{
					FString Value;
					It->ExportText_InContainer(0, Value, Object, Object, const_cast<UObject*>(Object), PPF_None);
					if (Value.Len() > PCGTool::MaxValueLength)
					{
						Value = Value.Left(PCGTool::MaxValueLength) + TEXT("...");
					}
					Values->SetStringField(Prefix + It->GetName(), Value);
					Text += FString::Printf(TEXT("- %s%s (%s): %s\n"), *Prefix, *It->GetName(), *It->GetCPPType(), *Value);
				}
			}
		};
		if (Settings)
		{
			List(Settings, FString());
			for (TFieldIterator<FObjectProperty> It(Settings->GetClass()); It; ++It)
			{
				if (const UObject* Inner = PCGTool::GetInnerSettings(*It, Settings, Settings))
				{
					List(Inner, It->GetName() + TEXT("."));
				}
			}
		}
		Data->SetStringField(TEXT("node"), PCGTool::NodeId(Graph, Node));
		Data->SetObjectField(TEXT("settings"), Values);
		return FMCPToolResult::Success(FString::Printf(TEXT("Settings of %s:\n%s"), *PCGTool::NodeId(Graph, Node), *Text), Data);
	}

	TArray<const UPCGNode*> Nodes = { Graph->GetInputNode() };
	Nodes.Append(Graph->GetNodes());
	Nodes.Add(Graph->GetOutputNode());
	TArray<TSharedPtr<FJsonValue>> NodesJson, EdgesJson;
	FString EdgeText;
	for (const UPCGNode* Node : Nodes)
	{
		if (!Node)
		{
			continue;
		}
		const FString Id = PCGTool::NodeId(Graph, Node);
		const FString Title = Node->GetNodeTitle(EPCGNodeTitleType::ListView).ToString();
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("name"), Id);
		Json->SetStringField(TEXT("title"), Title);
		Json->SetStringField(TEXT("type"), Node->GetSettings() ? Node->GetSettings()->GetClass()->GetName() : FString());
		Json->SetStringField(TEXT("input_pins"), PCGTool::PinNames(Node->GetInputPins()));
		Json->SetStringField(TEXT("output_pins"), PCGTool::PinNames(Node->GetOutputPins()));
		NodesJson.Add(MakeShared<FJsonValueObject>(Json));
		Text += FString::Printf(TEXT("- %s \"%s\": in %s; out %s\n"), *Id, *Title, *PCGTool::PinNames(Node->GetInputPins()), *PCGTool::PinNames(Node->GetOutputPins()));

		for (const UPCGPin* Pin : Node->GetOutputPins())
		{
			for (const UPCGEdge* Edge : Pin->Edges)
			{
				// Edge->OutputPin is the input pin of the next node
				if (!Edge || !Edge->OutputPin || !Edge->OutputPin->Node)
				{
					continue;
				}
				TSharedPtr<FJsonObject> EdgeJson = MakeShared<FJsonObject>();
				EdgeJson->SetStringField(TEXT("from_node"), Id);
				EdgeJson->SetStringField(TEXT("from_pin"), Pin->Properties.Label.ToString());
				EdgeJson->SetStringField(TEXT("to_node"), PCGTool::NodeId(Graph, Edge->OutputPin->Node));
				EdgeJson->SetStringField(TEXT("to_pin"), Edge->OutputPin->Properties.Label.ToString());
				EdgesJson.Add(MakeShared<FJsonValueObject>(EdgeJson));
				EdgeText += FString::Printf(TEXT("- %s.%s -> %s.%s\n"), *Id, *Pin->Properties.Label.ToString(),
					*PCGTool::NodeId(Graph, Edge->OutputPin->Node), *Edge->OutputPin->Properties.Label.ToString());
			}
		}
	}
	Data->SetArrayField(TEXT("nodes"), NodesJson);
	Data->SetArrayField(TEXT("edges"), EdgesJson);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s\nNodes:\n%sEdges:\n%s"), *Graph->GetName(), *Text, EdgeText.IsEmpty() ? TEXT("(none)") : *EdgeText), Data);
}

FMCPToolResult FMCPTool_PCG::ExecuteListNodeTypes(const TSharedRef<FJsonObject>& Params)
{
	const FString Filter = PCGTool::Normalize(ExtractOptionalString(Params, TEXT("filter")));
	TArray<TSharedPtr<FJsonValue>> List;
	FString Text;
	for (const UClass* Class : PCGTool::GetNodeTypes())
	{
		const FString Title = PCGTool::TypeTitle(Class);
		if (Filter.IsEmpty() || PCGTool::Normalize(Class->GetName()).Contains(Filter) || PCGTool::Normalize(Title).Contains(Filter))
		{
			TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
			Json->SetStringField(TEXT("type"), Class->GetName());
			Json->SetStringField(TEXT("title"), Title);
			List.Add(MakeShared<FJsonValueObject>(Json));
			Text += FString::Printf(TEXT("- %s (%s)\n"), *Class->GetName(), *Title);
		}
	}
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetArrayField(TEXT("types"), List);
	return FMCPToolResult::Success(FString::Printf(TEXT("%d node type(s):\n%s"), List.Num(), *Text), Data);
}

FMCPToolResult FMCPTool_PCG::ExecuteAddNode(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UPCGGraph* Graph = LoadGraph(Params, Error);
	FString TypeName;
	if (!Graph || !ExtractRequiredString(Params, TEXT("node_type"), TypeName, Error))
	{
		return Error.GetValue();
	}
	UClass* Type = PCGTool::FindNodeType(TypeName);
	if (!Type)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Unknown node type: %s. Use list_node_types to find it."), *TypeName));
	}

	// Try the values on a throwaway object first, so a mistake doesn't leave a half configured node behind
	TArray<FString> Changed;
	FString Problem;
	if (!PCGTool::ApplyValues(NewObject<UPCGSettings>(GetTransientPackage(), Type), Params, Changed, Problem))
	{
		return FMCPToolResult::Error(Problem);
	}

	int32 X = 0, Y = 0;
	for (const UPCGNode* Other : Graph->GetNodes())
	{
		int32 OtherX = 0, OtherY = 0;
		Other->GetNodePosition(OtherX, OtherY);
		X = FMath::Max(X, OtherX + 300);
	}
	const TSharedPtr<FJsonObject>* Position = nullptr;
	if (Params->TryGetObjectField(TEXT("position"), Position))
	{
		(*Position)->TryGetNumberField(TEXT("x"), X);
		(*Position)->TryGetNumberField(TEXT("y"), Y);
	}

	Graph->Modify();
	UPCGSettings* Settings = nullptr;
	UPCGNode* Node = Graph->AddNodeOfType(Type, Settings);
	if (!Node || !Settings)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Could not add a %s node"), *Type->GetName()));
	}
	Node->SetNodePosition(X, Y);
	Changed.Reset();
	PCGTool::ApplyValues(Settings, Params, Changed, Problem);
	const FString Title = ExtractOptionalString(Params, TEXT("title"));
	if (!Title.IsEmpty())
	{
		Node->SetNodeTitle(FName(*Title));
	}
	PCGTool::Changed(Graph);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("node"), Node->GetName());
	return FMCPToolResult::Success(FString::Printf(TEXT("Added %s (in: %s; out: %s)"), *Node->GetName(),
		*PCGTool::PinNames(Node->GetInputPins()), *PCGTool::PinNames(Node->GetOutputPins())), Data);
}

FMCPToolResult FMCPTool_PCG::ExecuteSetNode(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UPCGGraph* Graph = LoadGraph(Params, Error);
	UPCGNode* Node = Graph ? FindNode(Graph, Params, TEXT("node"), Error) : nullptr;
	if (!Node)
	{
		return Error.GetValue();
	}
	const FString Title = ExtractOptionalString(Params, TEXT("title"));
	if (Title.IsEmpty() && !Params->HasTypedField<EJson::Object>(TEXT("values")))
	{
		return FMCPToolResult::Error(TEXT("Pass values ({Setting: value}) and/or title"));
	}
	if (!Node->GetSettings() || Node->IsInstance())
	{
		return FMCPToolResult::Error(TEXT("This node uses a shared settings asset; edit that asset instead"));
	}

	Graph->Modify();
	Node->Modify();
	TArray<FString> Changed;
	FString Problem;
	if (!PCGTool::ApplyValues(Node->GetSettings(), Params, Changed, Problem))
	{
		return FMCPToolResult::Error(Problem);
	}
	if (!Title.IsEmpty())
	{
		Node->SetNodeTitle(FName(*Title));
		Changed.Add(TEXT("title"));
	}
	PCGTool::Changed(Graph);
	return FMCPToolResult::Success(FString::Printf(TEXT("Changed %s: %s"), *Node->GetName(), *FString::Join(Changed, TEXT(", "))));
}

FMCPToolResult FMCPTool_PCG::ExecuteRemoveNode(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UPCGGraph* Graph = LoadGraph(Params, Error);
	UPCGNode* Node = Graph ? FindNode(Graph, Params, TEXT("node"), Error) : nullptr;
	if (!Node)
	{
		return Error.GetValue();
	}
	if (Node == Graph->GetInputNode() || Node == Graph->GetOutputNode())
	{
		return FMCPToolResult::Error(TEXT("The graph's input and output nodes can't be removed"));
	}
	const FString Name = Node->GetName();
	Graph->Modify();
	Node->Modify();
	Graph->RemoveNode(Node);
	PCGTool::Changed(Graph);
	return FMCPToolResult::Success(FString::Printf(TEXT("Removed %s and its connections"), *Name));
}

FMCPToolResult FMCPTool_PCG::ExecuteConnect(const TSharedRef<FJsonObject>& Params, bool bConnect)
{
	TOptional<FMCPToolResult> Error;
	UPCGGraph* Graph = LoadGraph(Params, Error);
	UPCGNode* From = Graph ? FindNode(Graph, Params, TEXT("from_node"), Error) : nullptr;
	UPCGNode* To = From ? FindNode(Graph, Params, TEXT("to_node"), Error) : nullptr;
	if (!To)
	{
		return Error.GetValue();
	}

	const auto FindPin = [this, &Params](const TArray<TObjectPtr<UPCGPin>>& Pins, const TCHAR* ParamName) -> UPCGPin*
	{
		const FString Label = ExtractOptionalString(Params, ParamName);
		for (UPCGPin* Pin : Pins)
		{
			if (Label.IsEmpty() || Pin->Properties.Label.ToString().Equals(Label, ESearchCase::IgnoreCase))
			{
				return Pin;
			}
		}
		return nullptr;
	};
	UPCGPin* FromPin = FindPin(From->GetOutputPins(), TEXT("from_pin"));
	UPCGPin* ToPin = FindPin(To->GetInputPins(), TEXT("to_pin"));
	if (!FromPin || !ToPin)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Pin not found. Output pins of %s: %s. Input pins of %s: %s."),
			*PCGTool::NodeId(Graph, From), *PCGTool::PinNames(From->GetOutputPins()), *PCGTool::NodeId(Graph, To), *PCGTool::PinNames(To->GetInputPins())));
	}
	const FString EdgeText = FString::Printf(TEXT("%s.%s -> %s.%s"), *PCGTool::NodeId(Graph, From), *FromPin->Properties.Label.ToString(),
		*PCGTool::NodeId(Graph, To), *ToPin->Properties.Label.ToString());
	const bool bConnected = FromPin->Edges.ContainsByPredicate([ToPin](const UPCGEdge* Edge) { return Edge && Edge->OutputPin == ToPin; });

	if (bConnected == bConnect)
	{
		return bConnect ? FMCPToolResult::Success(TEXT("Already connected: ") + EdgeText) : FMCPToolResult::Error(TEXT("Not connected: ") + EdgeText);
	}
	if (bConnect)
	{
		TSet<const UPCGNode*> Visited;
		if (PCGTool::Leads(To, From, Visited))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("%s would create a loop"), *EdgeText));
		}
		if (!FromPin->IsCompatible(ToPin))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("Incompatible pin types: %s"), *EdgeText));
		}
	}

	Graph->Modify();
	From->Modify();
	To->Modify();
	FromPin->Modify();
	ToPin->Modify();
	FString Note;
	if (bConnect)
	{
		if (!ToPin->AllowsMultipleConnections() && ToPin->EdgeCount() > 0)
		{
			// Same as dropping a wire on a taken single pin in the editor
			ToPin->BreakAllEdges();
			Note = TEXT(" (replaced the previous connection)");
		}
		Graph->AddEdge(From, FromPin->Properties.Label, To, ToPin->Properties.Label);
	}
	else
	{
		Graph->RemoveEdge(From, FromPin->Properties.Label, To, ToPin->Properties.Label);
	}
	PCGTool::Changed(Graph);
	return FMCPToolResult::Success((bConnect ? TEXT("Connected ") : TEXT("Disconnected ")) + EdgeText + Note);
}

FMCPToolResult FMCPTool_PCG::ExecuteSpawnVolume(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UPCGGraph* Graph = LoadGraph(Params, Error);
	if (!Graph)
	{
		return Error.GetValue();
	}
	UWorld* World = nullptr;
	if (TOptional<FMCPToolResult> ContextError = ValidateEditorContext(World))
	{
		return ContextError.GetValue();
	}
	const FVector Location = ExtractVectorParam(Params, TEXT("location"), FVector::ZeroVector);
	const FVector Size = ExtractVectorParam(Params, TEXT("size"), FVector(2000.0));
	if (Size.GetMin() <= 0.0)
	{
		return FMCPToolResult::Error(TEXT("size must be positive in x, y and z"));
	}

	APCGVolume* Volume = World->SpawnActor<APCGVolume>(APCGVolume::StaticClass(), FTransform(Location));
	if (!Volume || !Volume->PCGComponent)
	{
		return FMCPToolResult::Error(TEXT("Failed to spawn the PCG Volume"));
	}
	UCubeBuilder* Builder = NewObject<UCubeBuilder>();
	Builder->X = Size.X;
	Builder->Y = Size.Y;
	Builder->Z = Size.Z;
	UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
	Volume->PCGComponent->SetGraphLocal(Graph);
	const FString Label = ExtractOptionalString(Params, TEXT("actor_name"));
	Volume->SetActorLabel(Label.IsEmpty() ? Graph->GetName() + TEXT("_Volume") : Label);
	MarkWorldDirty(World);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("actor_name"), Volume->GetActorLabel());
	return FMCPToolResult::Success(FString::Printf(TEXT("Placed PCG Volume '%s' with %s. Use generate to run it."), *Volume->GetActorLabel(), *Graph->GetName()), Data);
}

FMCPToolResult FMCPTool_PCG::ExecuteGenerate(const TSharedRef<FJsonObject>& Params, bool bGenerate)
{
	TOptional<FMCPToolResult> Error;
	UPCGComponent* Component = FindComponent(Params, Error);
	if (!Component)
	{
		return Error.GetValue();
	}
	if (bGenerate)
	{
		Component->GenerateLocal(/*bForce=*/true);
		return FMCPToolResult::Success(FString::Printf(TEXT("Generating %s in the background. Use get_status to see the result."), *Component->GetGraph()->GetName()));
	}
	Component->CleanupLocal(/*bRemoveComponents=*/true);
	return FMCPToolResult::Success(TEXT("Removing the generated content"));
}

FMCPToolResult FMCPTool_PCG::ExecuteGetStatus(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	const UPCGComponent* Component = FindComponent(Params, Error);
	if (!Component)
	{
		return Error.GetValue();
	}
	const TCHAR* Status = Component->IsGenerating() ? TEXT("generating") : Component->bGenerated ? TEXT("generated") : TEXT("not generated");
	int32 Instances = 0;
	TArray<UInstancedStaticMeshComponent*> Meshes;
	Component->GetOwner()->GetComponents(Meshes);
	for (const UInstancedStaticMeshComponent* Mesh : Meshes)
	{
		Instances += Mesh->GetInstanceCount();
	}
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("status"), Status);
	Data->SetStringField(TEXT("graph_path"), Component->GetGraph()->GetPathName());
	Data->SetNumberField(TEXT("mesh_instances"), Instances);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s: %s, %d mesh instance(s) on the actor"), *Component->GetGraph()->GetName(), Status, Instances), Data);
}
