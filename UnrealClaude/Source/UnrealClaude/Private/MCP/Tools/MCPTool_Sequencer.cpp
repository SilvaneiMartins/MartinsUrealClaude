// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_Sequencer.h"
#include "MCP/MCPParamValidator.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeUtils.h"

#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "MovieScene.h"
#include "MovieSceneCommonHelpers.h"
#include "MovieSceneObjectBindingID.h"
#include "Channels/MovieSceneBoolChannel.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneDoubleChannel.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Sections/MovieSceneCameraCutSection.h"
#include "Tracks/MovieScene3DTransformTrack.h"
#include "Tracks/MovieSceneCameraCutTrack.h"
#include "Tracks/MovieSceneFloatTrack.h"
#include "Tracks/MovieSceneVisibilityTrack.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Dom/JsonValue.h"

namespace SequencerTool
{
	const TCHAR* ValidOperations = TEXT("create_sequence, get_sequence, set_range, add_actor, remove_actor, add_keyframes, add_camera_cut, place_in_level");
	constexpr double MaxDuration = 24.0 * 3600.0;
	const FName FocalLengthProperty("CurrentFocalLength");

	/** Seconds to ticks, on a whole display frame */
	FFrameNumber ToFrame(const UMovieScene* MovieScene, double Seconds)
	{
		const FFrameRate Ticks = MovieScene->GetTickResolution();
		return FFrameRate::Snap(Seconds * Ticks, Ticks, MovieScene->GetDisplayRate()).RoundToFrame();
	}

	double ToSeconds(const UMovieScene* MovieScene, FFrameNumber Frame)
	{
		return MovieScene->GetTickResolution().AsSeconds(Frame);
	}

	void SetRange(UMovieScene* MovieScene, double Duration)
	{
		const FFrameNumber End = ToFrame(MovieScene, Duration);
		MovieScene->SetPlaybackRange(FFrameNumber(0), FMath::Max(End.Value, 1));
		// What the timeline shows, with a little room on both sides
		MovieScene->SetWorkingRange(-0.1 * Duration, 1.1 * Duration);
		MovieScene->SetViewRange(-0.1 * Duration, 1.1 * Duration);
	}

	double GetDuration(const UMovieScene* MovieScene)
	{
		const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
		return ToSeconds(MovieScene, Range.GetUpperBoundValue() - Range.GetLowerBoundValue());
	}

	/** Duration / fps parameters; false with a message when out of range */
	bool ReadDuration(const TSharedRef<FJsonObject>& Params, TOptional<double>& OutDuration, TOptional<int32>& OutFps, FString& OutError)
	{
		double Value = 0.0;
		if (Params->TryGetNumberField(TEXT("duration"), Value))
		{
			if (!(Value > 0.0 && Value <= MaxDuration))
			{
				OutError = TEXT("duration is in seconds, above 0 and up to 86400");
				return false;
			}
			OutDuration = Value;
		}
		if (Params->TryGetNumberField(TEXT("fps"), Value))
		{
			if (Value < 1.0 || Value > 240.0 || Value != FMath::RoundToDouble(Value))
			{
				OutError = TEXT("fps must be a whole number from 1 to 240");
				return false;
			}
			OutFps = static_cast<int32>(Value);
		}
		return true;
	}

	FGuid FindActorBinding(ULevelSequence* Sequence, AActor* Actor)
	{
		return Sequence->FindBindingFromObject(Actor, MovieSceneHelpers::CreateTransientSharedPlaybackState(Actor->GetWorld(), Sequence));
	}

	/** Binding of an actor in the sequence, added when missing */
	FGuid FindOrAddActor(ULevelSequence* Sequence, AActor* Actor, bool& bOutAdded)
	{
		UWorld* World = Actor->GetWorld();
		FGuid Guid = FindActorBinding(Sequence, Actor);
		bOutAdded = !Guid.IsValid();
		if (bOutAdded)
		{
			Guid = Sequence->GetMovieScene()->AddPossessable(Actor->GetActorLabel(), Actor->GetClass());
			Sequence->BindPossessableObject(Guid, *Actor, World);
		}
		return Guid;
	}

