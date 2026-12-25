// Copyright Silvanei Martins. Todos os direitos reservados.

#include "SClaudeInputArea.h"
#include "ClaudeLanguage.h"
#include "ClipboardImageUtils.h"
#include "ClaudeTheme.h"
#include "UnrealClaudeConstants.h"
#include "UnrealClaudeModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SWrapBox.h"
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#include "Misc/Paths.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Styling/AppStyle.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SNullWidget.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "IImageWrapperModule.h"
#include "IImageWrapper.h"
#include "ClaudeLogCapture.h"
#include "OpenBlueprintContext.h"
#include "ClaudeReadOnlyMode.h"
#include "ClaudeSubsystem.h"
#include "ProjectContext.h"
#include "Engine/Blueprint.h"
#include "Input/DragAndDrop.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "DragAndDrop/ActorDragDropOp.h"
#include "DragAndDrop/CompositeDragDropOp.h"
#include "GameFramework/Actor.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Layout/SSpacer.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace ClaudeComposerStyle
{
	// Claude-orange accent used for the send button and the focused composer outline
	const FLinearColor Accent = FClaudeTheme::BrandAccent();

	/** Index of the current theme variant, for the per-variant brush / style caches below */
	int32 Variant()
	{
		return FClaudeTheme::IsLight() ? 1 : 0;
	}

	const FSlateBrush* FrameBrush(bool bFocused)
	{
		// Fetched by an attribute every frame, so the frame follows a theme change right away
		static TOptional<FSlateRoundedBoxBrush> Idle[2];
		static TOptional<FSlateRoundedBoxBrush> Focused[2];
		const int32 V = Variant();
		if (!Idle[V].IsSet())
		{
			Idle[V].Emplace(FClaudeTheme::InputFill(), 10.0f, FClaudeTheme::Outline(), 1.0f);
			Focused[V].Emplace(FClaudeTheme::InputFill(), 10.0f, Accent, 1.0f);
		}
		return bFocused ? &Focused[V].GetValue() : &Idle[V].GetValue();
	}

	/** Text box style with no background or border: the composer frame provides both */
	const FEditableTextBoxStyle& TransparentTextBox()
	{
		static const FEditableTextBoxStyle Style = []()
		{
			FEditableTextBoxStyle Result = FAppStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
			const FSlateNoResource None;
			Result.SetBackgroundImageNormal(None)
				.SetBackgroundImageHovered(None)
				.SetBackgroundImageFocused(None)
				.SetBackgroundImageReadOnly(None)
				.SetPadding(FMargin(2.0f, 2.0f));
			return Result;
		}();
		return Style;
	}

	/** Pill behind context chips (attached selection) */
	const FSlateBrush& ChipBrush()
	{
		static TOptional<FSlateRoundedBoxBrush> Brushes[2];
		const int32 V = Variant();
		if (!Brushes[V].IsSet())
		{
			Brushes[V].Emplace(FClaudeTheme::ChipFill(), 9.0f, Accent, 1.0f);
		}
		return Brushes[V].GetValue();
	}

	const FButtonStyle& RoundButton(bool bPrimary)
	{
		auto Make = [](const FLinearColor& Base)
		{
			FButtonStyle Result = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			Result.SetNormal(FSlateRoundedBoxBrush(Base, 8.0f))
				.SetHovered(FSlateRoundedBoxBrush(Base * 1.2f, 8.0f))
				.SetPressed(FSlateRoundedBoxBrush(Base * 0.8f, 8.0f))
				.SetDisabled(FSlateRoundedBoxBrush(FClaudeTheme::ButtonDisabled(), 8.0f))
				.SetNormalPadding(FMargin(14.0f, 5.0f))
				.SetPressedPadding(FMargin(14.0f, 6.0f, 14.0f, 4.0f));
			return Result;
		};
		static TOptional<FButtonStyle> Primary[2];
		static TOptional<FButtonStyle> Secondary[2];
		const int32 V = Variant();
		if (!Primary[V].IsSet())
		{
			Primary[V] = Make(Accent);
			Secondary[V] = Make(FClaudeTheme::ButtonSecondary());
		}
		return bPrimary ? Primary[V].GetValue() : Secondary[V].GetValue();
	}
}

static void ShowComposerNotification(const FText& Message);

