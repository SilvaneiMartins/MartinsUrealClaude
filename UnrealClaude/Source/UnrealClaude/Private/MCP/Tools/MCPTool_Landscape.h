// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"
#include "Dom/JsonObject.h"

class ALandscape;

/**
 * MCP tool for the layers (material weights) of a Landscape. It doesn't sculpt heights.
 *
 * Operations:
 * - get_info: landscapes of the level with size, paint layers and edit layers
 * - get_weights: weight of each layer at a world position
 * - paint_layer: paint or erase a layer in a circle, or over the whole landscape
 */
class FMCPTool_Landscape : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

private:
	FMCPToolResult ExecuteGetInfo(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetWeights(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecutePaintLayer(const TSharedRef<FJsonObject>& Params);

	/** Landscape in actor_name, or the only one in the level */
	ALandscape* FindLandscape(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const;
};