	/** Binding of an actor's component, under the actor's binding */
	FGuid FindOrAddComponent(ULevelSequence* Sequence, const FGuid& ActorGuid, UActorComponent* Component)
	{
		UMovieScene* MovieScene = Sequence->GetMovieScene();
		for (int32 Index = 0; Index < MovieScene->GetPossessableCount(); ++Index)
		{
			const FMovieScenePossessable& Possessable = MovieScene->GetPossessable(Index);
			if (Possessable.GetParent() == ActorGuid && Possessable.GetName() == Component->GetName())
			{
				return Possessable.GetGuid();
			}
		}
		const FGuid Guid = MovieScene->AddPossessable(Component->GetName(), Component->GetClass());
		MovieScene->FindPossessable(Guid)->SetParent(ActorGuid, MovieScene);
		Sequence->BindPossessableObject(Guid, *Component, Component->GetOwner());
		return Guid;
	}

	/** First section of a binding's track; the track and an endless section are created when missing */
	template<typename TrackType>
	UMovieSceneSection* FindOrAddSection(UMovieScene* MovieScene, const FGuid& Guid, FName Property, bool& bOutNew)
	{
		TrackType* Track = MovieScene->FindTrack<TrackType>(Guid, Property);
		if (!Track)
		{
			Track = MovieScene->AddTrack<TrackType>(Guid);
			if (!Property.IsNone())
			{
				Track->SetPropertyNameAndPath(Property, Property.ToString());
			}
		}
		Track->Modify();
		bOutNew = Track->GetAllSections().Num() == 0;
		if (bOutNew)
		{
			UMovieSceneSection* Section = Track->CreateNewSection();
			Section->SetRange(TRange<FFrameNumber>::All());
			Track->AddSection(*Section);
			return Section;
		}
		UMovieSceneSection* Section = Track->GetAllSections()[0];
		Section->Modify();
		return Section;
	}

	template<typename ChannelType, typename ValueType>
	void SetKey(ChannelType* Channel, FFrameNumber Frame, double Value, ERichCurveInterpMode Interp)
	{
		ValueType Key(Value);
		Key.InterpMode = Interp;
		Key.TangentMode = RCTM_Auto;
		Channel->GetData().UpdateOrAddKey(Frame, Key);
	}

	/** One entry of "keys", checked before anything changes */
	struct FSequenceKey
	{
		FFrameNumber Frame;
		/** Location xyz, rotation roll/pitch/yaw, scale xyz: the order of the transform channels */
		TOptional<double> Transform[9];
		TOptional<bool> Visible;
		TOptional<double> Lens;
		ERichCurveInterpMode Interp = RCIM_Cubic;
	};

	bool ReadInterp(const FJsonObject& Json, ERichCurveInterpMode& InOutInterp, FString& OutError)
	{
		FString Text;
		if (!Json.TryGetStringField(TEXT("interpolation"), Text))
		{
			return true;
		}
		if (Text.Equals(TEXT("cubic"), ESearchCase::IgnoreCase)) { InOutInterp = RCIM_Cubic; }
		else if (Text.Equals(TEXT("linear"), ESearchCase::IgnoreCase)) { InOutInterp = RCIM_Linear; }
		else if (Text.Equals(TEXT("constant"), ESearchCase::IgnoreCase)) { InOutInterp = RCIM_Constant; }
		else
		{
			OutError = FString::Printf(TEXT("Unknown interpolation '%s'. Use cubic, linear or constant."), *Text);
			return false;
		}
		return true;
	}

	bool ReadComponents(const FJsonObject& Json, const TCHAR* Field, const TCHAR* const (&Names)[3], TOptional<double>* Out, FString& OutError)
	{
		if (!Json.HasField(Field))
		{
			return true;
		}
		const TSharedPtr<FJsonObject>* Object = nullptr;
		bool bAny = false;
		if (Json.TryGetObjectField(Field, Object))
		{
			for (int32 Index = 0; Index < 3; ++Index)
			{
				double Value = 0.0;
				if ((*Object)->TryGetNumberField(Names[Index], Value))
				{
					Out[Index] = Value;
					bAny = true;
				}
			}
		}
		if (!bAny)
		{
			OutError = FString::Printf(TEXT("%s must be an object with %s, %s and/or %s"), Field, Names[0], Names[1], Names[2]);
		}
		return bAny;
	}

	/** A Sequencer window showing the sequence doesn't notice new tracks by itself */
	void Refresh(ULevelSequence* Sequence)
	{
		Sequence->GetMovieScene()->MarkAsChanged();
		Sequence->MarkPackageDirty();
		if (UClass* Library = FindObject<UClass>(nullptr, TEXT("/Script/LevelSequenceEditor.LevelSequenceEditorBlueprintLibrary")))
		{
			if (UFunction* Function = Library->FindFunctionByName(TEXT("RefreshCurrentLevelSequence")))
			{
				Library->GetDefaultObject()->ProcessEvent(Function, nullptr);
			}
		}
	}
}

