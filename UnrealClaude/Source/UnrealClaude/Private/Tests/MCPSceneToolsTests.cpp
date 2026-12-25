// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "sequencer", "pcg" and "landscape" MCP tools. Assets go to /Game/__UnrealClaudeTests and
 * are deleted at the end with the actors; nothing is saved.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "MCP/Tools/MCPTool_Landscape.h"
#include "MCP/Tools/MCPTool_PCG.h"
#include "MCP/Tools/MCPTool_Sequencer.h"
#include "Camera/CameraActor.h"
#include "Containers/Ticker.h"
#include "Channels/MovieSceneBoolChannel.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EditorAssetLibrary.h"
#include "Landscape.h"
#include "LandscapeEdit.h"
#include "LandscapeEditLayer.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "MovieScene.h"
#include "MovieSceneCommonHelpers.h"
#include "PCGComponent.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGVolume.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tracks/MovieScene3DTransformTrack.h"
#include "Tracks/MovieSceneFloatTrack.h"
#include "Tracks/MovieSceneVisibilityTrack.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SceneToolsTest
{
	const TCHAR* Folder = TEXT("/Game/__UnrealClaudeTests");

	/** Parameters from JSON written with single quotes */
	TSharedRef<FJsonObject> Json(const FString& Text)
	{
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text.Replace(TEXT("'"), TEXT("\""))), Object);
		return Object.IsValid() ? Object.ToSharedRef() : MakeShared<FJsonObject>();
	}

	FString UniqueName(const TCHAR* Prefix)
	{
		return Prefix + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8);
	}

	UWorld* GetWorld()
	{
		return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	}

	AActor* FindActor(const FString& Label)
	{
		for (AActor* Actor : GetWorld()->PersistentLevel->Actors)
		{
			if (Actor && Actor->GetActorLabel() == Label)
			{
				return Actor;
			}
		}
		return nullptr;
	}
}