void SClaudeInputArea::Construct(const FArguments& InArgs)
{
	bIsWaiting = InArgs._bIsWaiting;
	bEngineContext = InArgs._bEngineContext;
	bProjectContext = InArgs._bProjectContext;
	OnEngineContextChanged = InArgs._OnEngineContextChanged;
	OnProjectContextChanged = InArgs._OnProjectContextChanged;
	OnSend = InArgs._OnSend;
	OnCancel = InArgs._OnCancel;
	OnTextChangedDelegate = InArgs._OnTextChanged;
	OnImagesChangedDelegate = InArgs._OnImagesChanged;

	const FSlateColor MutedText(FClaudeTheme::TextMuted());

	ChildSlot
	[
		SNew(SVerticalBox)

		// Composer frame
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(this, &SClaudeInputArea::GetComposerBrush)
			.Padding(FMargin(10.0f, 8.0f, 8.0f, 6.0f))
			[
				SNew(SVerticalBox)

				// Image preview strip (starts collapsed)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SAssignNew(ImagePreviewStrip, SHorizontalBox)
					.Visibility(EVisibility::Collapsed)
				]

				// Context chips (selection, log errors...); hover shows exactly what is sent
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SAssignNew(ContextChips, SWrapBox)
					.UseAllottedSize(true)
					.InnerSlotPadding(FVector2D(4.0f, 4.0f))
					.Visibility(EVisibility::Collapsed)
				]

				// Anchor for the "@" mention list, which opens just above the text input
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(MentionMenu, SMenuAnchor)
					.Placement(MenuPlacement_AboveAnchor)
					.Method(EPopupMethod::UseCurrentWindow)
					.OnMenuOpenChanged_Lambda([this](bool bIsOpen)
					{
						// Closed from outside (click elsewhere): end the mention
						if (!bIsOpen && bMentionActive)
						{
							bMentionActive = false;
							MentionSource.End();
						}
					})
					.MenuContent(
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush("Menu.Background"))
						.Padding(2.0f)
						[
							SNew(SBox)
							.WidthOverride(380.0f)
							.MaxDesiredHeight(280.0f)
							[
								SAssignNew(MentionList, SListView<TSharedPtr<FComposerMention>>)
								.ListItemsSource(&MentionItems)
								.SelectionMode(ESelectionMode::Single)
								.OnGenerateRow(this, &SClaudeInputArea::GenerateMentionRow)
								.OnMouseButtonClick(this, &SClaudeInputArea::AcceptMention)
							]
						])
					[
						SNew(SSpacer)
						.Size(FVector2D(1.0f, 0.0f))
					]
				]

				// Anchor for the "/" command list (same place as the mention list; only one is open at a time)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SAssignNew(CommandMenu, SMenuAnchor)
					.Placement(MenuPlacement_AboveAnchor)
					.Method(EPopupMethod::UseCurrentWindow)
					.MenuContent(
						SNew(SBorder)
						.BorderImage(FAppStyle::GetBrush("Menu.Background"))
						.Padding(2.0f)
						[
							SNew(SBox)
							.WidthOverride(380.0f)
							.MaxDesiredHeight(280.0f)
							[
								SAssignNew(CommandList, SListView<TSharedPtr<FComposerCommandSuggestion>>)
								.ListItemsSource(&CommandItems)
								.SelectionMode(ESelectionMode::Single)
								.OnGenerateRow(this, &SClaudeInputArea::GenerateCommandRow)
								.OnMouseButtonClick_Lambda([this](TSharedPtr<FComposerCommandSuggestion> Suggestion)
								{
									AcceptCommand(Suggestion, true);
								})
							]
						])
					[
						SNew(SSpacer)
						.Size(FVector2D(1.0f, 0.0f))
					]
				]

				// Text input grows with its content up to MaxInputHeight, then scrolls
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(SBox)
					.MinDesiredHeight(44.0f)
					.MaxDesiredHeight(UnrealClaudeConstants::UI::MaxInputHeight)
					[
						SNew(SScrollBox)
						.Orientation(Orient_Vertical)
						+ SScrollBox::Slot()
						[
							SAssignNew(InputTextBox, SMultiLineEditableTextBox)
							.Style(&ClaudeComposerStyle::TransparentTextBox())
							.BackgroundColor(FLinearColor::Transparent)
							.HintText_Lambda([this]()
							{
								// Input stays editable while Claude replies so the next question can be drafted
								return bIsWaiting.Get()
									? LOCTEXT("InputHintWaiting", "Claude está respondendo... você já pode escrever a próxima pergunta")
									: LOCTEXT("InputHint", "Pergunte ao Claude sobre o seu projeto...");
							})
							.AutoWrapText(true)
							.AllowMultiLine(true)
							.ClearKeyboardFocusOnCommit(false)
							.ModiferKeyForNewLine(EModifierKey::Shift)
							.OnTextChanged(this, &SClaudeInputArea::HandleTextChanged)
							.OnTextCommitted(this, &SClaudeInputArea::HandleTextCommitted)
							.OnKeyDownHandler(this, &SClaudeInputArea::HandleInputKeyDown)
						]
					]
				]

				// Footer: attach / paste / caller pickers wrap onto extra lines when the panel is narrow
				// (e.g. docked beside Details); the send button stays pinned bottom-right
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(SWrapBox)
						.UseAllottedSize(true)
						.InnerSlotPadding(FVector2D(2.0f, 2.0f))

						// Attach image from disk (not focusable to preserve IME state)
						+ SWrapBox::Slot()
						[
							MakeFooterButton(
								LOCTEXT("AttachImage", "+ Imagem"),
								LOCTEXT("AttachImageTip", "Anexar imagens do disco (PNG, JPG, BMP). Você também pode arrastá-las para a caixa de mensagem."),
								FOnClicked::CreateSP(this, &SClaudeInputArea::HandleAttachImageClicked))
						]

						+ SWrapBox::Slot()
						[
							MakeFooterButton(
								LOCTEXT("UseSelection", "Usar seleção"),
								LOCTEXT("UseSelectionTip", "Enviar os atores selecionados no nível (classe, transform, componentes) e os assets selecionados no Content Browser como contexto da próxima mensagem"),
								FOnClicked::CreateSP(this, &SClaudeInputArea::HandleUseSelectionClicked))
						]

						+ SWrapBox::Slot()
						[
							MakeFooterButton(
								LOCTEXT("AttachLog", "Anexar log"),
								LOCTEXT("AttachLogTip", "Enviar os erros e warnings recentes do Output Log como contexto da próxima mensagem"),
								FOnClicked::CreateSP(this, &SClaudeInputArea::HandleAttachLogClicked))
						]

						+ SWrapBox::Slot()
						[
							MakeFooterButton(
								LOCTEXT("Paste", "Colar"),
								LOCTEXT("PasteTip", "Colar texto ou imagem (print) da área de transferência"),
								FOnClicked::CreateSP(this, &SClaudeInputArea::HandlePasteClicked))
						]

						+ SWrapBox::Slot()
						[
							InArgs._FooterContent.Widget
						]
					]

					// Send / Stop (not focusable to preserve IME state)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Bottom)
					.Padding(6.0f, 0.0f, 0.0f, 0.0f)
					[
						SAssignNew(SendButton, SButton)
						.ButtonStyle(&ClaudeComposerStyle::RoundButton(true))
						.IsFocusable(false)
						.IsEnabled_Lambda([this]()
						{
							return bIsWaiting.Get() || !CurrentInputText.TrimStartAndEnd().IsEmpty() || AttachedImagePaths.Num() > 0;
						})
						.ToolTipText_Lambda([this]()
						{
							return bIsWaiting.Get()
								? LOCTEXT("CancelTip", "Parar a resposta atual (Esc)")
								: LOCTEXT("SendTip", "Enviar mensagem (Enter)");
						})
						.OnClicked(this, &SClaudeInputArea::HandleSendCancelClicked)
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return bIsWaiting.Get() ? LOCTEXT("Cancel", "Parar") : LOCTEXT("Send", "Enviar"); })
							.ColorAndOpacity(FSlateColor(FLinearColor::White))
						]
					]
				]
			]
		]

		// Keyboard hint + character count under the composer (hint wraps when narrow)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f, 4.0f, 2.0f, 0.0f)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ComposerHint", "Enter envia  ·  Shift+Enter quebra linha  ·  @ menciona atores e assets  ·  / comandos  ·  seta para cima repete  ·  Esc para"))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(MutedText)
				.AutoWrapText(true)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					const int32 CharCount = CurrentInputText.Len();
					return CharCount > 0
						? FText::Format(LOCTEXT("CharCount", "{0} caracteres"), FText::AsNumber(CharCount))
						: FText::GetEmpty();
				})
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(MutedText)
			]
		]
	];

	RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateSP(this, &SClaudeInputArea::SyncSendButtonStyle));
	RegisterActiveTimer(1.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SClaudeInputArea::PollOpenBlueprint));

	// Standing context chips (Unreal Engine, Projeto) show from the start
	RebuildContextChips();
}

EActiveTimerReturnType SClaudeInputArea::SyncSendButtonStyle(double InCurrentTime, float InDeltaTime)
{
	// SButton has no style attribute, so swap orange "Enviar" / gray "Parar" when the waiting state flips
	const bool bWaitingNow = bIsWaiting.Get();
	if (SendButton.IsValid() && bWaitingNow != bSendButtonShowsStop)
	{
		bSendButtonShowsStop = bWaitingNow;
		SendButton->SetButtonStyle(&ClaudeComposerStyle::RoundButton(!bWaitingNow));
	}
	return EActiveTimerReturnType::Continue;
}

const FSlateBrush* SClaudeInputArea::GetComposerBrush() const
{
	return ClaudeComposerStyle::FrameBrush(bIsDragHovering || (InputTextBox.IsValid() && InputTextBox->HasKeyboardFocus()));
}

void SClaudeInputArea::SetText(const FString& NewText)
{
	CurrentInputText = NewText;
	if (InputTextBox.IsValid())
	{
		InputTextBox->SetText(FText::FromString(NewText));
	}
}

FString SClaudeInputArea::GetText() const
{
	return CurrentInputText;
}

void SClaudeInputArea::ClearText()
{
	CurrentInputText.Empty();
	if (InputTextBox.IsValid())
	{
		InputTextBox->SetText(FText::GetEmpty());
	}
	ClearAttachedImages();
	ClearContextItems();
}

void SClaudeInputArea::AddContextItem(const FComposerContextItem& Item)
{
	// Same key replaces the old snapshot, so a chip always reflects the latest capture
	const int32 Existing = ContextItems.IndexOfByPredicate([&Item](const FComposerContextItem& Other) { return Other.Key == Item.Key; });
	if (Existing != INDEX_NONE)
	{
		ContextItems[Existing] = Item;
	}
	else
	{
		ContextItems.Add(Item);
	}
	RebuildContextChips();
}

void SClaudeInputArea::RemoveContextItem(const FString& Key)
{
	ContextItems.RemoveAll([&Key](const FComposerContextItem& Item) { return Item.Key == Key; });
	RebuildContextChips();
}