FMCPToolInfo FMCPTool_Sequencer::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("sequencer");
	Info.Description = TEXT(
		"Create and edit Level Sequences (Sequencer). Times are in seconds.\n\n"
		"Operations:\n"
		"- 'create_sequence': asset_name, package_path (default /Game/Cinematics), duration (default 5), fps (default 30)\n"
		"- 'get_sequence': sequence_path; range, actors, tracks with key times, camera cuts\n"
		"- 'set_range': sequence_path, duration and/or fps\n"
		"- 'add_actor' / 'remove_actor': sequence_path, actor_name\n"
		"- 'add_keyframes': sequence_path, actor_name, keys: [{time, location {x,y,z}, rotation {pitch,yaw,roll}, scale {x,y,z}, visible, fov, focal_length, interpolation}]\n"
		"- 'add_camera_cut': sequence_path, actor_name (a camera), time (default 0)\n"
		"- 'place_in_level': sequence_path, auto_play (default true)\n\n"
		"add_keyframes adds the actor when needed; only the given components get keys and a key at the same time is replaced. "
		"Rotations are interpolated as numbers: go from 170 to 190, not to -170. fov is for plain cameras, focal_length (mm) for Cine Cameras. "
		"Spawn cameras with spawn_actor (/Script/CinematicCamera.CineCameraActor). Assets are not saved."
	);
	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"), FString(TEXT("One of: ")) + SequencerTool::ValidOperations, true));
	Info.Parameters.Add(FMCPToolParameter(TEXT("sequence_path"), TEXT("string"), TEXT("Level Sequence asset path")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_name"), TEXT("string"), TEXT("create_sequence: name of the new asset")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("package_path"), TEXT("string"), TEXT("create_sequence: folder (default /Game/Cinematics)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("duration"), TEXT("number"), TEXT("create_sequence, set_range: seconds")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("fps"), TEXT("number"), TEXT("create_sequence, set_range: display frame rate")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("actor_name"), TEXT("string"), TEXT("Level actor (name or label)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("keys"), TEXT("array"), TEXT("add_keyframes: keys, each with time and the values to key")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("interpolation"), TEXT("string"), TEXT("add_keyframes: cubic (default), linear or constant; a key can override it")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("time"), TEXT("number"), TEXT("add_camera_cut: seconds (default 0)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("auto_play"), TEXT("boolean"), TEXT("place_in_level: play when the game starts (default true)")));
	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_Sequencer::Execute(const TSharedRef<FJsonObject>& Params)
{
	FString Operation;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("operation"), Operation, Error))
	{
		return Error.GetValue();
	}

	Operation = Operation.ToLower();
	if (Operation == TEXT("create_sequence")) { return ExecuteCreateSequence(Params); }
	if (Operation == TEXT("get_sequence")) { return ExecuteGetSequence(Params); }
	if (Operation == TEXT("set_range")) { return ExecuteSetRange(Params); }
	if (Operation == TEXT("add_actor")) { return ExecuteAddActor(Params); }
	if (Operation == TEXT("remove_actor")) { return ExecuteRemoveActor(Params); }
	if (Operation == TEXT("add_keyframes")) { return ExecuteAddKeyframes(Params); }
	if (Operation == TEXT("add_camera_cut")) { return ExecuteAddCameraCut(Params); }
	if (Operation == TEXT("place_in_level")) { return ExecutePlaceInLevel(Params); }

	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: %s"), *Operation, SequencerTool::ValidOperations));
}

ULevelSequence* FMCPTool_Sequencer::LoadSequence(const TSharedRef<FJsonObject>& Params, TOptional<FMCPToolResult>& OutError) const
{
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("sequence_path"), Path, OutError) || !ValidateBlueprintPathParam(Path, OutError))
	{
		return nullptr;
	}
	ULevelSequence* Sequence = LoadObject<ULevelSequence>(nullptr, *Path);
	if (!Sequence || !Sequence->GetMovieScene())
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("Level Sequence not found: %s"), *Path));
		return nullptr;
	}
	return Sequence;
}

