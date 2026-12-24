// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"
#include "Dom/JsonObject.h"

class UNiagaraSystem;
class UNiagaraComponent;

/**
 * MCP tool for Niagara: start systems from templates and tune their exposed (User.*) parameters.
 *
 * Operations:
 * - list_templates: Niagara System templates shipped with the engine (or systems under a folder)
 * - create_system: copy a template / existing system into the project
 * - get_parameters: User parameters of a system asset, or of the Niagara component of a level actor (with overrides)
 * - set_parameters: change User parameter defaults on the asset, or override them on a level actor
 * - spawn_system: place a Niagara actor with the system in the level
 *
 * Supported parameter types: float, int, bool, vector 2/3/4, position, linear color and asset references.
 */
class FMCPTool_Niagara : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

private:
	FMCPToolResult ExecuteListTemplates(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteCreateSystem(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetParameters(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSetParameters(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSpawnSystem(const TSharedRef<FJsonObject>& Params);

	UNiagaraSystem* LoadSystem(const FString& Path, TOptional<FMCPToolResult>& OutError) const;

	/** Target of get/set_parameters: system_path, or actor_name (its Niagara component and system) */
	bool ResolveTarget(const TSharedRef<FJsonObject>& Params, UNiagaraSystem*& OutSystem, UNiagaraComponent*& OutComponent,
		TOptional<FMCPToolResult>& OutError) const;
};