void SClaudeInputArea::ClearContextItems()
{
	ContextItems.Empty();
	RebuildContextChips();
}

void SClaudeInputArea::RebuildContextChips()
{
	if (!ContextChips.IsValid())
	{
		return;
	}

	ContextChips->ClearChildren();

	UBlueprint* Suggested = SuggestedBlueprint.Get();
	const bool bOfferBlueprint = Suggested && !ContextItems.ContainsByPredicate([Suggested](const FComposerContextItem& Item)
	{
		return Item.Key == FOpenBlueprintContext::MakeContextKey(Suggested);
	});
	// Always shown: the standing context chips tell what goes with every message
	ContextChips->SetVisibility(EVisibility::Visible);

	// Read-only mode, only while on; × turns it off
	ContextChips->AddSlot()
	[
		SNew(SBorder)
		.BorderImage(&ClaudeComposerStyle::ChipBrush())
		.Padding(FMargin(8.0f, 2.0f, 2.0f, 2.0f))
		.Visibility_Lambda([]() { return FClaudeReadOnlyMode::IsEnabled() ? EVisibility::Visible : EVisibility::Collapsed; })
		.ToolTipText(LOCTEXT("ReadOnlyChipTip", "O Claude só consulta: lê arquivos, atores, Blueprints, assets e logs, mas não escreve arquivos, não roda comandos e não altera o nível."))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ReadOnlyChip", "Somente leitura"))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TagWarning()))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ContentPadding(FMargin(4.0f, 0.0f))
				.IsFocusable(false)
				.ToolTipText(LOCTEXT("ReadOnlyOffTip", "Desligar o modo somente leitura"))
				.OnClicked_Lambda([]()
				{
					FClaudeReadOnlyMode::SetEnabled(false);
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(LOCTEXT("RemoveContext", "×"))
					.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
				]
			]
		]
	];

	ContextChips->AddSlot()
	[
		MakeStandingContextChip(
			LOCTEXT("EngineContextChip", "Unreal Engine"),
			TAttribute<FText>::CreateLambda([]()
			{
				return FText::Format(LOCTEXT("EngineContextChipTip", "Prompt de sistema com boas práticas do Unreal Engine e as ferramentas MCP do editor ({0} caracteres). Vai junto com todas as mensagens."),
					FText::AsNumber(FClaudeCodeSubsystem::Get().GetEngineSystemPrompt().Len()));
			}),
			bEngineContext,
			OnEngineContextChanged)
	];

	ContextChips->AddSlot()
	[
		MakeStandingContextChip(
			LOCTEXT("ProjectContextChip", "Projeto"),
			TAttribute<FText>::CreateLambda([]()
			{
				const FString Summary = FProjectContextManager::Get().GetContextSummary();
				return FText::Format(LOCTEXT("ProjectContextChipTip", "Resumo do projeto, enviado com todas as mensagens:\n{0}\n\nO Claude pode pedir a lista completa de classes, arquivos e atores com a ferramenta unreal_get_project_context."),
					Summary.IsEmpty() ? LOCTEXT("ProjectContextEmpty", "(ainda não coletado; use Opções → Atualizar contexto do projeto)") : FText::FromString(Summary));
			}),
			bProjectContext,
			OnProjectContextChanged)
	];

	for (const FComposerContextItem& Item : ContextItems)
	{
		const FString Key = Item.Key;
		ContextChips->AddSlot()
		[
			SNew(SBorder)
			.BorderImage(&ClaudeComposerStyle::ChipBrush())
			.Padding(FMargin(8.0f, 2.0f, 2.0f, 2.0f))
			.ToolTipText(FText::FromString(Item.PromptContext))
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Item.Label))
					.TextStyle(FAppStyle::Get(), "SmallText")
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ContentPadding(FMargin(4.0f, 0.0f))
					.IsFocusable(false)
					.ToolTipText(LOCTEXT("RemoveContextTip", "Não enviar este contexto"))
					.OnClicked_Lambda([this, Key]()
					{
						RemoveContextItem(Key);
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(LOCTEXT("RemoveContext", "×"))
						.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
					]
				]
			]
		];
	}

	// Suggestion, not attached yet: a dimmer chip that attaches the Blueprint when clicked
	if (bOfferBlueprint)
	{
		const TWeakObjectPtr<UBlueprint> WeakBlueprint = Suggested;
		ContextChips->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(8.0f, 2.0f))
			.IsFocusable(false)
			.ToolTipText(LOCTEXT("OfferBlueprintTip", "Enviar um resumo do Blueprint aberto (classe pai, componentes, variáveis, funções e eventos) com a próxima mensagem"))
			.OnClicked_Lambda([this, WeakBlueprint]()
			{
				AttachBlueprint(WeakBlueprint.Get());
				SetFocusToInputBox();
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("OfferBlueprint", "+ Incluir {0}"), FText::FromString(Suggested->GetName())))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(ClaudeComposerStyle::Accent))
			]
		];
	}
}

TSharedRef<SWidget> SClaudeInputArea::MakeStandingContextChip(const FText& Label, TAttribute<FText> Tooltip, TAttribute<bool> Enabled, FOnContextToggled OnToggled)
{
	return SNew(SHorizontalBox)

		// Enabled: same look as the attached-context chips
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SBorder)
			.BorderImage(&ClaudeComposerStyle::ChipBrush())
			.Padding(FMargin(8.0f, 2.0f, 2.0f, 2.0f))
			.ToolTipText(Tooltip)
			.Visibility_Lambda([Enabled]() { return Enabled.Get() ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Label)
					.TextStyle(FAppStyle::Get(), "SmallText")
					.ColorAndOpacity(FSlateColor(FClaudeTheme::TextPrimary()))
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ContentPadding(FMargin(4.0f, 0.0f))
					.IsFocusable(false)
					.ToolTipText(FText::Format(LOCTEXT("DisableStandingContextTip", "Não enviar \"{0}\" nas próximas mensagens"), Label))
					.OnClicked_Lambda([OnToggled]()
					{
						OnToggled.ExecuteIfBound(false);
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(LOCTEXT("RemoveContext", "×"))
						.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
					]
				]
			]
		]

		// Disabled: dim button to switch it back on
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(8.0f, 2.0f))
			.IsFocusable(false)
			.Visibility_Lambda([Enabled]() { return Enabled.Get() ? EVisibility::Collapsed : EVisibility::Visible; })
			.ToolTipText(FText::Format(LOCTEXT("EnableStandingContextTip", "Voltar a enviar \"{0}\" com as mensagens"), Label))
			.OnClicked_Lambda([OnToggled]()
			{
				OnToggled.ExecuteIfBound(true);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("EnableStandingContext", "+ {0}"), Label))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
			]
		];
}

void SClaudeInputArea::AttachBlueprint(UBlueprint* Blueprint)
{
	if (Blueprint)
	{
		AddContextItem({ FOpenBlueprintContext::MakeContextKey(Blueprint), TEXT("Blueprint: ") + Blueprint->GetName(), FOpenBlueprintContext::Describe(Blueprint) });
	}
}

bool SClaudeInputArea::AttachOpenBlueprint()
{
	UBlueprint* Blueprint = FOpenBlueprintContext::FindActiveBlueprint();
	if (!Blueprint)
	{
		ShowComposerNotification(LOCTEXT("NoOpenBlueprint", "Nenhum Blueprint aberto. Abra um Blueprint no editor e tente de novo."));
		return false;
	}
	AttachBlueprint(Blueprint);
	SetFocusToInputBox();
	return true;
}