bool FMCPTool_Sequencer::ResolveSequenceAndActor(const TSharedRef<FJsonObject>& Params, ULevelSequence*& OutSequence, AActor*& OutActor,
	TOptional<FMCPToolResult>& OutError) const
{
	OutSequence = LoadSequence(Params, OutError);
	FString ActorName;
	if (!OutSequence || !ExtractRequiredString(Params, TEXT("actor_name"), ActorName, OutError))
	{
		return false;
	}
	UWorld* World = nullptr;
	OutError = ValidateEditorContext(World);
	if (OutError.IsSet())
	{
		return false;
	}
	OutActor = FindActorByNameOrLabel(World, ActorName);
	if (!OutActor)
	{
		OutError = FMCPToolResult::Error(FString::Printf(TEXT("Actor not found: %s"), *ActorName));
		return false;
	}
	if (OutSequence->GetMovieScene()->IsReadOnly())
	{
		OutError = FMCPToolResult::Error(TEXT("The sequence is locked. Unlock it in Sequencer first."));
		return false;
	}
	return true;
}

FMCPToolResult FMCPTool_Sequencer::ExecuteCreateSequence(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	FString AssetName, PackageName, RangeError;
	TOptional<double> Duration;
	TOptional<int32> Fps;
	if (!ValidateNewAsset(Params, TEXT("/Game/Cinematics"), AssetName, PackageName, Error))
	{
		return Error.GetValue();
	}
	if (!SequencerTool::ReadDuration(Params, Duration, Fps, RangeError))
	{
		return FMCPToolResult::Error(RangeError);
	}

	UPackage* Package = CreatePackage(*PackageName);
	ULevelSequence* Sequence = NewObject<ULevelSequence>(Package, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
	Sequence->Initialize();
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	MovieScene->SetDisplayRate(FFrameRate(Fps.Get(30), 1));
	SequencerTool::SetRange(MovieScene, Duration.Get(5.0));
	FAssetRegistryModule::AssetCreated(Sequence);
	Package->MarkPackageDirty();

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("sequence_path"), Sequence->GetPathName());
	Data->SetNumberField(TEXT("duration"), SequencerTool::GetDuration(MovieScene));
	Data->SetNumberField(TEXT("fps"), Fps.Get(30));
	return FMCPToolResult::Success(FString::Printf(TEXT("Created Level Sequence %s (%.2f s, %d fps)"), *Sequence->GetPathName(),
		SequencerTool::GetDuration(MovieScene), Fps.Get(30)), Data);
}

FMCPToolResult FMCPTool_Sequencer::ExecuteGetSequence(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	const ULevelSequence* Sequence = LoadSequence(Params, Error);
	if (!Sequence)
	{
		return Error.GetValue();
	}
	const UMovieScene* MovieScene = Sequence->GetMovieScene();

	FString Lines;
	const auto NameOf = [MovieScene](const FGuid& Guid)
	{
		return MovieScene->GetObjectDisplayName(Guid).ToString();
	};

	TArray<TSharedPtr<FJsonValue>> Bindings;
	for (const FMovieSceneBinding& Binding : MovieScene->GetBindings())
	{
		TSharedPtr<FJsonObject> BindingJson = MakeShared<FJsonObject>();
		const FString Name = NameOf(Binding.GetObjectGuid());
		BindingJson->SetStringField(TEXT("name"), Name);
		Lines += FString::Printf(TEXT("- %s\n"), *Name);

		TArray<TSharedPtr<FJsonValue>> Tracks;
		for (const UMovieSceneTrack* Track : Binding.GetTracks())
		{
			TSet<FFrameNumber> Frames;
			for (const UMovieSceneSection* Section : Track->GetAllSections())
			{
				for (const FMovieSceneChannelEntry& Entry : Section->GetChannelProxy().GetAllEntries())
				{
					for (FMovieSceneChannel* Channel : Entry.GetChannels())
					{
						TArray<FFrameNumber> Times;
						Channel->GetKeys(TRange<FFrameNumber>::All(), &Times, nullptr);
						Frames.Append(Times);
					}
				}
			}
			Frames.Sort([](FFrameNumber A, FFrameNumber B) { return A < B; });

			TArray<TSharedPtr<FJsonValue>> KeyTimes;
			TArray<FString> KeyTexts;
			for (const FFrameNumber Frame : Frames)
			{
				const double Seconds = SequencerTool::ToSeconds(MovieScene, Frame);
				KeyTimes.Add(MakeShared<FJsonValueNumber>(Seconds));
				KeyTexts.Add(FString::Printf(TEXT("%.2f"), Seconds));
			}
			const FString TrackName = Track->GetDisplayName().ToString();
			TSharedPtr<FJsonObject> TrackJson = MakeShared<FJsonObject>();
			TrackJson->SetStringField(TEXT("name"), TrackName);
			TrackJson->SetStringField(TEXT("class"), Track->GetClass()->GetName());
			TrackJson->SetArrayField(TEXT("key_times"), KeyTimes);
			Tracks.Add(MakeShared<FJsonValueObject>(TrackJson));
			Lines += FString::Printf(TEXT("  - %s: keys at %s\n"), *TrackName, KeyTexts.Num() > 0 ? *FString::Join(KeyTexts, TEXT(", ")) : TEXT("(none)"));
		}
		BindingJson->SetArrayField(TEXT("tracks"), Tracks);
		Bindings.Add(MakeShared<FJsonValueObject>(BindingJson));
	}

	TArray<TSharedPtr<FJsonValue>> Cuts;
	if (const UMovieSceneTrack* CutTrack = MovieScene->GetCameraCutTrack())
	{
		for (const UMovieSceneSection* Section : CutTrack->GetAllSections())
		{
			const UMovieSceneCameraCutSection* Cut = Cast<UMovieSceneCameraCutSection>(Section);
			if (Cut && Cut->HasStartFrame() && Cut->HasEndFrame())
			{
				const FString Camera = NameOf(Cut->GetCameraBindingID().GetGuid());
				const double Start = SequencerTool::ToSeconds(MovieScene, Cut->GetInclusiveStartFrame());
				const double End = SequencerTool::ToSeconds(MovieScene, Cut->GetExclusiveEndFrame());
				TSharedPtr<FJsonObject> CutJson = MakeShared<FJsonObject>();
				CutJson->SetStringField(TEXT("camera"), Camera);
				CutJson->SetNumberField(TEXT("start"), Start);
				CutJson->SetNumberField(TEXT("end"), End);
				Cuts.Add(MakeShared<FJsonValueObject>(CutJson));
				Lines += FString::Printf(TEXT("- Camera cut: %s from %.2f to %.2f s\n"), *Camera, Start, End);
			}
		}
	}

	const double Duration = SequencerTool::GetDuration(MovieScene);
	const double Fps = MovieScene->GetDisplayRate().AsDecimal();
	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("sequence_path"), Sequence->GetPathName());
	Data->SetNumberField(TEXT("duration"), Duration);
	Data->SetNumberField(TEXT("fps"), Fps);
	Data->SetArrayField(TEXT("bindings"), Bindings);
	Data->SetArrayField(TEXT("camera_cuts"), Cuts);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s: %.2f s, %g fps\n%s"), *Sequence->GetName(), Duration, Fps, *Lines), Data);
}

