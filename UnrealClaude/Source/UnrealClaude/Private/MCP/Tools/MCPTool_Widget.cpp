// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_Widget.h"
#include "MCP/MCPParamValidator.h"
#include "BlueprintLoader.h"
#include "BlueprintUtils.h"
#include "UnrealClaudeModule.h"

#include "WidgetBlueprint.h"
#include "WidgetBlueprintFactory.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Components/PanelWidget.h"
#include "Components/PanelSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Engine/Texture2D.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "Dom/JsonValue.h"

namespace WidgetTool
{
	const TCHAR* ValidOperations = TEXT("create, get_tree, add_widget, set_widget, remove_widget");

	/** Widget class from a short name (TextBlock, UTextBlock), a /Script path or a Widget Blueprint asset path */
	UClass* ResolveWidgetClass(const FString& TypeName, const UWidgetBlueprint* Target, FString& OutError)
	{
		UClass* Class = nullptr;
		if (TypeName.StartsWith(TEXT("/Game/")) || (TypeName.StartsWith(TEXT("/")) && !TypeName.StartsWith(TEXT("/Script/"))))
		{
			UWidgetBlueprint* Nested = LoadObject<UWidgetBlueprint>(nullptr, *TypeName);
			if (!Nested)
			{
				OutError = FString::Printf(TEXT("Widget Blueprint not found: %s"), *TypeName);
				return nullptr;
			}
			if (Nested == Target)
			{
				OutError = TEXT("A Widget Blueprint cannot contain itself");
				return nullptr;
			}
			Class = Nested->GeneratedClass;
		}
		else if (TypeName.StartsWith(TEXT("/Script/")))
		{
			Class = LoadClass<UWidget>(nullptr, *TypeName);
		}
		else
		{
			const FString Short = TypeName.StartsWith(TEXT("U")) && TypeName.Len() > 1 && FChar::IsUpper(TypeName[1]) ? TypeName.Mid(1) : TypeName;
			Class = LoadClass<UWidget>(nullptr, *FString::Printf(TEXT("/Script/UMG.%s"), *Short));
			if (!Class)
			{
				Class = FindFirstObject<UClass>(*Short, EFindFirstObjectOptions::NativeFirst);
			}
		}

		if (!Class || !Class->IsChildOf(UWidget::StaticClass()))
		{
			OutError = FString::Printf(TEXT("Unknown widget type '%s'. Use a UMG class name (CanvasPanel, VerticalBox, HorizontalBox, Overlay, Border, SizeBox, ScrollBox, TextBlock, RichTextBlock, Button, Image, ProgressBar, Slider, CheckBox, EditableTextBox, Spacer) or a Widget Blueprint path."), *TypeName);
			return nullptr;
		}
		if (Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) || Class == UUserWidget::StaticClass())
		{
			OutError = FString::Printf(TEXT("'%s' can't be placed directly"), *Class->GetName());
			return nullptr;
		}
		return Class;
	}

	/** Base if no widget or object in the tree uses it yet, otherwise Base_0, Base_1... */
	FName UniqueWidgetName(UWidgetTree* Tree, const FString& Base)
	{
		const FName Name(*Base);
		if (!Tree->FindWidget(Name) && !StaticFindObjectFast(nullptr, Tree, Name))
		{
			return Name;
		}
		return MakeUniqueObjectName(Tree, UWidget::StaticClass(), Name);
	}

	/** Construct a widget in the tree and give it the GUID the UMG compiler expects for every widget */
	UWidget* ConstructRegisteredWidget(UWidgetBlueprint* WidgetBlueprint, UClass* WidgetClass, FName Name)
	{
		UWidget* Widget = WidgetBlueprint->WidgetTree->ConstructWidget<UWidget>(WidgetClass, Name);
		if (Widget)
		{
			Widget->SetFlags(RF_Transactional);
			WidgetBlueprint->OnVariableAdded(Widget->GetFName());
		}
		return Widget;
	}

	bool ReadVector2D(const TSharedRef<FJsonObject>& Params, const TCHAR* Field, FVector2D& Out)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Params->TryGetObjectField(Field, Object))
		{
			return false;
		}
		double X = 0.0, Y = 0.0;
		(*Object)->TryGetNumberField(TEXT("x"), X);
		(*Object)->TryGetNumberField(TEXT("y"), Y);
		Out = FVector2D(X, Y);
		return true;
	}

	/** {r,g,b,a} in 0-1, or "#RRGGBB" / "#RRGGBBAA" (sRGB) */
	bool ReadColor(const TSharedRef<FJsonObject>& Params, const TCHAR* Field, FLinearColor& Out, FString& OutError)
	{
		FString Hex;
		if (Params->TryGetStringField(Field, Hex))
		{
			Hex.RemoveFromStart(TEXT("#"));
			if (Hex.Len() != 6 && Hex.Len() != 8)
			{
				OutError = FString::Printf(TEXT("'%s' must be {r,g,b,a} or \"#RRGGBB\""), Field);
				return false;
			}
			Out = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
			return true;
		}

		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Params->TryGetObjectField(Field, Object))
		{
			return false;
		}
		double R = 1.0, G = 1.0, B = 1.0, A = 1.0;
		(*Object)->TryGetNumberField(TEXT("r"), R);
		(*Object)->TryGetNumberField(TEXT("g"), G);
		(*Object)->TryGetNumberField(TEXT("b"), B);
		(*Object)->TryGetNumberField(TEXT("a"), A);
		Out = FLinearColor(R, G, B, A);
		return true;
	}

	/** Padding as a number (all sides) or {left, top, right, bottom} */
	bool ReadMargin(const TSharedRef<FJsonObject>& Params, const TCHAR* Field, FMargin& Out)
	{
		double Uniform = 0.0;
		if (Params->TryGetNumberField(Field, Uniform))
		{
			Out = FMargin(Uniform);
			return true;
		}
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Params->TryGetObjectField(Field, Object))
		{
			return false;
		}
		double L = 0.0, T = 0.0, R = 0.0, B = 0.0;
		(*Object)->TryGetNumberField(TEXT("left"), L);
		(*Object)->TryGetNumberField(TEXT("top"), T);
		(*Object)->TryGetNumberField(TEXT("right"), R);
		(*Object)->TryGetNumberField(TEXT("bottom"), B);
		Out = FMargin(L, T, R, B);
		return true;
	}

	bool ParseAnchorPreset(const FString& Preset, FAnchors& Out)
	{
		static const TMap<FString, FAnchors> Presets = {
			{ TEXT("top_left"), FAnchors(0.0f, 0.0f) },
			{ TEXT("top_center"), FAnchors(0.5f, 0.0f) },
			{ TEXT("top_right"), FAnchors(1.0f, 0.0f) },
			{ TEXT("center_left"), FAnchors(0.0f, 0.5f) },
			{ TEXT("center"), FAnchors(0.5f, 0.5f) },
			{ TEXT("center_right"), FAnchors(1.0f, 0.5f) },
			{ TEXT("bottom_left"), FAnchors(0.0f, 1.0f) },
			{ TEXT("bottom_center"), FAnchors(0.5f, 1.0f) },
			{ TEXT("bottom_right"), FAnchors(1.0f, 1.0f) },
			{ TEXT("stretch_top"), FAnchors(0.0f, 0.0f, 1.0f, 0.0f) },
			{ TEXT("stretch_bottom"), FAnchors(0.0f, 1.0f, 1.0f, 1.0f) },
			{ TEXT("stretch_left"), FAnchors(0.0f, 0.0f, 0.0f, 1.0f) },
			{ TEXT("stretch_right"), FAnchors(1.0f, 0.0f, 1.0f, 1.0f) },
			{ TEXT("stretch"), FAnchors(0.0f, 0.0f, 1.0f, 1.0f) },
		};
		if (const FAnchors* Found = Presets.Find(Preset.ToLower()))
		{
			Out = *Found;
			return true;
		}
		return false;
	}

	/** Slot properties shared by box, overlay, border, button, size box and scroll box slots (set by reflection) */
	bool SetSlotEnum(UPanelSlot* Slot, const TCHAR* PropertyName, int64 Value)
	{
		FProperty* Property = Slot->GetClass()->FindPropertyByName(PropertyName);
		void* Address = Property ? Property->ContainerPtrToValuePtr<void>(Slot) : nullptr;
		if (FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
		{
			EnumProperty->GetUnderlyingProperty()->SetIntPropertyValue(Address, Value);
			return true;
		}
		if (FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
		{
			ByteProperty->SetIntPropertyValue(Address, Value);
			return true;
		}
		return false;
	}

	int64 GetSlotEnum(const UPanelSlot* Slot, const TCHAR* PropertyName)
	{
		const FProperty* Property = Slot->GetClass()->FindPropertyByName(PropertyName);
		const void* Address = Property ? Property->ContainerPtrToValuePtr<void>(Slot) : nullptr;
		if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
		{
			return EnumProperty->GetUnderlyingProperty()->GetSignedIntPropertyValue(Address);
		}
		if (const FByteProperty* ByteProperty = CastField<FByteProperty>(Property))
		{
			return ByteProperty->GetSignedIntPropertyValue(Address);
		}
		return INDEX_NONE;
	}

	template<typename T>
	T* SlotStruct(UPanelSlot* Slot, const TCHAR* PropertyName)
	{
		FStructProperty* Property = CastField<FStructProperty>(Slot->GetClass()->FindPropertyByName(PropertyName));
		return Property && Property->Struct == TBaseStructure<T>::Get() ? Property->ContainerPtrToValuePtr<T>(Slot) : nullptr;
	}

	template<typename T>
	const T* SlotStruct(const UPanelSlot* Slot, const TCHAR* PropertyName)
	{
		return SlotStruct<T>(const_cast<UPanelSlot*>(Slot), PropertyName);
	}

	const TCHAR* HAlignNames[] = { TEXT("fill"), TEXT("left"), TEXT("center"), TEXT("right") };
	const TCHAR* VAlignNames[] = { TEXT("fill"), TEXT("top"), TEXT("center"), TEXT("bottom") };

	int32 ParseAlign(const FString& Value, const TCHAR* const (&Names)[4])
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (Value.Equals(Names[Index], ESearchCase::IgnoreCase))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	bool ParseVisibility(const FString& Value, ESlateVisibility& Out)
	{
		static const TMap<FString, ESlateVisibility> Names = {
			{ TEXT("visible"), ESlateVisibility::Visible },
			{ TEXT("collapsed"), ESlateVisibility::Collapsed },
			{ TEXT("hidden"), ESlateVisibility::Hidden },
			{ TEXT("hit_test_invisible"), ESlateVisibility::HitTestInvisible },
			{ TEXT("self_hit_test_invisible"), ESlateVisibility::SelfHitTestInvisible },
		};
		if (const ESlateVisibility* Found = Names.Find(Value.ToLower()))
		{
			Out = *Found;
			return true;
		}
		return false;
	}

	TSharedPtr<FJsonObject> Vector2DJson(const FVector2D& Value)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("x"), Value.X);
		Json->SetNumberField(TEXT("y"), Value.Y);
		return Json;
	}

	TSharedPtr<FJsonObject> SlotJson(const UPanelSlot* Slot)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("type"), Slot->GetClass()->GetName());

		if (const UCanvasPanelSlot* Canvas = Cast<UCanvasPanelSlot>(Slot))
		{
			const FAnchors Anchors = Canvas->GetAnchors();
			Json->SetObjectField(TEXT("position"), Vector2DJson(Canvas->GetPosition()));
			Json->SetObjectField(TEXT("size"), Vector2DJson(Canvas->GetSize()));
			Json->SetObjectField(TEXT("alignment"), Vector2DJson(Canvas->GetAlignment()));
			TSharedPtr<FJsonObject> AnchorsJson = MakeShared<FJsonObject>();
			AnchorsJson->SetNumberField(TEXT("min_x"), Anchors.Minimum.X);
			AnchorsJson->SetNumberField(TEXT("min_y"), Anchors.Minimum.Y);
			AnchorsJson->SetNumberField(TEXT("max_x"), Anchors.Maximum.X);
			AnchorsJson->SetNumberField(TEXT("max_y"), Anchors.Maximum.Y);
			Json->SetObjectField(TEXT("anchors"), AnchorsJson);
			Json->SetBoolField(TEXT("auto_size"), Canvas->GetAutoSize());
			Json->SetNumberField(TEXT("z_order"), Canvas->GetZOrder());
			return Json;
		}

		if (const FMargin* Padding = SlotStruct<FMargin>(Slot, TEXT("Padding")))
		{
			TSharedPtr<FJsonObject> PaddingJson = MakeShared<FJsonObject>();
			PaddingJson->SetNumberField(TEXT("left"), Padding->Left);
			PaddingJson->SetNumberField(TEXT("top"), Padding->Top);
			PaddingJson->SetNumberField(TEXT("right"), Padding->Right);
			PaddingJson->SetNumberField(TEXT("bottom"), Padding->Bottom);
			Json->SetObjectField(TEXT("padding"), PaddingJson);
		}
		const int64 HAlign = GetSlotEnum(Slot, TEXT("HorizontalAlignment"));
		if (HAlign >= 0 && HAlign < 4)
		{
			Json->SetStringField(TEXT("h_align"), HAlignNames[HAlign]);
		}
		const int64 VAlign = GetSlotEnum(Slot, TEXT("VerticalAlignment"));
		if (VAlign >= 0 && VAlign < 4)
		{
			Json->SetStringField(TEXT("v_align"), VAlignNames[VAlign]);
		}
		if (const FSlateChildSize* Size = SlotStruct<FSlateChildSize>(Slot, TEXT("Size")))
		{
			if (Size->SizeRule == ESlateSizeRule::Fill)
			{
				Json->SetNumberField(TEXT("fill"), Size->Value);
			}
			else
			{
				Json->SetStringField(TEXT("fill"), TEXT("auto"));
			}
		}
		return Json;
	}

	TSharedPtr<FJsonObject> WidgetJson(UWidget* Widget, FString& Outline, int32 Depth)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("name"), Widget->GetName());
		Json->SetStringField(TEXT("type"), Widget->GetClass()->GetName());
		Json->SetBoolField(TEXT("is_variable"), Widget->bIsVariable);
		Json->SetStringField(TEXT("visibility"), StaticEnum<ESlateVisibility>()->GetNameStringByValue(static_cast<int64>(Widget->GetVisibility())));

		FString Extra;
		if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			Json->SetStringField(TEXT("text"), Text->GetText().ToString());
			Json->SetNumberField(TEXT("font_size"), Text->GetFont().Size);
			Extra = FString::Printf(TEXT(" \"%s\""), *Text->GetText().ToString().Left(60));
		}
		if (Widget->Slot)
		{
			Json->SetObjectField(TEXT("slot"), SlotJson(Widget->Slot));
		}

		Outline += FString::Printf(TEXT("%s%s (%s)%s\n"), *FString::ChrN(Depth * 2, TEXT(' ')), *Widget->GetName(), *Widget->GetClass()->GetName(), *Extra);

		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			TArray<TSharedPtr<FJsonValue>> Children;
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				if (UWidget* Child = Panel->GetChildAt(Index))
				{
					Children.Add(MakeShared<FJsonValueObject>(WidgetJson(Child, Outline, Depth + 1)));
				}
			}
			Json->SetArrayField(TEXT("children"), Children);
		}
		return Json;
	}
}

