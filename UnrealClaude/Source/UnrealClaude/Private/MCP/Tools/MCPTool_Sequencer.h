// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"
#include "Dom/JsonObject.h"

class ULevelSequence;
class AActor;

/**
 * MCP tool for Sequencer: Level Sequences with the basic tracks.
 *
 * Operations:
 * - create_sequence: new Level Sequence asset (duration, frame rate)
 * - get_sequence: range, bound actors, tracks with their key times, camera cuts
 * - set_range: change duration / display rate
 * - add_actor / remove_actor: bind a level actor to the sequence, or take it out with its tracks
 * - add_keyframes: transform, visibility and camera (fov / focal_length) keys; a key at the same time is replaced
 * - add_camera_cut: show a camera from a given time on
 * - place_in_level: Level Sequence Actor that plays the sequence in game
 */
class FMCPTool_Sequencer : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

private:
	FMCPToolResult ExecuteCreateSequence(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteGetSequence(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteSetRange(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteAddActor(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteRemoveActor(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteAddKeyframes(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecuteAddCameraCut(const TSharedRef<FJsonObject>& Params);
	FMCPToolResult ExecutePlaceInLevel(const TSharedRef<FJsonObject>& Params);

	/** Sequence named by sequence_path */
	ULevelSequence* LoadSequence(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const;

	/** Sequence and level actor (sequence_path + actor_name) */
	bool ResolveSequenceAndActor(const TSharedRef<FJsonObject>& Params, ULevelSequence*& OutSequence, AActor*& OutActor,
		TOptional<FMCPToolResult>& OutError) const;
};