EActiveTimerReturnType SClaudeInputArea::PollOpenBlueprint(double InCurrentTime, float InDeltaTime)
{
	UBlueprint* Active = FOpenBlueprintContext::FindActiveBlueprint();
	if (Active != SuggestedBlueprint.Get())
	{
		SuggestedBlueprint = Active;
		RebuildContextChips();
	}
	return EActiveTimerReturnType::Continue;
}

FReply SClaudeInputArea::HandleUseSelectionClicked()
{
	UseSelection();
	return FReply::Handled();
}

FReply SClaudeInputArea::HandleAttachLogClicked()
{
	AttachRecentLog();
	return FReply::Handled();
}

void SClaudeInputArea::UseSelection()
{
	const FEditorSelectionSnapshot Snapshot = FEditorSelectionContext::Capture();
	if (Snapshot.IsEmpty())
	{
		ShowComposerNotification(LOCTEXT("NothingSelected", "Nada selecionado. Selecione atores no nível ou assets no Content Browser e clique de novo."));
	}
	else
	{
		AddContextItem({ TEXT("selection"), CLAUDE_TEXT("SelectionChip", "Seleção: {0}", Snapshot.Summary), Snapshot.PromptContext });
	}
	SetFocusToInputBox();
}

void SClaudeInputArea::AttachRecentLog()
{
	// Everything still in the capture buffer (the most recent problems since the editor started)
	const FLogErrorContext Log = FClaudeLogCapture::Get().BuildContext(0, CLAUDE_TEXT("LogOrigin", "erros recentes desta sessão do editor"));
	if (Log.IsEmpty())
	{
		ShowComposerNotification(LOCTEXT("NoLogErrors", "Nenhum erro ou warning no Output Log desde que o editor abriu."));
	}
	else
	{
		AddContextItem({ TEXT("log"), TEXT("Log: ") + Log.Summary, Log.PromptContext });
	}
	SetFocusToInputBox();
}

bool SClaudeInputArea::HasAttachedImages() const
{
	return AttachedImagePaths.Num() > 0;
}

int32 SClaudeInputArea::GetAttachedImageCount() const
{
	return AttachedImagePaths.Num();
}

TArray<FString> SClaudeInputArea::GetAttachedImagePaths() const
{
	return AttachedImagePaths;
}

void SClaudeInputArea::ClearAttachedImages()
{
	AttachedImagePaths.Empty();
	ThumbnailBrushes.Empty();
	RebuildImagePreviewStrip();
}

void SClaudeInputArea::RemoveAttachedImage(int32 Index)
{
	if (AttachedImagePaths.IsValidIndex(Index))
	{
		AttachedImagePaths.RemoveAt(Index);
		ThumbnailBrushes.RemoveAt(Index);
		RebuildImagePreviewStrip();
		OnImagesChangedDelegate.ExecuteIfBound(AttachedImagePaths);
	}
}

void SClaudeInputArea::SetFocusToInputBox()
{
	if (InputTextBox.IsValid())
	{
		FSlateApplication::Get().SetUserFocus(0, InputTextBox.ToSharedRef(), EFocusCause::SetDirectly);
	}
}

void SClaudeInputArea::AddToHistory(const FString& Prompt)
{
	if (Prompt.IsEmpty())
	{
		return;
	}
	// Skip consecutive duplicates so repeated sends don't flood the history
	if (PromptHistory.Num() == 0 || PromptHistory.Last() != Prompt)
	{
		PromptHistory.Add(Prompt);
		if (PromptHistory.Num() > 50)
		{
			PromptHistory.RemoveAt(0);
		}
	}
	HistoryIndex = INDEX_NONE;
	HistoryDraft.Empty();
}

/** Outliner drags wrap the actor op inside a composite op; direct actor drags don't */
static TSharedPtr<FActorDragDropOp> GetActorDragDropOp(TSharedPtr<FDragDropOperation> Operation)
{
	if (!Operation.IsValid())
	{
		return nullptr;
	}
	if (Operation->IsOfType<FActorDragDropOp>())
	{
		return StaticCastSharedPtr<FActorDragDropOp>(Operation);
	}
	if (Operation->IsOfType<FCompositeDragDropOp>())
	{
		return StaticCastSharedPtr<FCompositeDragDropOp>(Operation)->GetSubOp<FActorDragDropOp>();
	}
	return nullptr;
}

static bool IsAttachableImageFile(const FString& FilePath)
{
	const FString Extension = FPaths::GetExtension(FilePath).ToLower();
	return Extension == TEXT("png") || Extension == TEXT("jpg") || Extension == TEXT("jpeg") || Extension == TEXT("bmp");
}

bool SClaudeInputArea::IsSupportedDragDrop(TSharedPtr<FDragDropOperation> Operation)
{
	if (!Operation.IsValid())
	{
		return false;
	}
	if (Operation->IsOfType<FExternalDragOperation>())
	{
		return StaticCastSharedPtr<FExternalDragOperation>(Operation)->HasFiles();
	}
	if (Operation->IsOfType<FAssetDragDropOp>())
	{
		return true;
	}
	const TSharedPtr<FActorDragDropOp> ActorOp = GetActorDragDropOp(Operation);
	return ActorOp.IsValid() && ActorOp->Actors.Num() > 0;
}

void SClaudeInputArea::OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	TSharedPtr<FDragDropOperation> Operation = DragDropEvent.GetOperation();
	bIsDragHovering = IsSupportedDragDrop(Operation);

	// Editor drags show a hover message; external (Explorer) drags draw their own cursor
	if (bIsDragHovering && Operation->IsOfType<FDecoratedDragDropOp>())
	{
		const FText Message = Operation->IsOfType<FAssetDragDropOp>()
			? LOCTEXT("DropAssetsHint", "Inserir referência dos assets no chat")
			: LOCTEXT("DropActorsHint", "Inserir referência dos atores no chat");
		StaticCastSharedPtr<FDecoratedDragDropOp>(Operation)->SetToolTip(Message, FAppStyle::GetBrush("Graph.ConnectorFeedback.OK"));
	}
}

void SClaudeInputArea::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	bIsDragHovering = false;

	TSharedPtr<FDragDropOperation> Operation = DragDropEvent.GetOperation();
	if (Operation.IsValid() && Operation->IsOfType<FDecoratedDragDropOp>())
	{
		StaticCastSharedPtr<FDecoratedDragDropOp>(Operation)->ResetToDefaultToolTip();
	}
}

FReply SClaudeInputArea::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	return IsSupportedDragDrop(DragDropEvent.GetOperation()) ? FReply::Handled() : FReply::Unhandled();
}