FMCPToolInfo FMCPTool_Widget::GetInfo() const
{
	FMCPToolInfo Info;
	Info.Name = TEXT("widget");
	Info.Description = TEXT(
		"UMG Widget Blueprints: create them and build the designer hierarchy (panels, texts, buttons, images).\n"
		"Operations: create, get_tree, add_widget, set_widget, remove_widget. Every change compiles the Widget Blueprint.\n"
		"Slot layout depends on the parent: CanvasPanel children use position/size/anchors/alignment/auto_size/z_order; "
		"VerticalBox/HorizontalBox/Overlay/Border/Button/SizeBox/ScrollBox children use padding/h_align/v_align (and fill in boxes).");

	Info.Parameters.Add(FMCPToolParameter(TEXT("operation"), TEXT("string"),
		TEXT("Operation: create, get_tree, add_widget, set_widget, remove_widget"), true));
	Info.Parameters.Add(FMCPToolParameter(TEXT("widget_path"), TEXT("string"),
		TEXT("Widget Blueprint asset path, e.g. /Game/UI/WBP_HUD (all operations except create)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("asset_name"), TEXT("string"),
		TEXT("Name of the new Widget Blueprint (create), e.g. WBP_HUD")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("package_path"), TEXT("string"),
		TEXT("Folder for the new asset (create, default /Game/UI)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("root_widget"), TEXT("string"),
		TEXT("Root panel type for create (default CanvasPanel)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("widget_type"), TEXT("string"),
		TEXT("Type to add (add_widget): CanvasPanel, VerticalBox, HorizontalBox, Overlay, Border, SizeBox, ScrollBox, TextBlock, Button, Image, ProgressBar, Slider, CheckBox, EditableTextBox, Spacer..., or a Widget Blueprint path")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("widget_name"), TEXT("string"),
		TEXT("Widget name in the hierarchy (add_widget: optional new name; set_widget/remove_widget: required)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("parent"), TEXT("string"),
		TEXT("Panel to add into (add_widget, default: the root; when the tree is empty the new widget becomes the root)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("text"), TEXT("string"),
		TEXT("Text of a TextBlock; on a Button, sets (or creates) its TextBlock label")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("font_size"), TEXT("number"), TEXT("TextBlock font size")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("color"), TEXT("object"),
		TEXT("{r,g,b,a} 0-1 or \"#RRGGBB\": text color, image tint, button background, border brush or progress bar fill")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("visibility"), TEXT("string"),
		TEXT("visible, collapsed, hidden, hit_test_invisible, self_hit_test_invisible")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("is_variable"), TEXT("boolean"),
		TEXT("Expose the widget as a variable in the graph (default true for add_widget)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("texture"), TEXT("string"), TEXT("Texture2D asset path for an Image")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("percent"), TEXT("number"), TEXT("ProgressBar percent 0-1")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("position"), TEXT("object"), TEXT("Canvas slot {x,y}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("size"), TEXT("object"), TEXT("Canvas slot {x,y}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("anchors"), TEXT("string"),
		TEXT("Canvas slot anchors: preset (top_left, top_center, top_right, center_left, center, center_right, bottom_left, bottom_center, bottom_right, stretch_top, stretch_bottom, stretch_left, stretch_right, stretch) or {min_x,min_y,max_x,max_y}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("alignment"), TEXT("object"), TEXT("Canvas slot pivot {x,y}, 0-1 (0.5,0.5 centers on the position)")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("auto_size"), TEXT("boolean"), TEXT("Canvas slot: size to content")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("z_order"), TEXT("integer"), TEXT("Canvas slot draw order")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("padding"), TEXT("object"), TEXT("Box/overlay slot padding: number or {left,top,right,bottom}")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("h_align"), TEXT("string"), TEXT("Box/overlay slot: fill, left, center, right")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("v_align"), TEXT("string"), TEXT("Box/overlay slot: fill, top, center, bottom")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("fill"), TEXT("string"), TEXT("VerticalBox/HorizontalBox slot: \"auto\" or a fill weight number")));
	Info.Parameters.Add(FMCPToolParameter(TEXT("properties"), TEXT("object"),
		TEXT("Any other widget property by name, value in Unreal text format, e.g. {\"Justification\": \"Center\", \"AutoWrapText\": \"True\"}")));

	Info.Annotations = FMCPToolAnnotations::Modifying();
	return Info;
}

FMCPToolResult FMCPTool_Widget::Execute(const TSharedRef<FJsonObject>& Params)
{
	FString Operation;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("operation"), Operation, Error))
	{
		return Error.GetValue();
	}

	Operation = Operation.ToLower();
	if (Operation == TEXT("create"))
	{
		return ExecuteCreate(Params);
	}
	if (Operation == TEXT("get_tree"))
	{
		return ExecuteGetTree(Params);
	}
	if (Operation == TEXT("add_widget"))
	{
		return ExecuteAddWidget(Params);
	}
	if (Operation == TEXT("set_widget"))
	{
		return ExecuteSetWidget(Params);
	}
	if (Operation == TEXT("remove_widget"))
	{
		return ExecuteRemoveWidget(Params);
	}

	return FMCPToolResult::Error(FString::Printf(TEXT("Unknown operation: %s. Valid: %s"), *Operation, WidgetTool::ValidOperations));
}

UWidgetBlueprint* FMCPTool_Widget::LoadWidgetBlueprint(const TSharedRef<FJsonObject>& Params, bool bForEdit, TOptional<FMCPToolResult>& OutError) const
{
	FString Path;
	if (!ExtractRequiredString(Params, TEXT("widget_path"), Path, OutError) || !ValidateBlueprintPathParam(Path, OutError))
	{
		return nullptr;
	}

	FString LoadError;
	UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(FBlueprintUtils::LoadBlueprint(Path, LoadError));
	if (!WidgetBlueprint)
	{
		OutError = FMCPToolResult::Error(LoadError.IsEmpty()
			? FString::Printf(TEXT("Not a Widget Blueprint: %s"), *Path)
			: LoadError);
		return nullptr;
	}
	if (bForEdit && !FBlueprintUtils::IsBlueprintEditable(WidgetBlueprint, LoadError))
	{
		OutError = FMCPToolResult::Error(LoadError);
		return nullptr;
	}
	if (!WidgetBlueprint->WidgetTree)
	{
		OutError = FMCPToolResult::Error(TEXT("Widget Blueprint has no widget tree"));
		return nullptr;
	}
	return WidgetBlueprint;
}

FMCPToolResult FMCPTool_Widget::ExecuteCreate(const TSharedRef<FJsonObject>& Params)
{
	FString AssetName;
	TOptional<FMCPToolResult> Error;
	if (!ExtractRequiredString(Params, TEXT("asset_name"), AssetName, Error))
	{
		return Error.GetValue();
	}
	FText NameError;
	if (!FName::IsValidXName(AssetName, INVALID_OBJECTNAME_CHARACTERS INVALID_LONGPACKAGE_CHARACTERS, &NameError))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Invalid asset name '%s': %s"), *AssetName, *NameError.ToString()));
	}

	FString PackagePath = ExtractOptionalString(Params, TEXT("package_path"), TEXT("/Game/UI"));
	if (!ValidateBlueprintPathParam(PackagePath, Error))
	{
		return Error.GetValue();
	}
	PackagePath.RemoveFromEnd(TEXT("/"));

	const FString PackageName = PackagePath / AssetName;
	if (FPackageName::DoesPackageExist(PackageName) || FindObject<UObject>(nullptr, *(PackageName + TEXT(".") + AssetName)))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("An asset already exists at %s"), *PackageName));
	}

	FString ClassError;
	UClass* RootClass = WidgetTool::ResolveWidgetClass(ExtractOptionalString(Params, TEXT("root_widget"), TEXT("CanvasPanel")), nullptr, ClassError);
	if (!RootClass)
	{
		return FMCPToolResult::Error(ClassError);
	}
	if (!RootClass->IsChildOf(UPanelWidget::StaticClass()))
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("root_widget must be a panel (CanvasPanel, VerticalBox, Overlay...), not %s"), *RootClass->GetName()));
	}

	UWidgetBlueprintFactory* Factory = NewObject<UWidgetBlueprintFactory>();
	Factory->ParentClass = UUserWidget::StaticClass();
	Factory->BlueprintType = BPTYPE_Normal;

	UPackage* Package = CreatePackage(*PackageName);
	UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(Factory->FactoryCreateNew(
		UWidgetBlueprint::StaticClass(), Package, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional, nullptr, GWarn));
	if (!WidgetBlueprint)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Failed to create Widget Blueprint %s"), *PackageName));
	}
	FAssetRegistryModule::AssetCreated(WidgetBlueprint);

	// The factory roots the tree with the project's default root widget (Project Settings > UMG Editor),
	// which may be none or another type: put the requested panel there
	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	if (!Tree->RootWidget || Tree->RootWidget->GetClass() != RootClass)
	{
		if (UWidget* DefaultRoot = Tree->RootWidget)
		{
			WidgetBlueprint->OnVariableRemoved(DefaultRoot->GetFName());
			Tree->RemoveWidget(DefaultRoot);
			DefaultRoot->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors);
		}
		Tree->RootWidget = WidgetTool::ConstructRegisteredWidget(WidgetBlueprint, RootClass, WidgetTool::UniqueWidgetName(Tree, RootClass->GetName()));
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("widget_path"), WidgetBlueprint->GetPathName());
	Data->SetStringField(TEXT("root_widget"), WidgetBlueprint->WidgetTree->RootWidget ? WidgetBlueprint->WidgetTree->RootWidget->GetName() : FString());
	return Finish(WidgetBlueprint, FString::Printf(TEXT("Created Widget Blueprint %s (root: %s)"), *WidgetBlueprint->GetPathName(), *RootClass->GetName()), Data);
}