FMCPToolResult FMCPTool_Sequencer::ExecuteSetRange(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ULevelSequence* Sequence = LoadSequence(Params, Error);
	if (!Sequence)
	{
		return Error.GetValue();
	}
	TOptional<double> Duration;
	TOptional<int32> Fps;
	FString RangeError;
	if (!SequencerTool::ReadDuration(Params, Duration, Fps, RangeError))
	{
		return FMCPToolResult::Error(RangeError);
	}
	if (!Duration.IsSet() && !Fps.IsSet())
	{
		return FMCPToolResult::Error(TEXT("Pass duration and/or fps"));
	}
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	if (MovieScene->IsReadOnly())
	{
		return FMCPToolResult::Error(TEXT("The sequence is locked. Unlock it in Sequencer first."));
	}

	MovieScene->Modify();
	if (Fps.IsSet())
	{
		MovieScene->SetDisplayRate(FFrameRate(Fps.GetValue(), 1));
	}
	if (Duration.IsSet())
	{
		SequencerTool::SetRange(MovieScene, Duration.GetValue());
	}
	SequencerTool::Refresh(Sequence);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s: %.2f s, %g fps"), *Sequence->GetName(), SequencerTool::GetDuration(MovieScene),
		MovieScene->GetDisplayRate().AsDecimal()));
}

FMCPToolResult FMCPTool_Sequencer::ExecuteAddActor(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ULevelSequence* Sequence = nullptr;
	AActor* Actor = nullptr;
	if (!ResolveSequenceAndActor(Params, Sequence, Actor, Error))
	{
		return Error.GetValue();
	}
	Sequence->Modify();
	Sequence->GetMovieScene()->Modify();
	bool bAdded = false;
	SequencerTool::FindOrAddActor(Sequence, Actor, bAdded);
	SequencerTool::Refresh(Sequence);
	return FMCPToolResult::Success(FString::Printf(TEXT("'%s' %s %s"), *Actor->GetActorLabel(),
		bAdded ? TEXT("was added to") : TEXT("was already in"), *Sequence->GetName()));
}

