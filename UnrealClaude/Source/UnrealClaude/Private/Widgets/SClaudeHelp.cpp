// Copyright Silvanei Martins. Todos os direitos reservados.

#include "SClaudeHelp.h"
#include "ClaudeLanguage.h"
#include "ClaudeHelp.h"
#include "ClaudeTheme.h"
#include "SMarkdownWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

void SClaudeHelp::OpenWindow()
{
	static TWeakPtr<SWindow> OpenedWindow;
	if (TSharedPtr<SWindow> Existing = OpenedWindow.Pin())
	{
		if (Existing->IsWindowMinimized())
		{
			Existing->Restore();
		}
		Existing->BringToFront();
		return;
	}

	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("HelpWindowTitle", "Ajuda do Martins Unreal Claude"))
		.ClientSize(FVector2D(640.0f, 720.0f))
		.SupportsMaximize(true)
		.SupportsMinimize(false)
		[
			SNew(SClaudeHelp)
		];
	OpenedWindow = Window;

	// Child of the editor window: stays above it while the user tries things out
	if (TSharedPtr<SWindow> Root = FGlobalTabmanager::Get()->GetRootWindow())
	{
		FSlateApplication::Get().AddWindowAsNativeChild(Window, Root.ToSharedRef());
	}
	else
	{
		FSlateApplication::Get().AddWindow(Window);
	}
}

void SClaudeHelp::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(14.0f, 12.0f))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SSearchBox)
				.HintText(LOCTEXT("HelpSearchHint", "Buscar na ajuda... (ex.: desfazer, imagem, aprovação)"))
				.OnTextChanged_Lambda([this](const FText& Text) { SetSearch(Text.ToString()); })
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(List, SVerticalBox)
				]
			]
		]
	];

	RebuildList();

	FClaudeLanguage::OnChanged().AddSPLambda(this, [this]()
	{
		// The entries of the other language are different objects
		OpenEntry = nullptr;
		RebuildList();
	});
}

void SClaudeHelp::SetSearch(const FString& InSearch)
{
	Search = InSearch;
	RebuildList();
}

void SClaudeHelp::RebuildList()
{
	List->ClearChildren();
	VisibleCount = 0;

	for (const FClaudeHelpSection& Section : FClaudeHelp::GetSections())
	{
		bool bHeaderAdded = false;
		for (const FClaudeHelpEntry& Entry : Section.Entries)
		{
			if (!FClaudeHelp::Matches(Section, Entry, Search))
			{
				continue;
			}
			if (!bHeaderAdded)
			{
				bHeaderAdded = true;
				List->AddSlot()
				.AutoHeight()
				.Padding(2.0f, 12.0f, 2.0f, 4.0f)
				[
					SNew(STextBlock)
					.Text(Section.Title)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity_Lambda([]() { return FSlateColor(FClaudeTheme::Heading()); })
				];
			}
			++VisibleCount;
			List->AddSlot()
			.AutoHeight()
			.Padding(0.0f, 0.0f, 0.0f, 3.0f)
			[
				MakeEntry(Entry)
			];
		}
	}

	if (VisibleCount == 0)
	{
		List->AddSlot()
		.AutoHeight()
		.Padding(2.0f, 16.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("HelpNoResults", "Nada encontrado. Tente outra palavra ou pergunte ao Claude no chat."))
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];
	}
}

TSharedRef<SWidget> SClaudeHelp::MakeEntry(const FClaudeHelpEntry& Entry)
{
	const FClaudeHelpEntry* EntryPtr = &Entry;

	TSharedRef<SBox> Body = SNew(SBox)
		.Padding(FMargin(26.0f, 4.0f, 10.0f, 10.0f))
		.Visibility_Lambda([this, EntryPtr]() { return OpenEntry == EntryPtr ? EVisibility::Visible : EVisibility::Collapsed; });
	TWeakPtr<SBox> WeakBody = Body;

	auto BuildAnswer = [WeakBody, EntryPtr, bBuilt = false]() mutable
	{
		TSharedPtr<SBox> Box = WeakBody.Pin();
		if (Box.IsValid() && !bBuilt)
		{
			bBuilt = true;
			Box->SetContent(SNew(SMarkdownWidget).Text(EntryPtr->Answer.ToString()));
		}
	};
	if (OpenEntry == EntryPtr)
	{
		// Still open after a search
		BuildAnswer();
	}

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(0.0f)
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ContentPadding(FMargin(6.0f, 6.0f))
				.HAlign(HAlign_Fill)
				.OnClicked_Lambda([this, EntryPtr, BuildAnswer]() mutable
				{
					// Accordion: opening a question closes the other one
					OpenEntry = OpenEntry == EntryPtr ? nullptr : EntryPtr;
					BuildAnswer();
					return FReply::Handled();
				})
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 6.0f, 0.0f)
					[
						SNew(SImage)
						.Image_Lambda([this, EntryPtr]()
						{
							return FCoreStyle::Get().GetBrush(OpenEntry == EntryPtr ? "TreeArrow_Expanded" : "TreeArrow_Collapsed");
						})
						.ColorAndOpacity(FSlateColor::UseForeground())
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(Entry.Question)
						.AutoWrapText(true)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ColorAndOpacity_Lambda([]() { return FSlateColor(FClaudeTheme::TextPrimary()); })
					]
				]
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Body
			]
		];
}

#undef LOCTEXT_NAMESPACE