FReply SClaudeInputArea::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	bIsDragHovering = false;

	TSharedPtr<FDragDropOperation> Operation = DragDropEvent.GetOperation();
	if (!IsSupportedDragDrop(Operation))
	{
		return FReply::Unhandled();
	}

	TArray<FString> References;

	if (Operation->IsOfType<FExternalDragOperation>())
	{
		bool bCanAttachImages = true;
		for (const FString& File : StaticCastSharedPtr<FExternalDragOperation>(Operation)->GetFiles())
		{
			if (IsAttachableImageFile(File))
			{
				// Stop attaching after the first failure (limit reached, too large) so the notification shows once
				bCanAttachImages = bCanAttachImages && AttachImageFromFile(File);
			}
			else
			{
				// Source files, logs, etc.: Claude Code can read them from the path
				References.Add(FString::Printf(TEXT("\"%s\""), *FPaths::ConvertRelativePathToFull(File)));
			}
		}
	}
	else if (Operation->IsOfType<FAssetDragDropOp>())
	{
		TSharedPtr<FAssetDragDropOp> AssetOp = StaticCastSharedPtr<FAssetDragDropOp>(Operation);
		for (const FAssetData& Asset : AssetOp->GetAssets())
		{
			References.Add(FComposerMentions::MakeAssetReference(Asset));
		}
		for (const FString& FolderPath : AssetOp->GetAssetPaths())
		{
			References.Add(CLAUDE_TEXT("FolderReference", "Pasta {0}", FolderPath));
		}
		AssetOp->ResetToDefaultToolTip();
	}
	else if (TSharedPtr<FActorDragDropOp> ActorOp = GetActorDragDropOp(Operation))
	{
		for (const TWeakObjectPtr<AActor>& WeakActor : ActorOp->Actors)
		{
			if (const AActor* Actor = WeakActor.Get())
			{
				References.Add(FComposerMentions::MakeActorReference(*Actor));
			}
		}
		if (Operation->IsOfType<FDecoratedDragDropOp>())
		{
			StaticCastSharedPtr<FDecoratedDragDropOp>(Operation)->ResetToDefaultToolTip();
		}
	}

	InsertReferences(References);
	SetFocusToInputBox();
	return FReply::Handled();
}

void SClaudeInputArea::InsertReferences(const TArray<FString>& References)
{
	if (References.Num() == 0 || !InputTextBox.IsValid())
	{
		return;
	}

	FString Text = FString::Join(References, TEXT("\n"));
	if (References.Num() > 1)
	{
		Text += TEXT("\n");
	}
	// Keep the reference from gluing onto the word before it
	if (!CurrentInputText.IsEmpty() && !FChar::IsWhitespace(CurrentInputText[CurrentInputText.Len() - 1]))
	{
		Text = (References.Num() > 1 ? TEXT("\n") : TEXT(" ")) + Text;
	}
	InputTextBox->InsertTextAtCursor(Text);
}

void SClaudeInputArea::NavigateHistory(int32 Direction)
{
	if (PromptHistory.Num() == 0)
	{
		return;
	}

	int32 NewIndex;
	if (HistoryIndex == INDEX_NONE)
	{
		if (Direction > 0)
		{
			return;
		}
		HistoryDraft = CurrentInputText;
		NewIndex = PromptHistory.Num() - 1;
	}
	else
	{
		NewIndex = HistoryIndex + Direction;
	}

	FString NewText;
	if (NewIndex >= PromptHistory.Num())
	{
		// Walked past the newest entry: back to the draft
		HistoryIndex = INDEX_NONE;
		NewText = HistoryDraft;
	}
	else
	{
		HistoryIndex = FMath::Max(0, NewIndex);
		NewText = PromptHistory[HistoryIndex];
	}

	TGuardValue<bool> Guard(bApplyingHistory, true);
	SetText(NewText);
	OnTextChangedDelegate.ExecuteIfBound(CurrentInputText);
}

FReply SClaudeInputArea::HandleInputKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();

	// While the command list is open: arrows pick, Enter runs (or completes /modelo, /esforço), Tab completes
	if (IsCommandListOpen())
	{
		if (Key == EKeys::Up || Key == EKeys::Down)
		{
			MoveCommandSelection(Key == EKeys::Up ? -1 : 1);
			return FReply::Handled();
		}
		if (Key == EKeys::Enter || Key == EKeys::Tab)
		{
			TArray<TSharedPtr<FComposerCommandSuggestion>> Selected = CommandList->GetSelectedItems();
			AcceptCommand(Selected.Num() > 0 ? Selected[0] : nullptr, Key == EKeys::Enter);
			return FReply::Handled();
		}
		if (Key == EKeys::Escape)
		{
			CloseCommandList();
			return FReply::Handled();
		}
	}

	// While the mention list is open the arrows, Enter/Tab and Esc drive the list
	if (IsMentionOpen())
	{
		if (Key == EKeys::Up || Key == EKeys::Down)
		{
			MoveMentionSelection(Key == EKeys::Up ? -1 : 1);
			return FReply::Handled();
		}
		if (Key == EKeys::Enter || Key == EKeys::Tab)
		{
			TArray<TSharedPtr<FComposerMention>> Selected = MentionList->GetSelectedItems();
			AcceptMention(Selected.Num() > 0 ? Selected[0] : nullptr);
			return FReply::Handled();
		}
		if (Key == EKeys::Escape)
		{
			CloseMention();
			return FReply::Handled();
		}
	}

	if (Key == EKeys::Escape && bIsWaiting.Get())
	{
		OnCancel.ExecuteIfBound();
		return FReply::Handled();
	}

	if (KeyEvent.GetModifierKeys().AnyModifiersDown())
	{
		return FReply::Unhandled();
	}

	// Only hijack the arrows when the box is empty or already showing a history entry,
	// so normal caret movement in a multi-line draft keeps working
	if (Key == EKeys::Up && (CurrentInputText.IsEmpty() || HistoryIndex != INDEX_NONE))
	{
		NavigateHistory(-1);
		return FReply::Handled();
	}
	if (Key == EKeys::Down && HistoryIndex != INDEX_NONE)
	{
		NavigateHistory(1);
		return FReply::Handled();
	}

	return FReply::Unhandled();
}

void SClaudeInputArea::HandleTextChanged(const FText& NewText)
{
	CurrentInputText = NewText.ToString();
	LastTextChangeTime = FPlatformTime::Seconds();
	if (!bApplyingHistory)
	{
		// User edited the text: stop treating the box as a history entry
		HistoryIndex = INDEX_NONE;
	}
	if (!bApplyingHistory && !bApplyingMention && !bApplyingCommand)
	{
		UpdateMention();
		UpdateCommandList();
	}
	OnTextChangedDelegate.ExecuteIfBound(CurrentInputText);
}

TArray<FString> SClaudeInputArea::GetInputLines() const
{
	TArray<FString> Lines;
	CurrentInputText.Replace(TEXT("\r"), TEXT("")).ParseIntoArray(Lines, TEXT("\n"), false);
	if (Lines.Num() == 0)
	{
		Lines.Add(FString());
	}
	return Lines;
}

bool SClaudeInputArea::IsMentionOpen() const
{
	return bMentionActive && MentionMenu.IsValid() && MentionMenu->IsOpen();
}

void SClaudeInputArea::UpdateMention()
{
	if (!InputTextBox.IsValid() || !MentionMenu.IsValid())
	{
		return;
	}

	// Find "@query" right before the caret: '@' at the start of a word, no spaces after it
	const FTextLocation Cursor = InputTextBox->GetCursorLocation();
	const TArray<FString> Lines = GetInputLines();
	if (!Lines.IsValidIndex(Cursor.GetLineIndex()))
	{
		CloseMention();
		return;
	}
	const FString& Line = Lines[Cursor.GetLineIndex()];
	const int32 CaretColumn = FMath::Clamp(Cursor.GetOffset(), 0, Line.Len());

	int32 AtColumn = CaretColumn - 1;
	while (AtColumn >= 0 && Line[AtColumn] != TEXT('@') && !FChar::IsWhitespace(Line[AtColumn]))
	{
		--AtColumn;
	}
	const bool bIsMention = AtColumn >= 0 && Line[AtColumn] == TEXT('@')
		&& (AtColumn == 0 || FChar::IsWhitespace(Line[AtColumn - 1]))   // not an e-mail address
		&& CaretColumn - AtColumn <= 64;
	if (!bIsMention)
	{
		CloseMention();
		return;
	}

	if (!bMentionActive)
	{
		bMentionActive = true;
		MentionSource.Begin();
	}
	MentionLine = Cursor.GetLineIndex();
	MentionAtColumn = AtColumn;
	MentionCaretColumn = CaretColumn;

	const FString Query = Line.Mid(AtColumn + 1, CaretColumn - AtColumn - 1);
	MentionItems = MentionSource.Find(Query);
	if (MentionItems.Num() == 0)
	{
		// Placeholder row; it has no reference, so picking it does nothing
		TSharedPtr<FComposerMention> Empty = MakeShared<FComposerMention>();
		Empty->Label = Query.Len() < 2
			? LOCTEXT("MentionTypeMore", "Continue digitando para buscar assets...").ToString()
			: FText::Format(LOCTEXT("MentionNoResults", "Nada encontrado para \"{0}\""), FText::FromString(Query)).ToString();
		MentionItems.Add(Empty);
	}

	MentionList->RequestListRefresh();
	MentionList->SetSelection(MentionItems[0]);
	MentionList->RequestScrollIntoView(MentionItems[0]);
	if (!MentionMenu->IsOpen())
	{
		// Keep keyboard focus in the text box so typing keeps filtering
		MentionMenu->SetIsOpen(true, false);
	}
}

