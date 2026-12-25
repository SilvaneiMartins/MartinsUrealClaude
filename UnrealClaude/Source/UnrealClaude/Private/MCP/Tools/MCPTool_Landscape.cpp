// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_Landscape.h"
#include "MCP/MCPParamValidator.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeUtils.h"

#include "Landscape.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeUtils.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Dom/JsonValue.h"

namespace LandscapeTool
{
	const TCHAR* ValidOperations = TEXT("get_info, get_weights, paint_layer");
	using FWeightAccessor = TAlphamapAccessor</*bInUseInterp=*/false>;

	/** Paint layers: those set up on the landscape plus the ones its material asks for (null until they have a Layer Info) */
	TMap<FName, ULandscapeLayerInfoObject*> GetLayers(const ALandscape* Landscape)
	{
		TMap<FName, ULandscapeLayerInfoObject*> Result;
		for (const TPair<FName, FLandscapeTargetLayerSettings>& Pair : Landscape->GetTargetLayers())
		{
			if (!Pair.Value.LayerInfoObj || !UE::Landscape::IsVisibilityLayer(Pair.Value.LayerInfoObj))
			{
				Result.Add(Pair.Key, Pair.Value.LayerInfoObj);
			}
		}
		for (const FName& Name : Landscape->RetrieveTargetLayerNamesFromMaterials(/*bIncludeVisibilityLayer=*/false))
		{
			Result.FindOrAdd(Name, nullptr);
		}
		return Result;
	}

	FString LayerNames(const ALandscape* Landscape)
	{
		TArray<FString> Names;
		for (const TPair<FName, ULandscapeLayerInfoObject*>& Pair : GetLayers(Landscape))
		{
			Names.Add(Pair.Key.ToString());
		}
		return Names.Num() > 0 ? FString::Join(Names, TEXT(", ")) : FString(TEXT("(none: the landscape material has no layers)"));
	}

	TArray<ALandscape*> GetLandscapes(UWorld* World)
	{
		TArray<ALandscape*> Result;
		for (TActorIterator<ALandscape> It(World); It; ++It)
		{
			if (It->GetLandscapeInfo())
			{
				Result.Add(*It);
			}
		}
		return Result;
	}
}

FMCPToolInfo FMCPTool_Landscape::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("landscape");
	Info.Description = TEXT(
		"Read and paint the material layers of a Landscape (not its height).\n\n"
		"Operations:\n"
		"- 'get_info': landscapes in the level, their bounds, paint layers and edit layers\n"
		"- 'get_weights': location {x,y} in world cm; weight (0-1) of each layer there\n"
		"- 'paint_layer': layer, and either location + radius (cm) or fill=true for the whole landscape. "
		"Optional strength (0-1, default 1), falloff (0-1, soft part of the radius, default 0.5), erase, edit_layer (default: the first unlocked one)\n\n"
		"actor_name picks the landscape when there is more than one. Painting lowers the other weight-blended layers, like the editor brush. "
		"A layer needs a Layer Info asset before painting: pass create_layer_info=true to create it in layer_info_path (default /Game/Landscape/LayerInfos). "
		"With World Partition only the loaded area is painted. The level is not saved."
	);
	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"), FString(TEXT("One of: ")) + LandscapeTool::ValidOperations, true));
	Info.Parameters.Add(FMCPToolParameter(TEXT("actor_name"), TEXT("string"), TEXT("Landscape actor (optional with a single landscape)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("location"), TEXT("object"), TEXT("get_weights, paint_layer: world position {x,y}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("layer"), TEXT("string"), TEXT("paint_layer: layer name")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("radius"), TEXT("number"), TEXT("paint_layer: circle radius in cm")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("fill"), TEXT("boolean"), TEXT("paint_layer: paint the whole landscape")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("strength"), TEXT("number"), TEXT("paint_layer: 0 to 1 (default 1)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("falloff"), TEXT("number"), TEXT("paint_layer: 0 (hard edge) to 1 (default 0.5)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("erase"), TEXT("boolean"), TEXT("paint_layer: remove the layer instead of painting it")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("edit_layer"), TEXT("string"), TEXT("paint_layer: edit layer name")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("create_layer_info"), TEXT("boolean"), TEXT("paint_layer: create the missing Layer Info asset")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("layer_info_path"), TEXT("string"), TEXT("paint_layer: folder of the new Layer Info")));
	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_Landscape::Execute(const TSharedRef<FJsonObject>& Params)
{
	FString Operation;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("operation"), Operation, Error))
	{
		return Error.GetValue();
	}

	Operation = Operation.ToLower();
	if (Operation == TEXT("get_info")) { return ExecuteGetInfo(Params); }
	if (Operation == TEXT("get_weights")) { return ExecuteGetWeights(Params); }
	if (Operation == TEXT("paint_layer")) { return ExecutePaintLayer(Params); }

	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: %s"), *Operation, LandscapeTool::ValidOperations));
}