FMCPToolResult FMCPTool_Sequencer::ExecuteRemoveActor(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ULevelSequence* Sequence = nullptr;
	AActor* Actor = nullptr;
	if (!ResolveSequenceAndActor(Params, Sequence, Actor, Error))
	{
		return Error.GetValue();
	}
	const FGuid Guid = SequencerTool::FindActorBinding(Sequence, Actor);
	if (!Guid.IsValid())
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("'%s' is not in %s"), *Actor->GetActorLabel(), *Sequence->GetName()));
	}

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	Sequence->Modify();
	MovieScene->Modify();

	TArray<FGuid> Guids = { Guid };
	for (int32 Index = 0; Index < MovieScene->GetPossessableCount(); ++Index)
	{
		if (MovieScene->GetPossessable(Index).GetParent() == Guid)
		{
			Guids.Add(MovieScene->GetPossessable(Index).GetGuid());
		}
	}
	int32 RemovedCuts = 0;
	if (UMovieSceneTrack* CutTrack = MovieScene->GetCameraCutTrack())
	{
		CutTrack->Modify();
		const TArray<UMovieSceneSection*> Sections = CutTrack->GetAllSections();
		for (UMovieSceneSection* Section : Sections)
		{
			const UMovieSceneCameraCutSection* Cut = Cast<UMovieSceneCameraCutSection>(Section);
			if (Cut && Cut->GetCameraBindingID().GetGuid() == Guid)
			{
				CutTrack->RemoveSection(*Section);
				++RemovedCuts;
			}
		}
	}
	for (int32 Index = Guids.Num() - 1; Index >= 0; --Index)
	{
		MovieScene->RemovePossessable(Guids[Index]);
		Sequence->UnbindPossessableObjects(Guids[Index]);
	}
	SequencerTool::Refresh(Sequence);
	return FMCPToolResult::Success(FString::Printf(TEXT("Removed '%s' from %s with its tracks%s"), *Actor->GetActorLabel(), *Sequence->GetName(),
		RemovedCuts > 0 ? *FString::Printf(TEXT(" and %d camera cut(s)"), RemovedCuts) : TEXT("")));
}