void SClaudeInputArea::MoveMentionSelection(int32 Direction)
{
	if (MentionItems.Num() == 0)
	{
		return;
	}
	TArray<TSharedPtr<FComposerMention>> Selected = MentionList->GetSelectedItems();
	const int32 Current = Selected.Num() > 0 ? MentionItems.IndexOfByKey(Selected[0]) : 0;
	const int32 Next = (Current + Direction + MentionItems.Num()) % MentionItems.Num();
	MentionList->SetSelection(MentionItems[Next]);
	MentionList->RequestScrollIntoView(MentionItems[Next]);
}

void SClaudeInputArea::AcceptMention(TSharedPtr<FComposerMention> Mention)
{
	if (!Mention.IsValid() || Mention->Reference.IsEmpty() || !bMentionActive)
	{
		return;
	}

	TArray<FString> Lines = GetInputLines();
	if (!Lines.IsValidIndex(MentionLine) || MentionCaretColumn > Lines[MentionLine].Len())
	{
		CloseMention();
		return;
	}

	FString& Line = Lines[MentionLine];
	const FString Before = Line.Left(MentionAtColumn);
	const FString After = Line.Mid(MentionCaretColumn);
	const FString Inserted = Mention->Reference + ((After.IsEmpty() || !FChar::IsWhitespace(After[0])) ? TEXT(" ") : TEXT(""));
	Line = Before + Inserted + After;

	CloseMention();
	{
		TGuardValue<bool> Guard(bApplyingMention, true);
		SetText(FString::Join(Lines, TEXT("\n")));
	}
	InputTextBox->GoTo(FTextLocation(MentionLine, Before.Len() + Inserted.Len()));
	OnTextChangedDelegate.ExecuteIfBound(CurrentInputText);
	SetFocusToInputBox();
}

void SClaudeInputArea::CloseMention()
{
	const bool bWasActive = bMentionActive;
	bMentionActive = false;
	if (MentionMenu.IsValid() && MentionMenu->IsOpen())
	{
		MentionMenu->SetIsOpen(false);
	}
	if (bWasActive)
	{
		MentionSource.End();
	}
	MentionItems.Reset();
}

TSharedRef<ITableRow> SClaudeInputArea::GenerateMentionRow(TSharedPtr<FComposerMention> Mention, const TSharedRef<STableViewBase>& OwnerTable)
{
	FText KindText;
	FLinearColor KindColor = FClaudeTheme::TagNeutral();
	if (!Mention->Reference.IsEmpty())
	{
		switch (Mention->Kind)
		{
		case FComposerMention::EKind::OpenAsset:
			KindText = LOCTEXT("MentionKindOpen", "Aberto");
			KindColor = ClaudeComposerStyle::Accent;
			break;
		case FComposerMention::EKind::Actor:
			KindText = LOCTEXT("MentionKindActor", "Ator");
			KindColor = FClaudeTheme::TagBlue();
			break;
		default:
			KindText = LOCTEXT("MentionKindAsset", "Asset");
			KindColor = FClaudeTheme::TagGreen();
			break;
		}
	}

	return SNew(STableRow<TSharedPtr<FComposerMention>>, OwnerTable)
		.Padding(FMargin(6.0f, 3.0f))
		.ToolTipText(FText::FromString(Mention->Reference))
		[
			MakePopupRowContent(KindText, KindColor, Mention->Label, Mention->Detail, Mention->Reference.IsEmpty())
		];
}

TSharedRef<SWidget> SClaudeInputArea::MakePopupRowContent(const FText& TagText, const FLinearColor& TagColor, const FString& Label, const FString& Detail, bool bDimmed)
{
	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 8.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(52.0f)
			[
				SNew(STextBlock)
				.Text(TagText)
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(TagColor))
			]
		]

		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.ColorAndOpacity(bDimmed ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground())
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Detail))
				.Visibility(Detail.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
}

bool SClaudeInputArea::IsCommandListOpen() const
{
	return CommandMenu.IsValid() && CommandMenu->IsOpen() && CommandItems.Num() > 0;
}

void SClaudeInputArea::UpdateCommandList()
{
	if (!CommandMenu.IsValid() || !CommandList.IsValid())
	{
		return;
	}

	CommandItems = FComposerCommands::Suggest(CurrentInputText);
	if (CommandItems.Num() == 0)
	{
		// Not a command (or e.g. "/Game/..."): the text is sent to Claude as usual
		CloseCommandList();
		return;
	}

	CommandList->RequestListRefresh();
	CommandList->SetSelection(CommandItems[0]);
	CommandList->RequestScrollIntoView(CommandItems[0]);
	if (!CommandMenu->IsOpen())
	{
		// Keep keyboard focus in the text box so typing keeps filtering
		CommandMenu->SetIsOpen(true, false);
	}
}

void SClaudeInputArea::MoveCommandSelection(int32 Direction)
{
	if (CommandItems.Num() == 0)
	{
		return;
	}
	TArray<TSharedPtr<FComposerCommandSuggestion>> Selected = CommandList->GetSelectedItems();
	const int32 Current = Selected.Num() > 0 ? CommandItems.IndexOfByKey(Selected[0]) : 0;
	const int32 Next = (Current + Direction + CommandItems.Num()) % CommandItems.Num();
	CommandList->SetSelection(CommandItems[Next]);
	CommandList->RequestScrollIntoView(CommandItems[Next]);
}

void SClaudeInputArea::AcceptCommand(TSharedPtr<FComposerCommandSuggestion> Suggestion, bool bRun)
{
	if (!Suggestion.IsValid())
	{
		return;
	}

	const bool bRunNow = bRun && !Suggestion->RunText.IsEmpty();
	CloseCommandList();
	{
		TGuardValue<bool> Guard(bApplyingCommand, true);
		SetTextAndMoveCaretToEnd(bRunNow ? Suggestion->RunText : Suggestion->Completion);
	}
	OnTextChangedDelegate.ExecuteIfBound(CurrentInputText);
	SetFocusToInputBox();

	if (bRunNow)
	{
		// The chat panel recognizes the command in its send handler
		OnSend.ExecuteIfBound();
	}
	else
	{
		// "/modelo " now lists the models
		UpdateCommandList();
	}
}

void SClaudeInputArea::CloseCommandList()
{
	if (CommandMenu.IsValid() && CommandMenu->IsOpen())
	{
		CommandMenu->SetIsOpen(false);
	}
	CommandItems.Reset();
}