BEGIN_DEFINE_SPEC(
	FMCPSceneToolsSpec,
	"UnrealClaude.MCP.Tools.Scene",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FMCPTool_Sequencer Sequencer;
	FMCPTool_PCG Pcg;
	FMCPTool_Landscape LandscapeTool;

	/** Run and expect success */
	FMCPToolResult Run(FMCPToolBase& Tool, const FString& Params)
	{
		const FMCPToolResult Result = Tool.Execute(SceneToolsTest::Json(Params));
		TestTrue(Params + TEXT(" => ") + Result.Message, Result.bSuccess);
		return Result;
	}

	/** Run and expect an error that mentions Text */
	void Refuse(FMCPToolBase& Tool, const FString& Params, const FString& Text)
	{
		const FMCPToolResult Result = Tool.Execute(SceneToolsTest::Json(Params));
		TestTrue(Params + TEXT(" refused => ") + Result.Message, !Result.bSuccess && Result.Message.Contains(Text));
	}
END_DEFINE_SPEC(FMCPSceneToolsSpec)

void FMCPSceneToolsSpec::Define()
{
	using namespace SceneToolsTest;

	It("sequencer: creates, keys an actor and a camera, cuts and removes", [this]()
	{
		UWorld* World = GetWorld();
		if (!TestNotNull(TEXT("world"), World))
		{
			return;
		}
		ACameraActor* Camera = World->SpawnActor<ACameraActor>();
		const FString Label = UniqueName(TEXT("ClaudeCam_"));
		Camera->SetActorLabel(Label);
		Camera->SetActorLocation(FVector(10, 20, 30));

		const FString Name = UniqueName(TEXT("LS_"));
		const FString Path = FString(Folder) / Name + TEXT(".") + Name;
		Run(Sequencer, FString::Printf(TEXT("{'operation':'create_sequence','asset_name':'%s','package_path':'%s','duration':4,'fps':24}"), *Name, Folder));
		ULevelSequence* Sequence = LoadObject<ULevelSequence>(nullptr, *Path);
		if (!TestNotNull(TEXT("sequence"), Sequence))
		{
			World->EditorDestroyActor(Camera, true);
			return;
		}
		const FString Target = FString::Printf(TEXT("'sequence_path':'%s','actor_name':'%s'"), *Path, *Label);
		UMovieScene* MovieScene = Sequence->GetMovieScene();

		// A bad key changes nothing
		Refuse(Sequencer, FString::Printf(TEXT("{'operation':'add_keyframes',%s,'keys':[{'time':0,'location':{'x':1}},{'time':1}]}"), *Target), TEXT("keys[1]"));
		Refuse(Sequencer, FString::Printf(TEXT("{'operation':'add_keyframes',%s,'keys':[{'time':0,'focal_length':35}]}"), *Target), TEXT("fov"));
		TestEqual(TEXT("nothing bound yet"), MovieScene->GetPossessableCount(), 0);

		Run(Sequencer, FString::Printf(TEXT("{'operation':'add_keyframes',%s,'interpolation':'linear','keys':[{'time':0,'location':{'x':0},'visible':false,'fov':90},{'time':2,'location':{'x':100},'visible':true,'fov':60}]}"), *Target));
		// Same time: replaced, not duplicated
		Run(Sequencer, FString::Printf(TEXT("{'operation':'add_keyframes',%s,'keys':[{'time':2,'location':{'x':200},'interpolation':'linear'}]}"), *Target));

		const FGuid Guid = Sequence->FindBindingFromObject(Camera, MovieSceneHelpers::CreateTransientSharedPlaybackState(World, Sequence));
		TestTrue(TEXT("bound"), Guid.IsValid());
		TestEqual(TEXT("camera and its component"), MovieScene->GetPossessableCount(), 2);
		const UMovieScene3DTransformTrack* Transform = MovieScene->FindTrack<UMovieScene3DTransformTrack>(Guid);
		if (TestNotNull(TEXT("transform track"), Transform))
		{
			TArrayView<FMovieSceneDoubleChannel*> Channels = Transform->GetAllSections()[0]->GetChannelProxy().GetChannels<FMovieSceneDoubleChannel>();
			TestEqual(TEXT("two X keys"), Channels[0]->GetNumKeys(), 2);
			TestEqual(TEXT("no Y keys"), Channels[1]->GetNumKeys(), 0);
			double X = 0.0, Y = 0.0;
			Channels[0]->Evaluate((1.0 * MovieScene->GetTickResolution()), X);
			Channels[1]->Evaluate((1.0 * MovieScene->GetTickResolution()), Y);
			TestEqual(TEXT("halfway"), X, 100.0, 0.01);
			TestEqual(TEXT("Y stays where the actor was"), Y, 20.0, 0.01);
		}
		const UMovieSceneVisibilityTrack* Visibility = MovieScene->FindTrack<UMovieSceneVisibilityTrack>(Guid, FName("bHidden"));
		if (TestNotNull(TEXT("visibility track"), Visibility))
		{
			bool bVisible = true;
			Visibility->GetAllSections()[0]->GetChannelProxy().GetChannel<FMovieSceneBoolChannel>(0)->Evaluate(FFrameTime(0), bVisible);
			TestFalse(TEXT("hidden at the start"), bVisible);
		}

		Run(Sequencer, FString::Printf(TEXT("{'operation':'add_camera_cut',%s,'time':1}"), *Target));
		Refuse(Sequencer, FString::Printf(TEXT("{'operation':'add_camera_cut',%s,'time':9}"), *Target), TEXT("inside the sequence"));
		const FMCPToolResult Info = Run(Sequencer, FString::Printf(TEXT("{'operation':'get_sequence','sequence_path':'%s'}"), *Path));
		TestTrue(TEXT("lists the cut"), Info.Message.Contains(TEXT("Camera cut: ") + Label + TEXT(" from 1.00 to 4.00")));
		TestTrue(TEXT("lists the keys"), Info.Message.Contains(TEXT("keys at 0.00, 2.00")));

		Run(Sequencer, FString::Printf(TEXT("{'operation':'set_range','sequence_path':'%s','duration':6}"), *Path));
		Run(Sequencer, FString::Printf(TEXT("{'operation':'remove_actor',%s}"), *Target));
		TestEqual(TEXT("bindings gone"), MovieScene->GetPossessableCount(), 0);
		TestEqual(TEXT("cut gone"), MovieScene->GetCameraCutTrack()->GetAllSections().Num(), 0);

		Run(Sequencer, FString::Printf(TEXT("{'operation':'place_in_level','sequence_path':'%s'}"), *Path));
		ALevelSequenceActor* Player = Cast<ALevelSequenceActor>(FindActor(Name));
		if (TestNotNull(TEXT("sequence actor"), Player))
		{
			TestTrue(TEXT("plays this sequence by itself"), Player->GetSequence() == Sequence && Player->PlaybackSettings.bAutoPlay);
			World->EditorDestroyActor(Player, true);
		}

		World->EditorDestroyActor(Camera, true);
		UEditorAssetLibrary::DeleteLoadedAsset(Sequence);
	});

	It("pcg: creates a graph, adds, configures and connects nodes, and places a volume", [this]()
	{
		UWorld* World = GetWorld();
		const FString Name = UniqueName(TEXT("PCG_"));
		const FString Path = FString(Folder) / Name + TEXT(".") + Name;
		Run(Pcg, FString::Printf(TEXT("{'operation':'create_graph','asset_name':'%s','package_path':'%s'}"), *Name, Folder));
		UPCGGraph* Graph = LoadObject<UPCGGraph>(nullptr, *Path);
		if (!TestNotNull(TEXT("graph"), Graph) || !TestNotNull(TEXT("world"), World))
		{
			return;
		}
		const FString G = FString::Printf(TEXT("'graph_path':'%s'"), *Path);

		TestTrue(TEXT("lists the sampler"), Run(Pcg, TEXT("{'operation':'list_node_types','filter':'surface sampler'}")).Message.Contains(TEXT("PCGSurfaceSamplerSettings")));
		Refuse(Pcg, FString::Printf(TEXT("{'operation':'add_node',%s,'node_type':'NaoExiste'}"), *G), TEXT("list_node_types"));
		Refuse(Pcg, FString::Printf(TEXT("{'operation':'add_node',%s,'node_type':'SurfaceSampler','values':{'NaoExiste':1}}"), *G), TEXT("PointsPerSquaredMeter"));
		TestEqual(TEXT("no half made node"), Graph->GetNodes().Num(), 0);

		const FMCPToolResult Sampler = Run(Pcg, FString::Printf(TEXT("{'operation':'add_node',%s,'node_type':'Surface Sampler','values':{'PointsPerSquaredMeter':0.5}}"), *G));
		const FMCPToolResult Spawner = Run(Pcg, FString::Printf(TEXT("{'operation':'add_node',%s,'node_type':'StaticMeshSpawner','title':'Arvores'}"), *G));
		if (!Sampler.bSuccess || !Spawner.bSuccess)
		{
			return;
		}
		const FString SamplerNode = Sampler.Data->GetStringField(TEXT("node"));
		const FString Nodes = FString::Printf(TEXT("%s,'from_node':'%s','to_node':'Arvores'"), *G, *SamplerNode);
		Run(Pcg, FString::Printf(TEXT("{'operation':'connect',%s}"), *Nodes));
		Refuse(Pcg, FString::Printf(TEXT("{'operation':'connect',%s,'from_node':'Arvores','to_node':'%s'}"), *G, *SamplerNode), TEXT("loop"));
		Refuse(Pcg, FString::Printf(TEXT("{'operation':'connect',%s,'from_pin':'NaoExiste'}"), *Nodes), TEXT("Pin not found"));

		// Inner object of the spawner, with a struct list
		Run(Pcg, FString::Printf(TEXT("{'operation':'set_node',%s,'node':'Arvores','values':{'MeshSelectorParameters.MeshEntries':'((Descriptor=(StaticMesh=\\'/Engine/BasicShapes/Cube.Cube\\'),Weight=3))'}}"), *G)
			.Replace(TEXT("\\'"), TEXT("")));
		const FMCPToolResult Settings = Run(Pcg, FString::Printf(TEXT("{'operation':'get_graph',%s,'node':'Arvores'}"), *G));
		TestTrue(TEXT("mesh set: ") + Settings.Message, Settings.Message.Contains(TEXT("BasicShapes/Cube")) && Settings.Message.Contains(TEXT("Weight=3")));
		TestTrue(TEXT("density set"), Run(Pcg, FString::Printf(TEXT("{'operation':'get_graph',%s,'node':'%s'}"), *G, *SamplerNode)).Message.Contains(TEXT("PointsPerSquaredMeter (float): 0.5")));
		TestTrue(TEXT("edge listed"), Run(Pcg, FString::Printf(TEXT("{'operation':'get_graph',%s}"), *G)).Message.Contains(SamplerNode + TEXT(".Out -> ")));

		const FString Label = UniqueName(TEXT("PCGVol_"));
		Run(Pcg, FString::Printf(TEXT("{'operation':'spawn_volume',%s,'actor_name':'%s','size':{'x':1000,'y':600,'z':400}}"), *G, *Label));
		APCGVolume* Volume = Cast<APCGVolume>(FindActor(Label));
		if (TestNotNull(TEXT("volume"), Volume))
		{
			TestTrue(TEXT("graph on the volume"), Volume->PCGComponent->GetGraph() == Graph);
			TestTrue(TEXT("size"), Volume->GetComponentsBoundingBox(true).GetSize().Equals(FVector(1000, 600, 400), 1.0));
			TestTrue(TEXT("status"), Run(Pcg, FString::Printf(TEXT("{'operation':'get_status','actor_name':'%s'}"), *Label)).Message.Contains(TEXT("not generated")));
			World->EditorDestroyActor(Volume, true);
		}

		Run(Pcg, FString::Printf(TEXT("{'operation':'disconnect',%s}"), *Nodes));
		Refuse(Pcg, FString::Printf(TEXT("{'operation':'disconnect',%s}"), *Nodes), TEXT("Not connected"));
		Run(Pcg, FString::Printf(TEXT("{'operation':'remove_node',%s,'node':'Arvores'}"), *G));
		Refuse(Pcg, FString::Printf(TEXT("{'operation':'remove_node',%s,'node':'input'}"), *G), TEXT("can't be removed"));
		TestEqual(TEXT("one node left"), Graph->GetNodes().Num(), 1);
		UEditorAssetLibrary::DeleteLoadedAsset(Graph);
	});

	LatentIt("pcg: generates meshes in the level", FTimespan::FromSeconds(30), [this](const FDoneDelegate& Done)
	{
		const FString Name = UniqueName(TEXT("PCG_"));
		const FString Path = FString(Folder) / Name + TEXT(".") + Name;
		const FString G = FString::Printf(TEXT("'graph_path':'%s'"), *Path);
		Run(Pcg, FString::Printf(TEXT("{'operation':'create_graph','asset_name':'%s','package_path':'%s'}"), *Name, Folder));
		Run(Pcg, FString::Printf(TEXT("{'operation':'add_node',%s,'node_type':'CreatePointsGrid','title':'Grade'}"), *G));
		Run(Pcg, FString::Printf(TEXT("{'operation':'add_node',%s,'node_type':'StaticMeshSpawner','title':'Cubos','values':{'MeshSelectorParameters.MeshEntries':'((Descriptor=(StaticMesh=/Engine/BasicShapes/Cube.Cube),Weight=1))'}}"), *G));
		Run(Pcg, FString::Printf(TEXT("{'operation':'connect',%s,'from_node':'Grade','to_node':'Cubos'}"), *G));
		Run(Pcg, FString::Printf(TEXT("{'operation':'spawn_volume',%s,'actor_name':'%s'}"), *G, *Name));
		Run(Pcg, FString::Printf(TEXT("{'operation':'generate','actor_name':'%s'}"), *Name));

		const double Start = FPlatformTime::Seconds();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done, Name, Path, Start](float)
		{
			const FMCPToolResult Status = Pcg.Execute(Json(FString::Printf(TEXT("{'operation':'get_status','actor_name':'%s'}"), *Name)));
			const bool bGenerated = Status.bSuccess && Status.Data->GetStringField(TEXT("status")) == TEXT("generated");
			if (!bGenerated && FPlatformTime::Seconds() - Start < 25.0)
			{
				return true;
			}
			TestTrue(TEXT("generated: ") + Status.Message, bGenerated && Status.Data->GetNumberField(TEXT("mesh_instances")) > 0);
			if (APCGVolume* Volume = Cast<APCGVolume>(FindActor(Name)))
			{
				Volume->PCGComponent->CleanupLocalImmediate(true);
				GetWorld()->EditorDestroyActor(Volume, true);
			}
			UEditorAssetLibrary::DeleteLoadedAsset(LoadObject<UPCGGraph>(nullptr, *Path));
			Done.Execute();
			return false;
		}), 0.1f);
	});

	It("landscape: paints a circle and lowers the other blended layers", [this]()
	{
		UWorld* World = GetWorld();
		if (!TestNotNull(TEXT("world"), World))
		{
			return;
		}
		// 63 x 63 quads of 1 m, at a corner far from anything in the level
		constexpr int32 Size = 64;
		ALandscape* Landscape = World->SpawnActor<ALandscape>(FVector(500000, 500000, 0), FRotator::ZeroRotator);
		Landscape->SetActorRelativeScale3D(FVector(100));
		const FString Label = UniqueName(TEXT("ClaudeLand_"));
		TMap<FGuid, TArray<uint16>> Heights;
		Heights.Add(FGuid()).Init(32768, Size * Size);
		TMap<FGuid, TArray<FLandscapeImportLayerInfo>> Weights;
		Weights.Add(FGuid());
		Landscape->Import(FGuid::NewGuid(), 0, 0, Size - 1, Size - 1, 1, 63, Heights, TEXT(""), Weights, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
		Landscape->SetActorLabel(Label);

		TArray<ULandscapeLayerInfoObject*> Infos;
		for (const TCHAR* Name : { TEXT("Grama"), TEXT("Terra") })
		{
			ULandscapeLayerInfoObject* Info = NewObject<ULandscapeLayerInfoObject>(GetTransientPackage());
			Info->SetLayerName(Name, false);
			Info->SetBlendMethod(ELandscapeTargetLayerBlendMethod::FinalWeightBlending, false);
			Landscape->AddTargetLayer(Name, FLandscapeTargetLayerSettings(Info));
			Infos.Add(Info);
		}
		Landscape->AddTargetLayer(TEXT("SemInfo"), FLandscapeTargetLayerSettings());
		Landscape->GetLandscapeInfo()->UpdateLayerInfoMap(Landscape);

		const FString L = FString::Printf(TEXT("'actor_name':'%s'"), *Label);
		const FMCPToolResult Info = Run(LandscapeTool, TEXT("{'operation':'get_info'}"));
		TestTrue(TEXT("info: ") + Info.Message, Info.Message.Contains(Label) && Info.Message.Contains(TEXT("layer Grama")) && Info.Message.Contains(TEXT("SemInfo (no Layer Info yet)")));

		Refuse(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'Neve','fill':true}"), *L), TEXT("Grama"));
		Refuse(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'SemInfo','fill':true}"), *L), TEXT("create_layer_info"));
		Refuse(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'Grama','location':{'x':0,'y':0},'radius':500}"), *L), TEXT("outside"));

		Run(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'Grama','fill':true}"), *L));
		Run(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'Terra','location':{'x':503000,'y':503000},'radius':1000,'falloff':0}"), *L));

		// Read the painted edit layer: the merged result is only computed by the GPU, absent in tests
		const TArray<const ULandscapeEditLayerBase*> EditLayers = Landscape->GetEditLayersConst();
		const FGuid EditLayer = EditLayers.Num() > 0 ? EditLayers[0]->GetGuid() : FGuid();
		const auto WeightAt = [Landscape, &EditLayer](ULandscapeLayerInfoObject* Layer, int32 X, int32 Y)
		{
			const FScopedSetLandscapeEditingLayer Scope(Landscape, EditLayer);
			uint8 Weight = 0;
			TAlphamapAccessor<false>(Landscape->GetLandscapeInfo(), Layer).GetDataFast(X, Y, X, Y, &Weight);
			return static_cast<int32>(Weight);
		};
		TestEqual(TEXT("center is dirt"), WeightAt(Infos[1], 30, 30), 255);
		TestEqual(TEXT("no grass left at the center"), WeightAt(Infos[0], 30, 30), 0);
		TestEqual(TEXT("grass outside the circle"), WeightAt(Infos[0], 5, 5), 255);
		TestEqual(TEXT("no dirt outside the circle"), WeightAt(Infos[1], 5, 5), 0);

		Run(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'Terra','fill':true,'erase':true}"), *L));
		TestEqual(TEXT("erased"), WeightAt(Infos[1], 30, 30), 0);
		Run(LandscapeTool, FString::Printf(TEXT("{'operation':'get_weights',%s,'location':{'x':503000,'y':503000}}"), *L));

		const FString LayerFolder = FString(Folder) / Label;
		Run(LandscapeTool, FString::Printf(TEXT("{'operation':'paint_layer',%s,'layer':'SemInfo','fill':true,'create_layer_info':true,'layer_info_path':'%s'}"), *L, *LayerFolder));
		ULandscapeLayerInfoObject* Created = Landscape->GetTargetLayers().FindRef(TEXT("SemInfo")).LayerInfoObj;
		if (TestNotNull(TEXT("Layer Info created"), Created))
		{
			TestTrue(TEXT("in the given folder"), Created->GetPathName().StartsWith(LayerFolder));
			TestEqual(TEXT("painted"), WeightAt(Created, 30, 30), 255);
		}

		World->EditorDestroyActor(Landscape, true);
		if (Created)
		{
			UEditorAssetLibrary::DeleteLoadedAsset(Created);
		}
	});
}

#endif