FMCPToolResult FMCPTool_Widget::ExecuteGetTree(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UWidgetBlueprint* WidgetBlueprint = LoadWidgetBlueprint(Params, false, Error);
	if (!WidgetBlueprint)
	{
		return Error.GetValue();
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("widget_path"), WidgetBlueprint->GetPathName());
	FString Outline;
	if (UWidget* Root = WidgetBlueprint->WidgetTree->RootWidget)
	{
		Data->SetObjectField(TEXT("root"), WidgetTool::WidgetJson(Root, Outline, 0));
	}
	else
	{
		Outline = TEXT("(empty: add_widget without parent creates the root)\n");
	}
	Data->SetStringField(TEXT("outline"), Outline);
	return FMCPToolResult::Success(FString::Printf(TEXT("Widget tree of %s:\n%s"), *WidgetBlueprint->GetName(), *Outline), Data);
}

FMCPToolResult FMCPTool_Widget::ExecuteAddWidget(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UWidgetBlueprint* WidgetBlueprint = LoadWidgetBlueprint(Params, true, Error);
	if (!WidgetBlueprint)
	{
		return Error.GetValue();
	}
	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;

	FString TypeName;
	if (!ExtractRequiredString(Params, TEXT("widget_type"), TypeName, Error))
	{
		return Error.GetValue();
	}
	FString ClassError;
	UClass* WidgetClass = WidgetTool::ResolveWidgetClass(TypeName, WidgetBlueprint, ClassError);
	if (!WidgetClass)
	{
		return FMCPToolResult::Error(ClassError);
	}

	// Parent: named panel, or the root; an empty tree takes the new widget as its root
	UPanelWidget* Parent = nullptr;
	const FString ParentName = ExtractOptionalString(Params, TEXT("parent"));
	if (!ParentName.IsEmpty())
	{
		UWidget* Found = Tree->FindWidget(FName(*ParentName));
		Parent = Cast<UPanelWidget>(Found);
		if (!Parent)
		{
			return FMCPToolResult::Error(Found
				? FString::Printf(TEXT("'%s' is a %s and can't have children. Use a panel (CanvasPanel, VerticalBox, Overlay, Border, Button...)."), *ParentName, *Found->GetClass()->GetName())
				: FString::Printf(TEXT("Parent widget '%s' not found. Use get_tree to see the names."), *ParentName));
		}
	}
	else if (Tree->RootWidget)
	{
		Parent = Cast<UPanelWidget>(Tree->RootWidget);
		if (!Parent)
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("The root '%s' is not a panel; pass 'parent'."), *Tree->RootWidget->GetName()));
		}
	}

	if (Parent && !Parent->CanAddMoreChildren())
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("'%s' (%s) holds a single child and already has one."), *Parent->GetName(), *Parent->GetClass()->GetName()));
	}

	// Name: given (must be free) or generated from the type
	FString WidgetName = ExtractOptionalString(Params, TEXT("widget_name"));
	if (!WidgetName.IsEmpty())
	{
		FText NameError;
		if (!FName::IsValidXName(WidgetName, INVALID_OBJECTNAME_CHARACTERS, &NameError))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("Invalid widget name '%s': %s"), *WidgetName, *NameError.ToString()));
		}
		if (Tree->FindWidget(FName(*WidgetName)) || StaticFindObjectFast(nullptr, Tree, FName(*WidgetName)))
		{
			return FMCPToolResult::Error(FString::Printf(TEXT("A widget named '%s' already exists"), *WidgetName));
		}
	}
	else
	{
		FString Base = WidgetClass->GetName();
		Base.RemoveFromEnd(TEXT("_C"));
		WidgetName = WidgetTool::UniqueWidgetName(Tree, Base).ToString();
	}

	WidgetBlueprint->Modify();
	Tree->Modify();

	UWidget* Widget = WidgetTool::ConstructRegisteredWidget(WidgetBlueprint, WidgetClass, FName(*WidgetName));
	if (!Widget)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Failed to create %s"), *WidgetClass->GetName()));
	}
	Widget->bIsVariable = ExtractOptionalBool(Params, TEXT("is_variable"), true);

	if (Parent)
	{
		Parent->Modify();
		Parent->AddChild(Widget);
	}
	else
	{
		Tree->RootWidget = Widget;
	}

	TArray<FString> Changed;
	FString SettingsError;
	if (!ApplySettings(WidgetBlueprint, Widget, Params, Changed, SettingsError))
	{
		// Added, but some settings were wrong: keep the widget and say what failed
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
		return FMCPToolResult::Error(FString::Printf(TEXT("Added '%s' but could not apply settings: %s"), *WidgetName, *SettingsError));
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("widget_name"), Widget->GetName());
	Data->SetStringField(TEXT("widget_type"), WidgetClass->GetName());
	Data->SetStringField(TEXT("parent"), Parent ? Parent->GetName() : FString());
	if (Widget->Slot)
	{
		Data->SetObjectField(TEXT("slot"), WidgetTool::SlotJson(Widget->Slot));
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
	return Finish(WidgetBlueprint, FString::Printf(TEXT("Added %s '%s' %s"), *WidgetClass->GetName(), *Widget->GetName(),
		Parent ? *FString::Printf(TEXT("to '%s'"), *Parent->GetName()) : TEXT("as the root")), Data);
}

