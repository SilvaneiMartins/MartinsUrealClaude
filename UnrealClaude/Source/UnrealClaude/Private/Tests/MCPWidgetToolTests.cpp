// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "widget" MCP tool: create a Widget Blueprint, build a small HUD (canvas, vertical box,
 * text, button with label), change slots and properties, read the tree back and remove widgets.
 * The Widget Blueprint is created under /Game/__UnrealClaudeTests and deleted at the end, never saved.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "MCP/Tools/MCPTool_Widget.h"
#include "WidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "EditorAssetLibrary.h"
#include "Dom/JsonObject.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WidgetToolTest
{
	TSharedRef<FJsonObject> Params(const FString& Operation, const FString& WidgetPath)
	{
		TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetStringField(TEXT("operation"), Operation);
		if (!WidgetPath.IsEmpty())
		{
			Json->SetStringField(TEXT("widget_path"), WidgetPath);
		}
		return Json;
	}

	TSharedPtr<FJsonObject> XY(double X, double Y)
	{
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		Json->SetNumberField(TEXT("x"), X);
		Json->SetNumberField(TEXT("y"), Y);
		return Json;
	}
}

BEGIN_DEFINE_SPEC(
	FMCPWidgetToolSpec,
	"UnrealClaude.MCP.Tools.Widget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FMCPTool_Widget Tool;
	FString WidgetPath;
	UWidgetBlueprint* WidgetBlueprint = nullptr;
END_DEFINE_SPEC(FMCPWidgetToolSpec)

void FMCPWidgetToolSpec::Define()
{
	using namespace WidgetToolTest;

	BeforeEach([this]()
	{
		const FString AssetName = FString::Printf(TEXT("WBP_ClaudeTest_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8));
		TSharedRef<FJsonObject> Create = Params(TEXT("create"), FString());
		Create->SetStringField(TEXT("asset_name"), AssetName);
		Create->SetStringField(TEXT("package_path"), TEXT("/Game/__UnrealClaudeTests"));
		const FMCPToolResult Result = Tool.Execute(Create);
		TestTrue(TEXT("create: ") + Result.Message, Result.bSuccess);

		WidgetPath = Result.Data.IsValid() ? Result.Data->GetStringField(TEXT("widget_path")) : FString();
		WidgetBlueprint = LoadObject<UWidgetBlueprint>(nullptr, *WidgetPath);
	});

	AfterEach([this]()
	{
		if (WidgetBlueprint)
		{
			UEditorAssetLibrary::DeleteLoadedAsset(WidgetBlueprint);
		}
		WidgetBlueprint = nullptr;
	});

	It("creates a Widget Blueprint with a CanvasPanel root", [this]()
	{
		if (!TestNotNull(TEXT("widget blueprint"), WidgetBlueprint))
		{
			return;
		}
		UWidget* Root = WidgetBlueprint->WidgetTree->RootWidget;
		TestTrue(TEXT("canvas root"), Root && Root->GetClass()->GetName() == TEXT("CanvasPanel"));

		TSharedRef<FJsonObject> Again = Params(TEXT("create"), FString());
		Again->SetStringField(TEXT("asset_name"), WidgetBlueprint->GetName());
		Again->SetStringField(TEXT("package_path"), TEXT("/Game/__UnrealClaudeTests"));
		TestFalse(TEXT("refuses an existing asset"), Tool.Execute(Again).bSuccess);
	});

	It("builds a hierarchy with slots, text and a labeled button", [this]()
	{
		if (!WidgetBlueprint)
		{
			return;
		}

		TSharedRef<FJsonObject> AddBox = Params(TEXT("add_widget"), WidgetPath);
		AddBox->SetStringField(TEXT("widget_type"), TEXT("VerticalBox"));
		AddBox->SetStringField(TEXT("widget_name"), TEXT("Menu"));
		AddBox->SetStringField(TEXT("anchors"), TEXT("center"));
		AddBox->SetObjectField(TEXT("alignment"), XY(0.5, 0.5));
		AddBox->SetObjectField(TEXT("size"), XY(400, 300));
		const FMCPToolResult BoxResult = Tool.Execute(AddBox);
		TestTrue(TEXT("add box: ") + BoxResult.Message, BoxResult.bSuccess);

		TSharedRef<FJsonObject> AddTitle = Params(TEXT("add_widget"), WidgetPath);
		AddTitle->SetStringField(TEXT("widget_type"), TEXT("TextBlock"));
		AddTitle->SetStringField(TEXT("widget_name"), TEXT("Title"));
		AddTitle->SetStringField(TEXT("parent"), TEXT("Menu"));
		AddTitle->SetStringField(TEXT("text"), TEXT("Pausado"));
		AddTitle->SetNumberField(TEXT("font_size"), 32);
		AddTitle->SetStringField(TEXT("color"), TEXT("#FFCC00"));
		AddTitle->SetStringField(TEXT("h_align"), TEXT("center"));
		AddTitle->SetNumberField(TEXT("padding"), 8);
		const FMCPToolResult TitleResult = Tool.Execute(AddTitle);
		TestTrue(TEXT("add title: ") + TitleResult.Message, TitleResult.bSuccess);

		TSharedRef<FJsonObject> AddButton = Params(TEXT("add_widget"), WidgetPath);
		AddButton->SetStringField(TEXT("widget_type"), TEXT("Button"));
		AddButton->SetStringField(TEXT("widget_name"), TEXT("ResumeButton"));
		AddButton->SetStringField(TEXT("parent"), TEXT("Menu"));
		AddButton->SetStringField(TEXT("text"), TEXT("Continuar"));
		AddButton->SetStringField(TEXT("fill"), TEXT("1"));
		const FMCPToolResult ButtonResult = Tool.Execute(AddButton);
		TestTrue(TEXT("add button: ") + ButtonResult.Message, ButtonResult.bSuccess);

		UWidgetTree* Tree = WidgetBlueprint->WidgetTree;
		UWidget* Menu = Tree->FindWidget(TEXT("Menu"));
		UTextBlock* Title = Cast<UTextBlock>(Tree->FindWidget(TEXT("Title")));
		UButton* Button = Cast<UButton>(Tree->FindWidget(TEXT("ResumeButton")));
		if (!TestNotNull(TEXT("menu"), Menu) || !TestNotNull(TEXT("title"), Title) || !TestNotNull(TEXT("button"), Button))
		{
			return;
		}

		const UCanvasPanelSlot* MenuSlot = Cast<UCanvasPanelSlot>(Menu->Slot);
		TestTrue(TEXT("menu in canvas"), MenuSlot != nullptr);
		if (MenuSlot)
		{
			TestEqual(TEXT("anchors center"), MenuSlot->GetAnchors().Minimum, FVector2D(0.5, 0.5));
			TestEqual(TEXT("size"), MenuSlot->GetSize(), FVector2D(400, 300));
		}

		TestEqual(TEXT("title text"), Title->GetText().ToString(), FString(TEXT("Pausado")));
		TestEqual(TEXT("font size"), Title->GetFont().Size, 32.0f);
		const UVerticalBoxSlot* TitleSlot = Cast<UVerticalBoxSlot>(Title->Slot);
		if (TestNotNull(TEXT("title in box"), TitleSlot))
		{
			TestEqual(TEXT("h_align"), TitleSlot->GetHorizontalAlignment(), HAlign_Center);
			TestEqual(TEXT("padding"), TitleSlot->GetPadding(), FMargin(8.0f));
		}

		const UTextBlock* Label = Cast<UTextBlock>(Button->GetContent());
		TestTrue(TEXT("button label"), Label && Label->GetText().ToString() == TEXT("Continuar"));
		const UVerticalBoxSlot* ButtonSlot = Cast<UVerticalBoxSlot>(Button->Slot);
		TestTrue(TEXT("button fill"), ButtonSlot && ButtonSlot->GetSize().SizeRule == ESlateSizeRule::Fill);

		const FMCPToolResult Tree2 = Tool.Execute(Params(TEXT("get_tree"), WidgetPath));
		TestTrue(TEXT("get_tree"), Tree2.bSuccess);
		TestTrue(TEXT("outline"), Tree2.Message.Contains(TEXT("Title (TextBlock) \"Pausado\"")));
	});

	It("rejects settings that don't fit the slot or widget", [this]()
	{
		if (!WidgetBlueprint)
		{
			return;
		}

		TSharedRef<FJsonObject> Add = Params(TEXT("add_widget"), WidgetPath);
		Add->SetStringField(TEXT("widget_type"), TEXT("Image"));
		Add->SetStringField(TEXT("widget_name"), TEXT("Icon"));
		TestTrue(TEXT("add image"), Tool.Execute(Add).bSuccess);

		TSharedRef<FJsonObject> Padding = Params(TEXT("set_widget"), WidgetPath);
		Padding->SetStringField(TEXT("widget_name"), TEXT("Icon"));
		Padding->SetNumberField(TEXT("padding"), 4);
		const FMCPToolResult PaddingResult = Tool.Execute(Padding);
		TestFalse(TEXT("padding in canvas"), PaddingResult.bSuccess);
		TestTrue(TEXT("explains canvas"), PaddingResult.Message.Contains(TEXT("CanvasPanel")));

		TSharedRef<FJsonObject> Text = Params(TEXT("set_widget"), WidgetPath);
		Text->SetStringField(TEXT("widget_name"), TEXT("Icon"));
		Text->SetStringField(TEXT("text"), TEXT("x"));
		TestFalse(TEXT("text on image"), Tool.Execute(Text).bSuccess);

		TSharedRef<FJsonObject> Child = Params(TEXT("add_widget"), WidgetPath);
		Child->SetStringField(TEXT("widget_type"), TEXT("TextBlock"));
		Child->SetStringField(TEXT("parent"), TEXT("Icon"));
		TestFalse(TEXT("image is not a panel"), Tool.Execute(Child).bSuccess);

		TSharedRef<FJsonObject> Unknown = Params(TEXT("add_widget"), WidgetPath);
		Unknown->SetStringField(TEXT("widget_type"), TEXT("NotAWidget"));
		TestFalse(TEXT("unknown type"), Tool.Execute(Unknown).bSuccess);

		TSharedRef<FJsonObject> Duplicate = Params(TEXT("add_widget"), WidgetPath);
		Duplicate->SetStringField(TEXT("widget_type"), TEXT("Image"));
		Duplicate->SetStringField(TEXT("widget_name"), TEXT("Icon"));
		TestFalse(TEXT("duplicate name"), Tool.Execute(Duplicate).bSuccess);
	});

	It("sets properties by name and removes widgets with their children", [this]()
	{
		if (!WidgetBlueprint)
		{
			return;
		}

		TSharedRef<FJsonObject> AddBox = Params(TEXT("add_widget"), WidgetPath);
		AddBox->SetStringField(TEXT("widget_type"), TEXT("HorizontalBox"));
		AddBox->SetStringField(TEXT("widget_name"), TEXT("Row"));
		TestTrue(TEXT("add row"), Tool.Execute(AddBox).bSuccess);

		TSharedRef<FJsonObject> AddText = Params(TEXT("add_widget"), WidgetPath);
		AddText->SetStringField(TEXT("widget_type"), TEXT("TextBlock"));
		AddText->SetStringField(TEXT("widget_name"), TEXT("Score"));
		AddText->SetStringField(TEXT("parent"), TEXT("Row"));
		TestTrue(TEXT("add score"), Tool.Execute(AddText).bSuccess);

		TSharedRef<FJsonObject> Set = Params(TEXT("set_widget"), WidgetPath);
		Set->SetStringField(TEXT("widget_name"), TEXT("Score"));
		TSharedPtr<FJsonObject> Properties = MakeShared<FJsonObject>();
		Properties->SetBoolField(TEXT("AutoWrapText"), true);
		Set->SetObjectField(TEXT("properties"), Properties);
		Set->SetStringField(TEXT("visibility"), TEXT("collapsed"));
		const FMCPToolResult SetResult = Tool.Execute(Set);
		TestTrue(TEXT("set: ") + SetResult.Message, SetResult.bSuccess);

		UTextBlock* Score = Cast<UTextBlock>(WidgetBlueprint->WidgetTree->FindWidget(TEXT("Score")));
		if (TestNotNull(TEXT("score"), Score))
		{
			TestTrue(TEXT("auto wrap"), Score->GetAutoWrapText());
			TestEqual(TEXT("collapsed"), Score->GetVisibility(), ESlateVisibility::Collapsed);
		}

		TSharedRef<FJsonObject> Remove = Params(TEXT("remove_widget"), WidgetPath);
		Remove->SetStringField(TEXT("widget_name"), TEXT("Row"));
		const FMCPToolResult RemoveResult = Tool.Execute(Remove);
		TestTrue(TEXT("remove: ") + RemoveResult.Message, RemoveResult.bSuccess);
		TestTrue(TEXT("child counted"), RemoveResult.Message.Contains(TEXT("1 child")));
		TestNull(TEXT("row gone"), WidgetBlueprint->WidgetTree->FindWidget(TEXT("Row")));
		TestNull(TEXT("score gone"), WidgetBlueprint->WidgetTree->FindWidget(TEXT("Score")));
	});
}

#endif