TSharedRef<ITableRow> SClaudeInputArea::GenerateCommandRow(TSharedPtr<FComposerCommandSuggestion> Suggestion, const TSharedRef<STableViewBase>& OwnerTable)
{
	const FText TagText = Suggestion->bIsChoice ? LOCTEXT("CommandTagChoice", "Opção") : LOCTEXT("CommandTag", "Comando");
	const FLinearColor TagColor = Suggestion->bIsChoice
		? FClaudeTheme::TagBlue()
		: ClaudeComposerStyle::Accent;

	return SNew(STableRow<TSharedPtr<FComposerCommandSuggestion>>, OwnerTable)
		.Padding(FMargin(6.0f, 3.0f))
		[
			MakePopupRowContent(TagText, TagColor, Suggestion->Label, Suggestion->Detail, false)
		];
}

void SClaudeInputArea::SetTextAndMoveCaretToEnd(const FString& NewText)
{
	SetText(NewText);
	if (InputTextBox.IsValid())
	{
		const TArray<FString> Lines = GetInputLines();
		InputTextBox->GoTo(FTextLocation(Lines.Num() - 1, Lines.Last().Len()));
	}
}

void SClaudeInputArea::HandleTextCommitted(const FText& NewText, ETextCommit::Type CommitType)
{
	// Send message when Enter is pressed (OnEnter commit type)
	// Shift+Enter creates newline and doesn't trigger OnEnter
	// IME composition confirmation also triggers OnEnter, but it happens immediately after
	// text change (within ~50ms). Normal typing has a longer gap between text change and Enter.
	// We detect IME composition by checking if text changed very recently.
	if (CommitType == ETextCommit::OnEnter)
	{
		FComposerCommandInvocation Command;
		const double CurrentTime = FPlatformTime::Seconds();
		const double TimeSinceLastChange = CurrentTime - LastTextChangeTime;

		// If text changed within 100ms, likely IME composition confirmation - don't send
		if (TimeSinceLastChange < 0.1)
		{
			// IME composition confirmation - reset timestamp and don't send
			LastTextChangeTime = 0.0;
		}
		else if (!CurrentInputText.IsEmpty() && (!bIsWaiting.Get() || FComposerCommands::Parse(CurrentInputText, Command)))
		{
			// Normal Enter press - send the message
			OnSend.ExecuteIfBound();
		}
	}
}

FReply SClaudeInputArea::HandlePasteClicked()
{
	// Try image paste first
	if (TryPasteImageFromClipboard())
	{
		return FReply::Handled();
	}

	// Simple text paste - use InsertTextAtCursor
	FString ClipboardText;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardText);
	if (!ClipboardText.IsEmpty() && InputTextBox.IsValid())
	{
		InputTextBox->InsertTextAtCursor(ClipboardText);
	}

	return FReply::Handled();
}

FReply SClaudeInputArea::HandleSendCancelClicked()
{
	if (bIsWaiting.Get())
	{
		OnCancel.ExecuteIfBound();
	}
	else
	{
		OnSend.ExecuteIfBound();
	}

	// Since button is not focusable, focus stays on text box - no need to restore
	return FReply::Handled();
}

bool SClaudeInputArea::TryPasteImageFromClipboard()
{
	using namespace UnrealClaudeConstants::ClipboardImage;

	if (!FClipboardImageUtils::ClipboardHasImage())
	{
		return false;
	}

	// Reject if at max image count
	if (AttachedImagePaths.Num() >= MaxImagesPerMessage)
	{
		UE_LOG(LogUnrealClaude, Log, TEXT("Image paste rejected: already at max (%d images)"), MaxImagesPerMessage);
		return false;
	}

	// Clean up old screenshots before saving a new one
	FString ScreenshotDir = FClipboardImageUtils::GetScreenshotDirectory();
	FClipboardImageUtils::CleanupOldScreenshots(
		ScreenshotDir,
		UnrealClaudeConstants::ClipboardImage::MaxScreenshotAgeSeconds);

	FString SavedPath;
	if (!FClipboardImageUtils::SaveClipboardImageToFile(SavedPath, ScreenshotDir))
	{
		return false;
	}

	AddAttachedImage(SavedPath);
	return true;
}

TSharedRef<SWidget> SClaudeInputArea::MakeFooterButton(const FText& Label, const FText& Tooltip, FOnClicked OnClicked)
{
	return SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(6.0f, 2.0f))
		.OnClicked(OnClicked)
		.ToolTipText(Tooltip)
		.IsFocusable(false)
		[
			SNew(STextBlock)
			.Text(Label)
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
		];
}

static void ShowComposerNotification(const FText& Message)
{
	FNotificationInfo Info(Message);
	Info.ExpireDuration = 5.0f;
	Info.bUseSuccessFailIcons = true;
	FSlateNotificationManager::Get().AddNotification(Info);
}

FReply SClaudeInputArea::HandleAttachImageClicked()
{
	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (!DesktopPlatform)
	{
		return FReply::Handled();
	}

	TArray<FString> SelectedFiles;
	const void* ParentWindow = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(AsShared());
	const bool bPicked = DesktopPlatform->OpenFileDialog(
		ParentWindow,
		LOCTEXT("AttachImageDialogTitle", "Anexar imagem").ToString(),
		LastImageDirectory.IsEmpty() ? FPaths::ProjectDir() : LastImageDirectory,
		FString(),
		CLAUDE_TEXT("ImageFileFilter", "Imagens") + TEXT(" (*.png;*.jpg;*.jpeg;*.bmp)|*.png;*.jpg;*.jpeg;*.bmp"),
		EFileDialogFlags::Multiple,
		SelectedFiles);

	if (bPicked)
	{
		for (const FString& File : SelectedFiles)
		{
			LastImageDirectory = FPaths::GetPath(File);
			if (!AttachImageFromFile(File))
			{
				break;  // Stop at the first failure (limit reached, unsupported, too large)
			}
		}
	}

	SetFocusToInputBox();
	return FReply::Handled();
}

bool SClaudeInputArea::AttachImageFromFile(const FString& SourcePath)
{
	using namespace UnrealClaudeConstants::ClipboardImage;

	if (AttachedImagePaths.Num() >= MaxImagesPerMessage)
	{
		ShowComposerNotification(FText::Format(LOCTEXT("TooManyImages", "Limite de {0} imagens por mensagem."), FText::AsNumber(MaxImagesPerMessage)));
		return false;
	}

	TArray<uint8> FileData;
	if (!FFileHelper::LoadFileToArray(FileData, *SourcePath))
	{
		ShowComposerNotification(FText::Format(LOCTEXT("ImageReadFailed", "Não foi possível ler {0}"), FText::FromString(FPaths::GetCleanFilename(SourcePath))));
		return false;
	}

	// The send pipeline only accepts PNGs from the screenshots folder, so everything is normalized to PNG there
	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const EImageFormat Format = ImageWrapperModule.DetectImageFormat(FileData.GetData(), FileData.Num());

	TArray<uint8> PngData;
	if (Format == EImageFormat::PNG)
	{
		PngData = MoveTemp(FileData);
	}
	else if (Format == EImageFormat::JPEG || Format == EImageFormat::BMP)
	{
		TSharedPtr<IImageWrapper> Reader = ImageWrapperModule.CreateImageWrapper(Format);
		TSharedPtr<IImageWrapper> Writer = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
		TArray<uint8> RawData;
		if (Reader.IsValid() && Writer.IsValid()
			&& Reader->SetCompressed(FileData.GetData(), FileData.Num())
			&& Reader->GetRaw(ERGBFormat::BGRA, 8, RawData)
			&& Writer->SetRaw(RawData.GetData(), RawData.Num(), Reader->GetWidth(), Reader->GetHeight(), ERGBFormat::BGRA, 8))
		{
			const TArray64<uint8> Compressed = Writer->GetCompressed();
			PngData.Append(Compressed.GetData(), static_cast<int32>(Compressed.Num()));
		}
	}

	if (PngData.Num() == 0)
	{
		ShowComposerNotification(LOCTEXT("ImageUnsupported", "Formato de imagem não suportado. Use PNG, JPG ou BMP."));
		return false;
	}

	if (PngData.Num() > MaxImageFileSize)
	{
		ShowComposerNotification(FText::Format(LOCTEXT("ImageTooLarge", "{0} é grande demais (máximo {1} MB). Reduza a resolução e tente de novo."),
			FText::FromString(FPaths::GetCleanFilename(SourcePath)), FText::AsNumber(MaxImageFileSize / (1024 * 1024))));
		return false;
	}

	const FString ScreenshotDir = FClipboardImageUtils::GetScreenshotDirectory();
	FClipboardImageUtils::CleanupOldScreenshots(ScreenshotDir, MaxScreenshotAgeSeconds);
	const FString SavedPath = FPaths::Combine(ScreenshotDir,
		FString::Printf(TEXT("attached_%s.png"), *FGuid::NewGuid().ToString(EGuidFormats::Digits)));

	if (!FFileHelper::SaveArrayToFile(PngData, *SavedPath))
	{
		ShowComposerNotification(LOCTEXT("ImageSaveFailed", "Não foi possível preparar a imagem para envio."));
		return false;
	}

	AddAttachedImage(SavedPath);

	UE_LOG(LogUnrealClaude, Log, TEXT("Attached image from disk: %s -> %s (%d bytes)"), *SourcePath, *SavedPath, PngData.Num());
	return true;
}