FMCPToolResult FMCPTool_Widget::ExecuteSetWidget(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UWidgetBlueprint* WidgetBlueprint = LoadWidgetBlueprint(Params, true, Error);
	if (!WidgetBlueprint)
	{
		return Error.GetValue();
	}

	FString WidgetName;
	if (!ExtractRequiredString(Params, TEXT("widget_name"), WidgetName, Error))
	{
		return Error.GetValue();
	}
	UWidget* Widget = WidgetBlueprint->WidgetTree->FindWidget(FName(*WidgetName));
	if (!Widget)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Widget '%s' not found. Use get_tree to see the names."), *WidgetName));
	}

	WidgetBlueprint->Modify();
	TArray<FString> Changed;
	FString SettingsError;
	if (!ApplySettings(WidgetBlueprint, Widget, Params, Changed, SettingsError))
	{
		return FMCPToolResult::Error(SettingsError);
	}
	if (Changed.Num() == 0)
	{
		return FMCPToolResult::Error(TEXT("Nothing to change: pass text, font_size, color, visibility, is_variable, texture, percent, slot settings or properties"));
	}

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("widget_name"), Widget->GetName());
	TArray<TSharedPtr<FJsonValue>> ChangedJson;
	for (const FString& Name : Changed)
	{
		ChangedJson.Add(MakeShared<FJsonValueString>(Name));
	}
	Data->SetArrayField(TEXT("changed"), ChangedJson);
	if (Widget->Slot)
	{
		Data->SetObjectField(TEXT("slot"), WidgetTool::SlotJson(Widget->Slot));
	}

	if (Changed.Contains(TEXT("is_variable")))
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
	}
	return Finish(WidgetBlueprint, FString::Printf(TEXT("Updated '%s': %s"), *Widget->GetName(), *FString::Join(Changed, TEXT(", "))), Data);
}