ALandscape* FMCPTool_Landscape::FindLandscape(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const
{
	UWorld* World = nullptr;
	OutError = ValidateEditorContext(World);
	if (OutError.IsSet())
	{
		return nullptr;
	}
	const TArray<ALandscape*> Landscapes = LandscapeTool::GetLandscapes(World);
	const FString Name = ExtractOptionalString(Params, TEXT("actor_name"));
	TArray<FString> Labels;
	for (ALandscape* Landscape : Landscapes)
	{
		if (Name.IsEmpty() ? Landscapes.Num() == 1 : (Landscape->GetActorLabel() == Name || Landscape->GetName() == Name))
		{
			return Landscape;
		}
		Labels.Add(Landscape->GetActorLabel());
	}
	OutError = FMCPToolResult::Error(Landscapes.Num() == 0 ? FString(TEXT("The level has no (loaded) Landscape"))
		: FString::Printf(TEXT("Choose the landscape with actor_name: %s"), *FString::Join(Labels, TEXT(", "))));
	return nullptr;
}

FMCPToolResult FMCPTool_Landscape::ExecuteGetInfo(const TSharedRef<FJsonObject>& Params)
{
	UWorld* World = nullptr;
	if (TOptional<FMCPToolResult> ContextError = ValidateEditorContext(World))
	{
		return ContextError.GetValue();
	}

	TArray<TSharedPtr<FJsonValue>> List;
	FString Text;
	for (const ALandscape* Landscape : LandscapeTool::GetLandscapes(World))
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("actor_name"), Landscape->GetActorLabel());
		Text += FString::Printf(TEXT("%s\n"), *Landscape->GetActorLabel());

		FIntRect Extent;
		if (Landscape->GetLandscapeInfo()->GetLandscapeExtent(Extent))
		{
			const FTransform ToWorld = Landscape->LandscapeActorToWorld();
			FBox Bounds(ForceInit);
			for (const FIntPoint& Corner : { Extent.Min, Extent.Max, FIntPoint(Extent.Min.X, Extent.Max.Y), FIntPoint(Extent.Max.X, Extent.Min.Y) })
			{
				Bounds += ToWorld.TransformPosition(FVector(Corner.X, Corner.Y, 0.0));
			}
			Json->SetObjectField(TEXT("bounds_min"), UnrealClaudeJsonUtils::VectorToJson(Bounds.Min));
			Json->SetObjectField(TEXT("bounds_max"), UnrealClaudeJsonUtils::VectorToJson(Bounds.Max));
			Json->SetNumberField(TEXT("vertex_spacing"), ToWorld.GetScale3D().X);
			Text += FString::Printf(TEXT("  X %.0f to %.0f, Y %.0f to %.0f (cm), vertex every %.0f cm\n"), Bounds.Min.X, Bounds.Max.X, Bounds.Min.Y, Bounds.Max.Y, ToWorld.GetScale3D().X);
		}

		TArray<TSharedPtr<FJsonValue>> Layers;
		for (const TPair<FName, ULandscapeLayerInfoObject*>& Pair : LandscapeTool::GetLayers(Landscape))
		{
			TSharedPtr<FJsonObject> LayerJson = MakeShared<FJsonObject>();
			LayerJson->SetStringField(TEXT("name"), Pair.Key.ToString());
			LayerJson->SetStringField(TEXT("layer_info"), Pair.Value ? Pair.Value->GetPathName() : FString());
			Layers.Add(MakeShared<FJsonValueObject>(LayerJson));
			Text += FString::Printf(TEXT("  - layer %s%s\n"), *Pair.Key.ToString(), Pair.Value ? TEXT("") : TEXT(" (no Layer Info yet)"));
		}
		Json->SetArrayField(TEXT("layers"), Layers);

		TArray<TSharedPtr<FJsonValue>> EditLayers;
		for (const ULandscapeEditLayerBase* Layer : Landscape->GetEditLayersConst())
		{
			TSharedPtr<FJsonObject> LayerJson = MakeShared<FJsonObject>();
			LayerJson->SetStringField(TEXT("name"), Layer->GetName().ToString());
			LayerJson->SetBoolField(TEXT("locked"), Layer->IsLocked());
			LayerJson->SetBoolField(TEXT("visible"), Layer->IsVisible());
			EditLayers.Add(MakeShared<FJsonValueObject>(LayerJson));
			Text += FString::Printf(TEXT("  - edit layer %s%s%s\n"), *Layer->GetName().ToString(), Layer->IsLocked() ? TEXT(" (locked)") : TEXT(""), Layer->IsVisible() ? TEXT("") : TEXT(" (hidden)"));
		}
		Json->SetArrayField(TEXT("edit_layers"), EditLayers);
		List.Add(MakeShared<FJsonValueObject>(Json));
	}
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetArrayField(TEXT("landscapes"), List);
	return FMCPToolResult::Success(List.Num() > 0 ? Text : FString(TEXT("The level has no (loaded) Landscape")), Data);
}

