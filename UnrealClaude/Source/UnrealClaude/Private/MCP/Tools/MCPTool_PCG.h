// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"
#include "Dom/JsonObject.h"

class UPCGGraph;
class UPCGNode;
class UPCGComponent;

/**
 * MCP tool for PCG (Procedural Content Generation): read and edit graphs, and run them in the level.
 *
 * Operations:
 * - create_graph, get_graph (nodes, pins, edges; settings of one node with "node"), list_node_types
 * - add_node, set_node, remove_node, connect, disconnect
 * - spawn_volume: PCG Volume using the graph
 * - generate, cleanup, get_status: PCG component of a level actor
 */
class FMCPTool_PCG : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

private:
	FMCPToolResult ExecuteCreateGraph(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetGraph(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteListNodeTypes(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteAddNode(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSetNode(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteRemoveNode(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteConnect(const TSharedRef<FJsonObject>& Params, bool bConnect);
	FMCPToolResult ExecuteSpawnVolume(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGenerate(const TSharedRef<FJsonObject>& Params, bool bGenerate);
	FMCPToolResult ExecuteGetStatus(const TSharedRef<FJsonObject>& Params);

	/** Graph named by graph_path */
	UPCGGraph* LoadGraph(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const;

	/** Node named by a parameter: its name in get_graph, "input", "output" or a title used by one node only */
	UPCGNode* FindNode(UPCGGraph* Graph, const TSharedRef<FJsonObject>& Params, const FString& ParamName, TOptional<FMCPToolResult>& OutError) const;

	/** PCG component of the level actor in actor_name */
	UPCGComponent* FindComponent(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const;
};
