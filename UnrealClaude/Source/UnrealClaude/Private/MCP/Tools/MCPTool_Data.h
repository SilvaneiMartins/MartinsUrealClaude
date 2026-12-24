// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"
#include "Dom/JsonObject.h"

class UDataTable;

/**
 * MCP tool for Data Tables and Data Assets with any row struct / asset class
 * (native or user-defined), as opposed to character_data, which only knows the character types.
 *
 * Operations:
 * - create_table: new Data Table for a row struct
 * - get_table: columns (name and type) and rows, values as text
 * - set_row: create a row or change some of its columns
 * - remove_row / rename_row
 * - create_data_asset: new Data Asset of a UDataAsset class, optionally with values
 * - get_data_asset / set_data_asset: read or change its editable properties
 *
 * Values are Unreal text (e.g. "12.5", "True", "(X=1,Y=2,Z=0)", "/Game/Meshes/SM_Box.SM_Box"); JSON
 * numbers, booleans, objects and arrays are converted. Changes can be undone with Ctrl+Z and are not saved.
 */
class FMCPTool_Data : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

private:
	FMCPToolResult ExecuteCreateTable(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetTable(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSetRow(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteRemoveRow(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteRenameRow(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteCreateDataAsset(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetDataAsset(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSetDataAsset(const TSharedRef<FJsonObject>& Params);

	/** Load the Data Table named by table_path */
	UDataTable* LoadTable(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const;

	/** Check asset_name + package_path for a new asset; fills OutPackageName */
	bool ValidateNewAsset(const TSharedRef<FJsonObject>& Params, const FString& DefaultFolder, FString& OutAssetName,
		FString& OutPackageName, TOptional<FMCPToolResult>& OutError) const;
};