FMCPToolResult FMCPTool_Landscape::ExecuteGetWeights(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ALandscape* Landscape = FindLandscape(Params, Error);
	if (!Landscape)
	{
		return Error.GetValue();
	}
	if (!HasVectorParam(Params, TEXT("location")))
	{
		return FMCPToolResult::Error(TEXT("Pass location {x,y}"));
	}
	const FVector Local = Landscape->LandscapeActorToWorld().InverseTransformPosition(ExtractVectorParam(Params, TEXT("location"), Landscape->GetActorLocation()));
	const FIntPoint Vertex(FMath::RoundToInt32(Local.X), FMath::RoundToInt32(Local.Y));
	FIntRect Extent;
	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	if (!LandscapeInfo->GetLandscapeExtent(Extent) || Vertex.X < Extent.Min.X || Vertex.Y < Extent.Min.Y || Vertex.X > Extent.Max.X || Vertex.Y > Extent.Max.Y)
	{
		return FMCPToolResult::Error(TEXT("location is outside the landscape. See get_info for its bounds."));
	}

	// No edit layer: the final result, with all of them combined
	const FScopedSetLandscapeEditingLayer Scope(Landscape, FGuid());
	TSharedPtr<FJsonObject> Weights = MakeShared<FJsonObject>();
	FString Text;
	for (const TPair<FName, ULandscapeLayerInfoObject*>& Pair : LandscapeTool::GetLayers(Landscape))
	{
		if (Pair.Value)
		{
			uint8 Weight = 0;
			LandscapeTool::FWeightAccessor(LandscapeInfo, Pair.Value).GetDataFast(Vertex.X, Vertex.Y, Vertex.X, Vertex.Y, &Weight);
			Weights->SetNumberField(Pair.Key.ToString(), Weight / 255.0);
			Text += FString::Printf(TEXT("- %s: %.2f\n"), *Pair.Key.ToString(), Weight / 255.0);
		}
	}
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetObjectField(TEXT("weights"), Weights);
	return FMCPToolResult::Success(Text.IsEmpty() ? FString(TEXT("No layer of this landscape has been set up for painting")) : TEXT("Layer weights:\n") + Text, Data);
}