FMCPToolResult FMCPTool_Widget::ExecuteRemoveWidget(const TSharedRef<FJsonObject>& Params)
{
	TOptional<FMCPToolResult> Error;
	UWidgetBlueprint* WidgetBlueprint = LoadWidgetBlueprint(Params, true, Error);
	if (!WidgetBlueprint)
	{
		return Error.GetValue();
	}

	FString WidgetName;
	if (!ExtractRequiredString(Params, TEXT("widget_name"), WidgetName, Error))
	{
		return Error.GetValue();
	}
	UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
	UWidget* Widget = Tree->FindWidget(FName(*WidgetName));
	if (!Widget)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("Widget '%s' not found. Use get_tree to see the names."), *WidgetName));
	}

	TArray<UWidget*> Children;
	UWidgetTree::GetChildWidgets(Widget, Children);

	WidgetBlueprint->Modify();
	Tree->Modify();
	if (UPanelWidget* Parent = Widget->GetParent())
	{
		Parent->Modify();
	}
	Tree->RemoveWidget(Widget);

	// Like the designer's delete: drop their GUIDs and move them out of the tree so the names can be reused
	Children.Insert(Widget, 0);
	for (UWidget* Removed : Children)
	{
		WidgetBlueprint->OnVariableRemoved(Removed->GetFName());
		Removed->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors);
	}
	Children.RemoveAt(0);

	TSharedPtr<FJsonObject> Data = MakeShared<FJsonObject>();
	Data->SetStringField(TEXT("widget_name"), WidgetName);
	Data->SetNumberField(TEXT("children_removed"), Children.Num());

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
	return Finish(WidgetBlueprint, Children.Num() > 0
		? FString::Printf(TEXT("Removed '%s' and its %d child widget(s)"), *WidgetName, Children.Num())
		: FString::Printf(TEXT("Removed '%s'"), *WidgetName), Data);
}