FMCPToolResult FMCPTool_Sequencer::ExecuteAddKeyframes(const TSharedRef<FJsonObject>& Params)
{
	using namespace SequencerTool;

	TOptional<FMCPToolResult> Error;
	ULevelSequence* Sequence = nullptr;
	AActor* Actor = nullptr;
	if (!ResolveSequenceAndActor(Params, Sequence, Actor, Error))
	{
		return Error.GetValue();
	}
	const TArray<TSharedPtr<FJsonValue>>* KeysJson = nullptr;
	if (!Params->TryGetArrayField(TEXT("keys"), KeysJson) || KeysJson->Num() == 0)
	{
		return FMCPToolResult::Error(TEXT("keys must be a list with at least one key, e.g. [{\"time\":0,\"location\":{\"x\":0,\"y\":0,\"z\":100}}]"));
	}

	UMovieScene* MovieScene = Sequence->GetMovieScene();
	UCameraComponent* Camera = Actor->FindComponentByClass<UCameraComponent>();
	// Cine Cameras compute the field of view from the focal length, so keys on FieldOfView would have no effect
	const bool bCineCamera = Camera && Camera->GetClass()->FindPropertyByName(FocalLengthProperty);
	FString Problem;
	ERichCurveInterpMode DefaultInterp = RCIM_Cubic;
	if (!ReadInterp(*Params, DefaultInterp, Problem))
	{
		return FMCPToolResult::Error(Problem);
	}

	// Check every key before touching the sequence
	TArray<FSequenceKey> Keys;
	bool bTransform = false, bVisible = false, bLens = false;
	for (int32 Index = 0; Index < KeysJson->Num(); ++Index)
	{
		const auto Fail = [Index](const FString& Text) { return FMCPToolResult::Error(FString::Printf(TEXT("keys[%d]: %s"), Index, *Text)); };
		const TSharedPtr<FJsonObject>* Json = nullptr;
		double Time = 0.0;
		if (!(*KeysJson)[Index]->TryGetObject(Json) || !(*Json)->TryGetNumberField(TEXT("time"), Time) || FMath::Abs(Time) > MaxDuration)
		{
			return Fail(TEXT("needs time in seconds"));
		}
		FSequenceKey Key;
		Key.Frame = ToFrame(MovieScene, Time);
		Key.Interp = DefaultInterp;
		static const TCHAR* const Axes[3] = { TEXT("x"), TEXT("y"), TEXT("z") };
		static const TCHAR* const Angles[3] = { TEXT("roll"), TEXT("pitch"), TEXT("yaw") };
		if (!ReadInterp(**Json, Key.Interp, Problem)
			|| !ReadComponents(**Json, TEXT("location"), Axes, Key.Transform, Problem)
			|| !ReadComponents(**Json, TEXT("rotation"), Angles, Key.Transform + 3, Problem)
			|| !ReadComponents(**Json, TEXT("scale"), Axes, Key.Transform + 6, Problem))
		{
			return Fail(Problem);
		}
		bool bKeyVisible = false;
		if ((*Json)->TryGetBoolField(TEXT("visible"), bKeyVisible))
		{
			Key.Visible = bKeyVisible;
		}
		double Lens = 0.0;
		const TCHAR* LensField = bCineCamera ? TEXT("focal_length") : TEXT("fov");
		if ((*Json)->HasField(TEXT("fov")) || (*Json)->HasField(TEXT("focal_length")))
		{
			if (!Camera)
			{
				return Fail(FString::Printf(TEXT("'%s' has no camera"), *Actor->GetActorLabel()));
			}
			if (!(*Json)->TryGetNumberField(LensField, Lens) || Lens <= 0.0)
			{
				return Fail(FString::Printf(TEXT("this camera uses %s (a positive number)"), LensField));
			}
			Key.Lens = Lens;
		}

		bool bKeyTransform = false;
		for (const TOptional<double>& Value : Key.Transform)
		{
			bKeyTransform |= Value.IsSet();
		}
		if (!bKeyTransform && !Key.Visible.IsSet() && !Key.Lens.IsSet())
		{
			return Fail(TEXT("nothing to key. Use location, rotation, scale, visible, fov or focal_length."));
		}
		bTransform |= bKeyTransform;
		bVisible |= Key.Visible.IsSet();
		bLens |= Key.Lens.IsSet();
		Keys.Add(Key);
	}
	if (bTransform && !Actor->GetRootComponent())
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("'%s' has no transform to animate"), *Actor->GetActorLabel()));
	}

	Sequence->Modify();
	MovieScene->Modify();
	bool bAdded = false;
	const FGuid Guid = FindOrAddActor(Sequence, Actor, bAdded);
	bool bNew = false;

	if (bTransform)
	{
		UMovieSceneSection* Section = FindOrAddSection<UMovieScene3DTransformTrack>(MovieScene, Guid, NAME_None, bNew);
		TArrayView<FMovieSceneDoubleChannel*> Channels = Section->GetChannelProxy().GetChannels<FMovieSceneDoubleChannel>();
		if (Channels.Num() < 9)
		{
			return FMCPToolResult::Error(TEXT("Unexpected transform section in this sequence"));
		}
		if (bNew)
		{
			// Components without keys stay where the actor is now
			const USceneComponent* Root = Actor->GetRootComponent();
			const FVector Location = Root->GetRelativeLocation();
			const FRotator Rotation = Root->GetRelativeRotation();
			const FVector Scale = Root->GetRelativeScale3D();
			const double Defaults[9] = { Location.X, Location.Y, Location.Z, Rotation.Roll, Rotation.Pitch, Rotation.Yaw, Scale.X, Scale.Y, Scale.Z };
			for (int32 Index = 0; Index < 9; ++Index)
			{
				Channels[Index]->SetDefault(Defaults[Index]);
			}
		}
		for (int32 Index = 0; Index < 9; ++Index)
		{
			for (const FSequenceKey& Key : Keys)
			{
				if (Key.Transform[Index].IsSet())
				{
					SetKey<FMovieSceneDoubleChannel, FMovieSceneDoubleValue>(Channels[Index], Key.Frame, Key.Transform[Index].GetValue(), Key.Interp);
				}
			}
			Channels[Index]->AutoSetTangents();
		}
	}
	if (bVisible)
	{
		UMovieSceneSection* Section = FindOrAddSection<UMovieSceneVisibilityTrack>(MovieScene, Guid, FName("bHidden"), bNew);
		FMovieSceneBoolChannel* Channel = Section->GetChannelProxy().GetChannel<FMovieSceneBoolChannel>(0);
		if (bNew)
		{
			// The visibility section stores "visible", although the property is bHidden
			Channel->SetDefault(!Actor->IsHidden());
		}
		for (const FSequenceKey& Key : Keys)
		{
			if (Key.Visible.IsSet())
			{
				Channel->GetData().UpdateOrAddKey(Key.Frame, Key.Visible.GetValue());
			}
		}
	}
	if (bLens)
	{
		const FName Property = bCineCamera ? FocalLengthProperty : FName("FieldOfView");
		const FGuid CameraGuid = FindOrAddComponent(Sequence, Guid, Camera);
		UMovieSceneSection* Section = FindOrAddSection<UMovieSceneFloatTrack>(MovieScene, CameraGuid, Property, bNew);
		FMovieSceneFloatChannel* Channel = Section->GetChannelProxy().GetChannel<FMovieSceneFloatChannel>(0);
		for (const FSequenceKey& Key : Keys)
		{
			if (Key.Lens.IsSet())
			{
				SetKey<FMovieSceneFloatChannel, FMovieSceneFloatValue>(Channel, Key.Frame, Key.Lens.GetValue(), Key.Interp);
			}
		}
		Channel->AutoSetTangents();
	}
	Refresh(Sequence);

	const TRange<FFrameNumber> Range = MovieScene->GetPlaybackRange();
	const bool bOutside = Keys.ContainsByPredicate([&Range](const FSequenceKey& Key) { return Key.Frame < Range.GetLowerBoundValue() || Key.Frame > Range.GetUpperBoundValue(); });
	return FMCPToolResult::Success(FString::Printf(TEXT("Set %d key(s) for '%s' in %s%s"), Keys.Num(), *Actor->GetActorLabel(), *Sequence->GetName(),
		bOutside ? *FString::Printf(TEXT(". Some are outside the playback range (%.2f s): use set_range to play them."), GetDuration(MovieScene)) : TEXT("")));
}