FMCPToolResult FMCPTool_Landscape::ExecutePaintLayer(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ALandscape* Landscape = FindLandscape(Params, Error);
	FString LayerText;
	if (!Landscape || !ExtractRequiredString(Params, TEXT("layer"), LayerText, Error))
	{
		return Error.GetValue();
	}
	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();

	const FName LayerName(*LayerText);
	const TMap<FName, ULandscapeLayerInfoObject*> Layers = LandscapeTool::GetLayers(Landscape);
	if (!Layers.Contains(LayerName))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("No layer '%s'. Layers: %s"), *LayerText, *LandscapeTool::LayerNames(Landscape)));
	}

	double Strength = 1.0, Falloff = 0.5, Radius = 0.0;
	Params->TryGetNumberField(TEXT("strength"), Strength);
	Params->TryGetNumberField(TEXT("falloff"), Falloff);
	Params->TryGetNumberField(TEXT("radius"), Radius);
	const bool bFill = ExtractOptionalBool(Params, TEXT("fill"), false);
	const bool bErase = ExtractOptionalBool(Params, TEXT("erase"), false);
	if (Strength <= 0.0 || Strength > 1.0 || Falloff < 0.0 || Falloff > 1.0)
	{
		return FMCPToolResult::Error(TEXT("strength goes from above 0 to 1, falloff from 0 to 1"));
	}
	if (!bFill && (Radius <= 0.0 || !HasVectorParam(Params, TEXT("location"))))
	{
		return FMCPToolResult::Error(TEXT("Pass location {x,y} and radius (cm), or fill=true for the whole landscape"));
	}

	// Edit layer to paint on
	const ULandscapeEditLayerBase* EditLayer = nullptr;
	const FString EditLayerName = ExtractOptionalString(Params, TEXT("edit_layer"));
	for (const ULandscapeEditLayerBase* Candidate : Landscape->GetEditLayersConst())
	{
		if (EditLayerName.IsEmpty() ? !Candidate->IsLocked() : Candidate->GetName() == FName(*EditLayerName))
		{
			EditLayer = Candidate;
			break;
		}
	}
	if (!EditLayer || EditLayer->IsLocked())
	{
		return FMCPToolResult::Error(EditLayerName.IsEmpty() ? FString(TEXT("Every edit layer of the landscape is locked"))
			: FString::Printf(TEXT("Edit layer '%s' not found or locked. See get_info."), *EditLayerName));
	}

	// Affected vertices
	const FTransform ToWorld = Landscape->LandscapeActorToWorld();
	const FVector Center = ToWorld.InverseTransformPosition(ExtractVectorParam(Params, TEXT("location"), Landscape->GetActorLocation()));
	const FVector Scale = ToWorld.GetScale3D().GetAbs();
	FIntRect Region;
	if (!LandscapeInfo->GetLandscapeExtent(Region))
	{
		return FMCPToolResult::Error(TEXT("The landscape has no loaded components"));
	}
	if (!bFill)
	{
		const double RadiusX = Radius / Scale.X, RadiusY = Radius / Scale.Y;
		Region.Min.X = FMath::Max<double>(Region.Min.X, FMath::CeilToDouble(Center.X - RadiusX));
		Region.Min.Y = FMath::Max<double>(Region.Min.Y, FMath::CeilToDouble(Center.Y - RadiusY));
		Region.Max.X = FMath::Min<double>(Region.Max.X, FMath::FloorToDouble(Center.X + RadiusX));
		Region.Max.Y = FMath::Min<double>(Region.Max.Y, FMath::FloorToDouble(Center.Y + RadiusY));
		if (Region.Min.X > Region.Max.X || Region.Min.Y > Region.Max.Y)
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("The circle covers no landscape vertex: it is outside the landscape or smaller than the vertex spacing (%.0f cm)"), Scale.X));
		}
	}

	// The layer needs a Layer Info asset, as in the editor
	ULandscapeLayerInfoObject* LayerInfo = Layers.FindRef(LayerName);
	FString Note;
	if (!LayerInfo)
	{
		if (bErase)
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("'%s' was never painted"), *LayerText));
		}
		if (!ExtractOptionalBool(Params, TEXT("create_layer_info"), false))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("'%s' has no Layer Info asset yet. Pass create_layer_info=true to create one, or assign it in Landscape mode."), *LayerText));
		}
		FString Folder = ExtractOptionalString(Params, TEXT("layer_info_path"), TEXT("/Game/Landscape/LayerInfos"));
		if (!ValidateBlueprintPathParam(Folder, Error))
		{
			return Error.GetValue();
		}
		Folder.RemoveFromEnd(TEXT("/"));
		LayerInfo = UE::Landscape::CreateTargetLayerInfo(LayerName, Folder);
		if (!LayerInfo)
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("Could not create the Layer Info in %s"), *Folder));
		}
		Landscape->Modify();
		if (!Landscape->UpdateTargetLayer(LayerName, FLandscapeTargetLayerSettings(LayerInfo)))
		{
			Landscape->AddTargetLayer(LayerName, FLandscapeTargetLayerSettings(LayerInfo));
		}
		LandscapeInfo->UpdateLayerInfoMap(Landscape);
		Note = FString::Printf(TEXT(". Created %s"), *LayerInfo->GetPathName());
	}

	// Painting a weight-blended layer lowers the others of its blend group (the editor's exclusive painting)
	TArray<ULandscapeLayerInfoObject*> Affected = { LayerInfo };
	if (!bErase)
	{
		if (const TOptional<FTargetLayerBlendGroup> Group = LandscapeInfo->GetBlendGroupForTargetLayer(LayerInfo))
		{
			for (const TObjectPtr<ULandscapeLayerInfoObject>& Other : Group->GetTargetLayers())
			{
				if (Other)
				{
					Affected.AddUnique(Other);
				}
			}
		}
	}

	const int32 Width = Region.Max.X - Region.Min.X + 1;
	const int32 Height = Region.Max.Y - Region.Min.Y + 1;
	TArray<float> Influence;
	Influence.SetNumUninitialized(Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			double Amount = 1.0;
			if (!bFill)
			{
				const double Distance = FVector2D((Region.Min.X + X - Center.X) * Scale.X, (Region.Min.Y + Y - Center.Y) * Scale.Y).Size() / Radius;
				Amount = Distance > 1.0 ? 0.0 : Falloff <= 0.0 ? 1.0 : FMath::SmoothStep(0.0, 1.0, FMath::Min(1.0, (1.0 - Distance) / Falloff));
			}
			Influence[Y * Width + X] = static_cast<float>(Amount * Strength);
		}
	}

	{
		const FScopedSetLandscapeEditingLayer Scope(Landscape, EditLayer->GetGuid(), [Landscape]()
		{
			Landscape->RequestLayersContentUpdate(ELandscapeLayerUpdateMode::Update_Weightmap_All);
		});
		for (ULandscapeLayerInfoObject* Layer : Affected)
		{
			LandscapeTool::FWeightAccessor Accessor(LandscapeInfo, Layer);
			TArray<uint8> Weights;
			Weights.SetNumZeroed(Width * Height);
			Accessor.GetDataFast(Region.Min.X, Region.Min.Y, Region.Max.X, Region.Max.Y, Weights.GetData());
			const float Target = Layer == LayerInfo && !bErase ? 255.0f : 0.0f;
			bool bChanged = false;
			for (int32 Index = 0; Index < Weights.Num(); ++Index)
			{
				const uint8 Weight = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(FMath::Lerp(static_cast<float>(Weights[Index]), Target, Influence[Index])), 0, 255));
				bChanged |= Weight != Weights[Index];
				Weights[Index] = Weight;
			}
			if (bChanged)
			{
				Accessor.SetData(Region.Min.X, Region.Min.Y, Region.Max.X, Region.Max.Y, Weights.GetData(), ELandscapeLayerPaintingRestriction::None);
				Accessor.Flush();
			}
		}
	}
	MarkActorDirty(Landscape);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("layer"), LayerName.ToString());
	Data->SetStringField(TEXT("edit_layer"), EditLayer->GetName().ToString());
	Data->SetNumberField(TEXT("vertices"), Width * Height);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s '%s' on %s (edit layer %s)%s"), bErase ? TEXT("Erased") : TEXT("Painted"), *LayerName.ToString(), *Landscape->GetActorLabel(),
		*EditLayer->GetName().ToString(), *Note), Data);
}