bool FMCPTool_Widget::ApplySettings(UWidgetBlueprint* WidgetBlueprint, UWidget* Widget, const TSharedRef<FJsonObject>& Params,
	TArray<FString>& OutChanged, FString& OutError) const
{
	using namespace WidgetTool;
	Widget->Modify();

	// ---- Widget
	FString Text;
	if (Params->TryGetStringField(TEXT("text"), Text))
	{
		if (UTextBlock* TextBlock = Cast<UTextBlock>(Widget))
		{
			TextBlock->SetText(FText::FromString(Text));
		}
		else if (UButton* Button = Cast<UButton>(Widget))
		{
			// A button shows its text through a child TextBlock: reuse it, or create "<Button>_Text"
			UTextBlock* Label = Cast<UTextBlock>(Button->GetContent());
			if (!Label && Button->GetContent())
			{
				OutError = FString::Printf(TEXT("'%s' already contains a %s; set the text on that widget instead"), *Button->GetName(), *Button->GetContent()->GetClass()->GetName());
				return false;
			}
			if (!Label)
			{
				UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
				Tree->Modify();
				Label = Cast<UTextBlock>(ConstructRegisteredWidget(WidgetBlueprint, UTextBlock::StaticClass(), UniqueWidgetName(Tree, Button->GetName() + TEXT("_Text"))));
				Button->AddChild(Label);
				FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WidgetBlueprint);
			}
			Label->Modify();
			Label->SetText(FText::FromString(Text));
		}
		else
		{
			OutError = FString::Printf(TEXT("'text' applies to TextBlock or Button, not %s"), *Widget->GetClass()->GetName());
			return false;
		}
		OutChanged.Add(TEXT("text"));
	}

	double FontSize = 0.0;
	if (Params->TryGetNumberField(TEXT("font_size"), FontSize))
	{
		UTextBlock* TextBlock = Cast<UTextBlock>(Widget);
		if (!TextBlock)
		{
			OutError = TEXT("'font_size' applies to TextBlock");
			return false;
		}
		FSlateFontInfo Font = TextBlock->GetFont();
		Font.Size = FMath::Clamp(static_cast<float>(FontSize), 1.0f, 1000.0f);
		TextBlock->SetFont(Font);
		OutChanged.Add(TEXT("font_size"));
	}

	FLinearColor Color;
	if (ReadColor(Params, TEXT("color"), Color, OutError))
	{
		if (UTextBlock* TextBlock = Cast<UTextBlock>(Widget))
		{
			TextBlock->SetColorAndOpacity(FSlateColor(Color));
		}
		else if (UImage* Image = Cast<UImage>(Widget))
		{
			Image->SetColorAndOpacity(Color);
		}
		else if (UButton* Button = Cast<UButton>(Widget))
		{
			Button->SetBackgroundColor(Color);
		}
		else if (UBorder* Border = Cast<UBorder>(Widget))
		{
			Border->SetBrushColor(Color);
		}
		else if (UProgressBar* Bar = Cast<UProgressBar>(Widget))
		{
			Bar->SetFillColorAndOpacity(Color);
		}
		else
		{
			OutError = FString::Printf(TEXT("'color' applies to TextBlock, Image, Button, Border or ProgressBar, not %s; use 'properties'"), *Widget->GetClass()->GetName());
			return false;
		}
		OutChanged.Add(TEXT("color"));
	}
	else if (!OutError.IsEmpty())
	{
		return false;
	}

	FString VisibilityName;
	if (Params->TryGetStringField(TEXT("visibility"), VisibilityName))
	{
		ESlateVisibility Visibility;
		if (!ParseVisibility(VisibilityName, Visibility))
		{
			OutError = TEXT("visibility must be visible, collapsed, hidden, hit_test_invisible or self_hit_test_invisible");
			return false;
		}
		Widget->SetVisibility(Visibility);
		OutChanged.Add(TEXT("visibility"));
	}

	bool bIsVariable = false;
	if (Params->TryGetBoolField(TEXT("is_variable"), bIsVariable) && bIsVariable != static_cast<bool>(Widget->bIsVariable))
	{
		Widget->bIsVariable = bIsVariable;
		OutChanged.Add(TEXT("is_variable"));
	}

	FString TexturePath;
	if (Params->TryGetStringField(TEXT("texture"), TexturePath))
	{
		UImage* Image = Cast<UImage>(Widget);
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *TexturePath);
		if (!Image || !Texture)
		{
			OutError = Image ? FString::Printf(TEXT("Texture2D not found: %s"), *TexturePath) : TEXT("'texture' applies to Image");
			return false;
		}
		Image->SetBrushFromTexture(Texture);
		OutChanged.Add(TEXT("texture"));
	}

	double Percent = 0.0;
	if (Params->TryGetNumberField(TEXT("percent"), Percent))
	{
		UProgressBar* Bar = Cast<UProgressBar>(Widget);
		if (!Bar)
		{
			OutError = TEXT("'percent' applies to ProgressBar");
			return false;
		}
		Bar->SetPercent(FMath::Clamp(static_cast<float>(Percent), 0.0f, 1.0f));
		OutChanged.Add(TEXT("percent"));
	}

	const TSharedPtr<FJsonObject>* Properties = nullptr;
	if (Params->TryGetObjectField(TEXT("properties"), Properties))
	{
		for (const auto& Pair : (*Properties)->Values)
		{
			const FString Key(*Pair.Key);
			FProperty* Property = Widget->GetClass()->FindPropertyByName(FName(*Key));
			if (!Property || !Property->HasAnyPropertyFlags(CPF_Edit))
			{
				OutError = FString::Printf(TEXT("%s has no editable property '%s'"), *Widget->GetClass()->GetName(), *Key);
				return false;
			}
			FString Value;
			if (!Pair.Value->TryGetString(Value))
			{
				double Number = 0.0;
				bool bBool = false;
				Value = Pair.Value->TryGetNumber(Number) ? FString::SanitizeFloat(Number)
					: (Pair.Value->TryGetBool(bBool) ? (bBool ? TEXT("True") : TEXT("False")) : FString());
			}
			if (!Property->ImportText_InContainer(*Value, Widget, Widget, PPF_None))
			{
				OutError = FString::Printf(TEXT("Could not set %s to '%s'"), *Key, *Value);
				return false;
			}
			OutChanged.Add(Key);
		}
	}

	// ---- Slot
	UPanelSlot* Slot = Widget->Slot;
	static const TCHAR* CanvasFields[] = { TEXT("position"), TEXT("size"), TEXT("anchors"), TEXT("alignment"), TEXT("auto_size"), TEXT("z_order") };
	static const TCHAR* BoxFields[] = { TEXT("padding"), TEXT("h_align"), TEXT("v_align"), TEXT("fill") };
	bool bHasSlotSettings = false;
	for (const TCHAR* Field : CanvasFields) { bHasSlotSettings |= Params->HasField(Field); }
	for (const TCHAR* Field : BoxFields) { bHasSlotSettings |= Params->HasField(Field); }
	if (!bHasSlotSettings)
	{
		return true;
	}
	if (!Slot)
	{
		OutError = TEXT("The root widget has no slot: position, size, padding and alignment apply to widgets inside a panel");
		return false;
	}
	Slot->Modify();

	if (UCanvasPanelSlot* Canvas = Cast<UCanvasPanelSlot>(Slot))
	{
		for (const TCHAR* Field : BoxFields)
		{
			if (Params->HasField(Field))
			{
				OutError = FString::Printf(TEXT("'%s' is a box slot setting; children of a CanvasPanel use position, size, anchors, alignment, auto_size and z_order"), Field);
				return false;
			}
		}

		// Anchors first: position is relative to them
		FString Preset;
		const TSharedPtr<FJsonObject>* AnchorsObject = nullptr;
		if (Params->TryGetStringField(TEXT("anchors"), Preset))
		{
			FAnchors Anchors;
			if (!ParseAnchorPreset(Preset, Anchors))
			{
				OutError = FString::Printf(TEXT("Unknown anchors preset '%s'"), *Preset);
				return false;
			}
			Canvas->SetAnchors(Anchors);
			OutChanged.Add(TEXT("anchors"));
		}
		else if (Params->TryGetObjectField(TEXT("anchors"), AnchorsObject))
		{
			double MinX = 0.0, MinY = 0.0, MaxX = 0.0, MaxY = 0.0;
			(*AnchorsObject)->TryGetNumberField(TEXT("min_x"), MinX);
			(*AnchorsObject)->TryGetNumberField(TEXT("min_y"), MinY);
			MaxX = MinX;
			MaxY = MinY;
			(*AnchorsObject)->TryGetNumberField(TEXT("max_x"), MaxX);
			(*AnchorsObject)->TryGetNumberField(TEXT("max_y"), MaxY);
			Canvas->SetAnchors(FAnchors(MinX, MinY, MaxX, MaxY));
			OutChanged.Add(TEXT("anchors"));
		}

		FVector2D Vector;
		if (ReadVector2D(Params, TEXT("position"), Vector))
		{
			Canvas->SetPosition(Vector);
			OutChanged.Add(TEXT("position"));
		}
		if (ReadVector2D(Params, TEXT("size"), Vector))
		{
			Canvas->SetSize(Vector);
			OutChanged.Add(TEXT("size"));
		}
		if (ReadVector2D(Params, TEXT("alignment"), Vector))
		{
			Canvas->SetAlignment(Vector);
			OutChanged.Add(TEXT("alignment"));
		}
		bool bAutoSize = false;
		if (Params->TryGetBoolField(TEXT("auto_size"), bAutoSize))
		{
			Canvas->SetAutoSize(bAutoSize);
			OutChanged.Add(TEXT("auto_size"));
		}
		int32 ZOrder = 0;
		if (Params->TryGetNumberField(TEXT("z_order"), ZOrder))
		{
			Canvas->SetZOrder(ZOrder);
			OutChanged.Add(TEXT("z_order"));
		}
		return true;
	}

	for (const TCHAR* Field : CanvasFields)
	{
		if (Params->HasField(Field))
		{
			OutError = FString::Printf(TEXT("'%s' only applies inside a CanvasPanel; this widget is in a %s (use padding, h_align, v_align, fill)"), Field, *Slot->GetClass()->GetName());
			return false;
		}
	}

	FMargin Padding;
	if (ReadMargin(Params, TEXT("padding"), Padding))
	{
		FMargin* SlotPadding = SlotStruct<FMargin>(Slot, TEXT("Padding"));
		if (!SlotPadding)
		{
			OutError = FString::Printf(TEXT("%s has no padding"), *Slot->GetClass()->GetName());
			return false;
		}
		*SlotPadding = Padding;
		OutChanged.Add(TEXT("padding"));
	}

	FString Align;
	if (Params->TryGetStringField(TEXT("h_align"), Align))
	{
		const int32 Value = ParseAlign(Align, HAlignNames);
		if (Value == INDEX_NONE || !SetSlotEnum(Slot, TEXT("HorizontalAlignment"), Value))
		{
			OutError = Value == INDEX_NONE ? TEXT("h_align must be fill, left, center or right") : FString::Printf(TEXT("%s has no horizontal alignment"), *Slot->GetClass()->GetName());
			return false;
		}
		OutChanged.Add(TEXT("h_align"));
	}
	if (Params->TryGetStringField(TEXT("v_align"), Align))
	{
		const int32 Value = ParseAlign(Align, VAlignNames);
		if (Value == INDEX_NONE || !SetSlotEnum(Slot, TEXT("VerticalAlignment"), Value))
		{
			OutError = Value == INDEX_NONE ? TEXT("v_align must be fill, top, center or bottom") : FString::Printf(TEXT("%s has no vertical alignment"), *Slot->GetClass()->GetName());
			return false;
		}
		OutChanged.Add(TEXT("v_align"));
	}

	if (Params->HasField(TEXT("fill")))
	{
		FSlateChildSize* Size = SlotStruct<FSlateChildSize>(Slot, TEXT("Size"));
		if (!Size)
		{
			OutError = FString::Printf(TEXT("'fill' applies to VerticalBox/HorizontalBox children, not %s"), *Slot->GetClass()->GetName());
			return false;
		}
		double Weight = 0.0;
		FString Rule;
		if (Params->TryGetNumberField(TEXT("fill"), Weight))
		{
			*Size = FSlateChildSize(ESlateSizeRule::Fill);
			Size->Value = static_cast<float>(Weight);
		}
		else if (Params->TryGetStringField(TEXT("fill"), Rule) && Rule.Equals(TEXT("auto"), ESearchCase::IgnoreCase))
		{
			*Size = FSlateChildSize(ESlateSizeRule::Automatic);
		}
		else if (Params->TryGetStringField(TEXT("fill"), Rule) && LexTryParseString(Weight, *Rule))
		{
			*Size = FSlateChildSize(ESlateSizeRule::Fill);
			Size->Value = static_cast<float>(Weight);
		}
		else
		{
			OutError = TEXT("fill must be \"auto\" or a number");
			return false;
		}
		OutChanged.Add(TEXT("fill"));
	}

	// Slot values set by reflection reach the designer preview after this
	Slot->SynchronizeProperties();
	return true;
}

FMCPToolResult FMCPTool_Widget::Finish(UWidgetBlueprint* WidgetBlueprint, const FString& Message, TSharedPtr<FJsonObject> Data) const
{
	const FBlueprintCompileResult Compile = FBlueprintLoader::CompileBlueprintWithResult(WidgetBlueprint);
	FBlueprintUtils::MarkBlueprintDirty(WidgetBlueprint);
	if (!Compile.bSuccess)
	{
		return FMCPToolResult::Error(FString::Printf(TEXT("%s, but the Widget Blueprint failed to compile:\n%s"), *Message, *Compile.VerboseOutput));
	}
	Data->SetBoolField(TEXT("compiled"), true);
	return FMCPToolResult::Success(Message, Data);
}
