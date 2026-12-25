// Copyright Silvanei Martins. Todos os direitos reservados.

#include "OpenBlueprintContext.h"
#include "ClaudeLanguage.h"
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
		return FString::Join(Shown, TEXT(", ")) + TEXT(" ") + CLAUDE_TEXT("AndMore", "... e mais {0}", Items.Num() - Max);
	}

	void DescribeGraphs(const FString& Kind, const TArray<TObjectPtr<UEdGraph>>& Graphs, FString& Out)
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
			Out += CLAUDE_TEXT("BPGraph", "- {0} {1}: {2} nós", Kind, Graph->GetName(), Graph->Nodes.Num());
			if (Events.Num() > 0)
			{
				Out += CLAUDE_TEXT("BPEvents", "; eventos: ") + JoinLimited(Events, MaxEventsPerGraph);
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

	FString Out = CLAUDE_TEXT("BPHeader", "## Blueprint aberto no editor: {0}\n", Blueprint->GetName());
	Out += CLAUDE_TEXT("BPPath", "Caminho: {0} (use blueprint_query com este caminho para ver nós e pinos)\n", Blueprint->GetPathName());
	const FString ParentName = Blueprint->ParentClass ? Blueprint->ParentClass->GetName() : CLAUDE_TEXT("BPNoParent", "(nenhuma)");
	Out += CLAUDE_TEXT("BPType", "Tipo: {0} | Classe pai: {1}\n",
		FBlueprintUtils::GetBlueprintTypeString(Blueprint->BlueprintType), ParentName);
	if (Blueprint->Status == BS_Error)
	{
		Out += CLAUDE_TEXT("BPErrors", "Status: com erros de compilação\n");
	}
	else if (Blueprint->Status == BS_Dirty)
	{
		Out += CLAUDE_TEXT("BPDirty", "Status: alterado e ainda não compilado\n");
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
			Out += CLAUDE_TEXT("BPComponents", "Componentes: ") + JoinLimited(Components, MaxComponents) + TEXT("\n");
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
		Out += CLAUDE_TEXT("BPVariables", "Variáveis: ") + JoinLimited(Variables, MaxVariables) + TEXT("\n");
	}

	Out += CLAUDE_TEXT("BPGraphs", "Grafos:\n");
	DescribeGraphs(CLAUDE_TEXT("BPEventGraph", "Grafo de eventos"), Blueprint->UbergraphPages, Out);
	DescribeGraphs(CLAUDE_TEXT("BPFunction", "Função"), Blueprint->FunctionGraphs, Out);
	DescribeGraphs(TEXT("Macro"), Blueprint->MacroGraphs, Out);
	return Out;
}
