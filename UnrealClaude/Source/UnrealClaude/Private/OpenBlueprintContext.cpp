// Copyright Silvanei Martins. Todos os direitos reservados.

#include "OpenBlueprintContext.h"
#include "BlueprintUtils.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Engine/Blueprint.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "EdGraph/EdGraph.h"
#include "K2Node_Event.h"

namespace
{
	// Enough to orient Claude; it can ask blueprint_query for the rest
	constexpr int32 MaxComponents = 30;
	constexpr int32 MaxVariables = 40;
	constexpr int32 MaxEventsPerGraph = 20;

	/** "a, b, c ... e mais N" */
	FString JoinLimited(const TArray<FString>& Items, int32 Max)
	{
		if (Items.Num() <= Max)
		{
			return FString::Join(Items, TEXT(", "));
		}
		TArray<FString> Shown(Items.GetData(), Max);
		return FString::Join(Shown, TEXT(", ")) + FString::Printf(TEXT(" ... e mais %d"), Items.Num() - Max);
	}

	void DescribeGraphs(const TCHAR* Kind, const TArray<TObjectPtr<UEdGraph>>& Graphs, FString& Out)
	{
		for (const UEdGraph* Graph : Graphs)
		{
			if (!Graph)
			{
				continue;
			}
			TArray<FString> Events;
			for (const UEdGraphNode* Node : Graph->Nodes)
			{
				if (const UK2Node_Event* Event = Cast<UK2Node_Event>(Node))
				{
					Events.Add(Event->GetNodeTitle(ENodeTitleType::ListView).ToString());
				}
			}
			Out += FString::Printf(TEXT("- %s %s: %d nós"), Kind, *Graph->GetName(), Graph->Nodes.Num());
			if (Events.Num() > 0)
			{
				Out += TEXT("; eventos: ") + JoinLimited(Events, MaxEventsPerGraph);
			}
			Out += TEXT("\n");
		}
	}
}

UBlueprint* FOpenBlueprintContext::FindActiveBlueprint()
{
	UAssetEditorSubsystem* AssetEditors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!AssetEditors)
	{
		return nullptr;
	}

	UBlueprint* Best = nullptr;
	double BestTime = -1.0;
	for (UObject* Asset : AssetEditors->GetAllEditedAssets())
	{
		UBlueprint* Blueprint = Cast<UBlueprint>(Asset);
		if (!Blueprint)
		{
			continue;
		}
		IAssetEditorInstance* Editor = AssetEditors->FindEditorForAsset(Blueprint, false);
		const double ActivationTime = Editor ? Editor->GetLastActivationTime() : 0.0;
		if (ActivationTime > BestTime)
		{
			Best = Blueprint;
			BestTime = ActivationTime;
		}
	}
	return Best;
}

FString FOpenBlueprintContext::MakeContextKey(const UBlueprint* Blueprint)
{
	return TEXT("blueprint:") + (Blueprint ? Blueprint->GetPathName() : FString());
}

FString FOpenBlueprintContext::Describe(UBlueprint* Blueprint)
{
	if (!Blueprint)
	{
		return FString();
	}

	FString Out = FString::Printf(TEXT("## Blueprint aberto no editor: %s\n"), *Blueprint->GetName());
	Out += FString::Printf(TEXT("Caminho: %s (use blueprint_query com este caminho para ver nós e pinos)\n"), *Blueprint->GetPathName());
	Out += FString::Printf(TEXT("Tipo: %s | Classe pai: %s\n"),
		*FBlueprintUtils::GetBlueprintTypeString(Blueprint->BlueprintType),
		Blueprint->ParentClass ? *Blueprint->ParentClass->GetName() : TEXT("(nenhuma)"));
	if (Blueprint->Status == BS_Error)
	{
		Out += TEXT("Status: com erros de compilação\n");
	}
	else if (Blueprint->Status == BS_Dirty)
	{
		Out += TEXT("Status: alterado e ainda não compilado\n");
	}

	if (Blueprint->SimpleConstructionScript)
	{
		TArray<FString> Components;
		for (const USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
		{
			if (Node)
			{
				Components.Add(FString::Printf(TEXT("%s (%s)"), *Node->GetVariableName().ToString(),
					Node->ComponentClass ? *Node->ComponentClass->GetName() : TEXT("?")));
			}
		}
		if (Components.Num() > 0)
		{
			Out += TEXT("Componentes: ") + JoinLimited(Components, MaxComponents) + TEXT("\n");
		}
	}

	TArray<FString> Variables;
	for (const FBPVariableDescription& Variable : Blueprint->NewVariables)
	{
		FString Description = FString::Printf(TEXT("%s: %s"), *Variable.VarName.ToString(), *FBlueprintUtils::PinTypeToString(Variable.VarType));
		if (!Variable.DefaultValue.IsEmpty())
		{
			Description += TEXT(" = ") + Variable.DefaultValue;
		}
		Variables.Add(Description);
	}
	if (Variables.Num() > 0)
	{
		Out += TEXT("Variáveis: ") + JoinLimited(Variables, MaxVariables) + TEXT("\n");
	}

	Out += TEXT("Grafos:\n");
	DescribeGraphs(TEXT("Grafo de eventos"), Blueprint->UbergraphPages, Out);
	DescribeGraphs(TEXT("Função"), Blueprint->FunctionGraphs, Out);
	DescribeGraphs(TEXT("Macro"), Blueprint->MacroGraphs, Out);
	return Out;
}