FMCPToolResult FMCPTool_Sequencer::ExecuteAddCameraCut(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ULevelSequence* Sequence = nullptr;
	AActor* Actor = nullptr;
	if (!ResolveSequenceAndActor(Params, Sequence, Actor, Error))
	{
		return Error.GetValue();
	}
	if (!Actor->FindComponentByClass<UCameraComponent>())
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("'%s' has no camera"), *Actor->GetActorLabel()));
	}
	UMovieScene* MovieScene = Sequence->GetMovieScene();
	double Time = 0.0;
	Params->TryGetNumberField(TEXT("time"), Time);
	if (Time < 0.0 || Time >= SequencerTool::GetDuration(MovieScene))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("time must be inside the sequence (0 to %.2f s)"), SequencerTool::GetDuration(MovieScene)));
	}

	Sequence->Modify();
	MovieScene->Modify();
	bool bAdded = false;
	const FGuid Guid = SequencerTool::FindOrAddActor(Sequence, Actor, bAdded);
	UMovieSceneCameraCutTrack* Track = Cast<UMovieSceneCameraCutTrack>(MovieScene->GetCameraCutTrack());
	if (!Track)
	{
		Track = CastChecked<UMovieSceneCameraCutTrack>(MovieScene->AddCameraCutTrack(UMovieSceneCameraCutTrack::StaticClass()));
	}
	Track->Modify();
	Track->AddNewCameraCut(UE::MovieScene::FRelativeObjectBindingID(Guid), SequencerTool::ToFrame(MovieScene, Time));
	SequencerTool::Refresh(Sequence);
	return FMCPToolResult::Success(FString::Printf(TEXT("%s shows '%s' from %.2f s on"), *Sequence->GetName(), *Actor->GetActorLabel(), Time));
}

FMCPToolResult FMCPTool_Sequencer::ExecutePlaceInLevel(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	ULevelSequence* Sequence = LoadSequence(Params, Error);
	if (!Sequence)
	{
		return Error.GetValue();
	}
	UWorld* World = nullptr;
	if (TOptional<FMCPToolResult> ContextError = ValidateEditorContext(World))
	{
		return ContextError.GetValue();
	}
	ALevelSequenceActor* Actor = World->SpawnActor<ALevelSequenceActor>();
	if (!Actor)
	{
		return FMCPToolResult::Error(TEXT("Failed to spawn the Level Sequence Actor"));
	}
	Actor->SetSequence(Sequence);
	Actor->PlaybackSettings.bAutoPlay = ExtractOptionalBool(Params, TEXT("auto_play"), true);
	Actor->SetActorLabel(Sequence->GetName());
	MarkWorldDirty(World);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("actor_name"), Actor->GetActorLabel());
	return FMCPToolResult::Success(FString::Printf(TEXT("Placed '%s' in the level%s"), *Actor->GetActorLabel(),
		Actor->PlaybackSettings.bAutoPlay ? TEXT("; it plays when the game starts") : TEXT("")), Data);
}
