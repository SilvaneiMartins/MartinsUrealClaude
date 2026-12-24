// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"
#include "Dom/JsonObject.h"

class UWidget;
class UWidgetBlueprint;

/**
 * MCP tool for UMG Widget Blueprints: create them and build the designer hierarchy.
 *
 * Operations:
 * - create: new Widget Blueprint with a root panel (CanvasPanel by default)
 * - get_tree: hierarchy with types, slots (position/size/anchors or padding/alignment) and texts
 * - add_widget: add a widget (TextBlock, Button, Image, VerticalBox, ... or another Widget Blueprint) under a panel
 * - set_widget: change text, font size, colors, visibility, slot layout or any property by name
 * - remove_widget: remove a widget and its children
 *
 * Every change compiles the Widget Blueprint and can be undone with Ctrl+Z.
 */
class FMCPTool_Widget : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

private:
	FMCPToolResult ExecuteCreate(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetTree(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteAddWidget(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSetWidget(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteRemoveWidget(const TSharedRef<FJsonObject>& Params);

	/** Load the Widget Blueprint named by widget_path; fills OutError (as a tool result) on failure */
	UWidgetBlueprint* LoadWidgetBlueprint(const TSharedRef<FJsonObject>& Params, bool bForEdit, TOptional<FMCPToolResult>& OutError) const;

	/** Apply widget and slot settings from Params; returns the names of what was changed */
	bool ApplySettings(UWidgetBlueprint* WidgetBlueprint, UWidget* Widget, const TSharedRef<FJsonObject>& Params,
		TArray<FString>& OutChanged, FString& OutError) const;

	/** Compile, mark dirty and build the success result */
	FMCPToolResult Finish(UWidgetBlueprint* WidgetBlueprint, const FString& Message, TSharedPtr<FJsonObject> Data) const;
};