bool SClaudeInputArea::AttachViewportCapture()
{
	using namespace UnrealClaudeConstants::ClipboardImage;

	if (AttachedImagePaths.Num() >= MaxImagesPerMessage)
	{
		ShowComposerNotification(FText::Format(LOCTEXT("TooManyImages", "Limite de {0} imagens por mensagem."), FText::AsNumber(MaxImagesPerMessage)));
		return false;
	}

	const FString ScreenshotDir = FClipboardImageUtils::GetScreenshotDirectory();
	FClipboardImageUtils::CleanupOldScreenshots(ScreenshotDir, MaxScreenshotAgeSeconds);

	FString SavedPath, Error;
	if (!FClipboardImageUtils::CaptureViewportToFile(SavedPath, ScreenshotDir, Error))
	{
		ShowComposerNotification(FText::FromString(Error));
		return false;
	}

	AddAttachedImage(SavedPath);
	SetFocusToInputBox();
	return true;
}

void SClaudeInputArea::RestoreAttachments(const TArray<FString>& ImagePaths, const TArray<FComposerContextItem>& Items)
{
	for (const FString& Path : ImagePaths)
	{
		if (AttachedImagePaths.Num() < UnrealClaudeConstants::ClipboardImage::MaxImagesPerMessage
			&& !AttachedImagePaths.Contains(Path) && FPaths::FileExists(Path))
		{
			AddAttachedImage(Path);
		}
	}
	for (const FComposerContextItem& Item : Items)
	{
		AddContextItem(Item);
	}
}

void SClaudeInputArea::AddAttachedImage(const FString& SavedPath)
{
	AttachedImagePaths.Add(SavedPath);
	ThumbnailBrushes.Add(CreateThumbnailBrush(SavedPath));
	RebuildImagePreviewStrip();
	OnImagesChangedDelegate.ExecuteIfBound(AttachedImagePaths);
}

FReply SClaudeInputArea::HandleRemoveImageClicked(int32 Index)
{
	RemoveAttachedImage(Index);
	return FReply::Handled();
}

void SClaudeInputArea::RebuildImagePreviewStrip()
{
	using namespace UnrealClaudeConstants::ClipboardImage;

	if (!ImagePreviewStrip.IsValid())
	{
		return;
	}

	ImagePreviewStrip->ClearChildren();

	if (AttachedImagePaths.Num() == 0)
	{
		ImagePreviewStrip->SetVisibility(EVisibility::Collapsed);
		return;
	}

	ImagePreviewStrip->SetVisibility(EVisibility::Visible);

	// Add a thumbnail slot for each attached image
	for (int32 i = 0; i < AttachedImagePaths.Num(); ++i)
	{
		const FString& ImagePath = AttachedImagePaths[i];
		FString FileName = FPaths::GetCleanFilename(ImagePath);

		ImagePreviewStrip->AddSlot()
		.AutoWidth()
		.Padding(i > 0 ? ThumbnailSpacing : 0.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(ThumbnailSize)
			.HeightOverride(ThumbnailSize)
			.ToolTipText(FText::FromString(FileName))
			[
				SNew(SOverlay)

				// Layer 0: thumbnail image
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
					.HAlign(HAlign_Fill)
					.VAlign(VAlign_Fill)
					[
						SNew(SImage)
						.Image(ThumbnailBrushes.IsValidIndex(i) && ThumbnailBrushes[i].IsValid()
							? ThumbnailBrushes[i].Get() : nullptr)
					]
				]

				// Layer 1: remove button (top-right)
				+ SOverlay::Slot()
				.HAlign(HAlign_Right)
				.VAlign(VAlign_Top)
				[
					SNew(SButton)
					.Text(LOCTEXT("RemoveImageX", "X"))
					.OnClicked_Lambda([this, Index = i]()
					{
						return HandleRemoveImageClicked(Index);
					})
					.ToolTipText(LOCTEXT("RemoveImageTip", "Remover esta imagem"))
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.IsFocusable(false)
				]
			]
		];
	}

	// Add count label after thumbnails
	ImagePreviewStrip->AddSlot()
	.AutoWidth()
	.VAlign(VAlign_Center)
	.Padding(ThumbnailSpacing, 0.0f, 0.0f, 0.0f)
	[
		SNew(STextBlock)
		.Text(FText::Format(LOCTEXT("ImageCount", "{0}/{1}"),
			FText::AsNumber(AttachedImagePaths.Num()),
			FText::AsNumber(MaxImagesPerMessage)))
		.TextStyle(FAppStyle::Get(), "SmallText")
		.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
	];
}

TSharedPtr<FSlateDynamicImageBrush> SClaudeInputArea::CreateThumbnailBrush(const FString& FilePath) const
{
	// Load PNG file from disk
	TArray<uint8> PngData;
	if (!FFileHelper::LoadFileToArray(PngData, *FilePath))
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("Failed to load image for thumbnail: %s"), *FilePath);
		return nullptr;
	}

	// Decompress PNG to raw pixels
	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);

	if (!ImageWrapper.IsValid())
	{
		return nullptr;
	}

	if (!ImageWrapper->SetCompressed(PngData.GetData(), PngData.Num()))
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("Failed to decompress PNG for thumbnail"));
		return nullptr;
	}

	TArray<uint8> RawData;
	if (!ImageWrapper->GetRaw(ERGBFormat::BGRA, 8, RawData))
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("Failed to get raw pixel data for thumbnail"));
		return nullptr;
	}

	const int32 Width = ImageWrapper->GetWidth();
	const int32 Height = ImageWrapper->GetHeight();

	if (Width <= 0 || Height <= 0)
	{
		return nullptr;
	}

	// Create a dynamic brush from the raw pixel data
	FName BrushName = FName(*FString::Printf(TEXT("ClipboardThumb_%s"), *FPaths::GetBaseFilename(FilePath)));
	TSharedPtr<FSlateDynamicImageBrush> Brush = FSlateDynamicImageBrush::CreateWithImageData(
		BrushName,
		FVector2D(Width, Height),
		TArray<uint8>(RawData));

	return Brush;
}

#undef LOCTEXT_NAMESPACE