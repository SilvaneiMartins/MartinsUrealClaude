// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeEditorWidget.h"
#include "ClaudeLanguage.h"
#include "ClaudeAuthManager.h"
#include "ClaudeCodeRunner.h"
#include "ClaudeSubsystem.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeConstants.h"
#include "UnrealClaudeSettings.h"
#include "ClaudeTheme.h"
#include "Styling/StyleColors.h"
#include "ProjectContext.h"
#include "MCP/UnrealClaudeMCPServer.h"
#include "MCP/MCPToolRegistry.h"
#include "Widgets/SClaudeToolbar.h"
#include "Widgets/SClaudeInputArea.h"
#include "EditorSelectionContext.h"
#include "ComposerCommands.h"
#include "ConversationTabs.h"
#include "ClaudeSessionManager.h"
#include "ClaudeReadOnlyMode.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "HAL/PlatformProcess.h"
#include "ClaudeUndoGroup.h"
#include "Widgets/SMarkdownWidget.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Misc/ConfigCacheIni.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Misc/MessageDialog.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace ClaudeChatStyle
{
	/** Rounded background for the user's own messages */
	const FSlateBrush* UserBubbleBrush()
	{
		static const FSlateRoundedBoxBrush Dark(FLinearColor::FromSRGBColor(FColor(46, 46, 54)), 12.0f);
		static const FSlateRoundedBoxBrush Light(FLinearColor::FromSRGBColor(FColor(228, 230, 238)), 12.0f);
		return FClaudeTheme::IsLight() ? &Light : &Dark;
	}

	/** Outlined pill used for the suggestion chips */
	const FButtonStyle& ChipButtonStyle()
	{
		// One style per theme variant; FClaudeTheme's colors read the variant being built
		auto Make = []()
		{
			FButtonStyle Result = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			const FLinearColor Outline = FClaudeTheme::Outline();
			Result.SetNormal(FSlateRoundedBoxBrush(FClaudeTheme::InputFill(), 12.0f, Outline, 1.0f))
				.SetHovered(FSlateRoundedBoxBrush(FClaudeTheme::InputFillHover(), 12.0f, FClaudeTheme::BrandAccent(), 1.0f))
				.SetPressed(FSlateRoundedBoxBrush(FClaudeTheme::InputFillPressed(), 12.0f, Outline, 1.0f))
				.SetNormalPadding(FMargin(10.0f, 4.0f))
				.SetPressedPadding(FMargin(10.0f, 5.0f, 10.0f, 3.0f));
			return Result;
		};
		static TOptional<FButtonStyle> Styles[2];
		const int32 Variant = FClaudeTheme::IsLight() ? 1 : 0;
		if (!Styles[Variant].IsSet())
		{
			Styles[Variant] = Make();
		}
		return Styles[Variant].GetValue();
	}
}

// ============================================================================
// SRightClickDragBox
// ============================================================================

void SRightClickDragBox::Construct(const FArguments& InArgs)
{
	TargetScrollBox = InArgs._ScrollBox;

	ChildSlot
	[
		InArgs._Content.Widget
	];
}

FReply SRightClickDragBox::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bIsDragging = true;
		DragStartMousePos = MouseEvent.GetScreenSpacePosition();

		if (TargetScrollBox.IsValid())
		{
			DragStartScrollOffset = TargetScrollBox->GetScrollOffset();
		}

		return FReply::Handled().CaptureMouse(SharedThis(this));
	}

	return FReply::Unhandled();
}

FReply SRightClickDragBox::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bIsDragging)
	{
		bIsDragging = false;
		return FReply::Handled().ReleaseMouseCapture();
	}

	return FReply::Unhandled();
}

FReply SRightClickDragBox::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bIsDragging && TargetScrollBox.IsValid())
	{
		FVector2D CurrentMousePos = MouseEvent.GetScreenSpacePosition();
		float DeltaY = DragStartMousePos.Y - CurrentMousePos.Y;

		// Apply delta to scroll offset (moving mouse up scrolls content down, moving down scrolls content up)
		float NewScrollOffset = DragStartScrollOffset + DeltaY;
		TargetScrollBox->SetScrollOffset(NewScrollOffset);

		return FReply::Handled();
	}

	return FReply::Unhandled();
}

TOptional<EMouseCursor::Type> SRightClickDragBox::GetCursor() const
{
	if (bIsDragging)
	{
		return EMouseCursor::GrabHandClosed;
	}
	return TOptional<EMouseCursor::Type>();
}

FReply SRightClickDragBox::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (TargetScrollBox.IsValid())
	{
		float CurrentOffset = TargetScrollBox->GetScrollOffset();
		float WheelDelta = MouseEvent.GetWheelDelta();
		float ScrollSpeed = 50.0f; // Pixels per wheel tick
		float NewOffset = CurrentOffset - (WheelDelta * ScrollSpeed);
		TargetScrollBox->SetScrollOffset(NewOffset);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

/** What "Editar" / "Regenerar" need to undo and repeat the last message */
struct FLastChatExchange
{
	/** MessageHistory index of the user bubble (the reply is the next entry) */
	int32 HistoryIndex = INDEX_NONE;

	/** What the user typed, plus the attachments it went with */
	FString TypedText;
	TArray<FString> ImagePaths;
	TArray<FComposerContextItem> ContextItems;

	/** Exactly what was sent, and what the bubble showed */
	FString Prompt;
	FString DisplayMessage;

	/** True once the reply was stored in the conversation history (only successful replies are) */
	bool bSaved = false;
};

namespace
{
	/** Small gray text button, same look as SCopyButton */
	TSharedRef<SWidget> MakeMessageActionButton(const FText& Label, const FText& Tooltip, TFunction<void()> OnClick)
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(4.0f, 1.0f))
			.IsFocusable(false)
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(Label)
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
			];
	}
}

// ============================================================================
// SChatMessage
// ============================================================================

void SChatMessage::Construct(const FArguments& InArgs)
{
	bool bIsUser = InArgs._IsUser;
	FString Message = InArgs._Message;
	bUseMarkdown = InArgs._bRenderMarkdown && !bIsUser;  // Only render Markdown for Claude messages
	bSelectionModeAttr = InArgs._bSelectionMode;

	FLinearColor TextColor = FClaudeTheme::TextPrimary();
	FLinearColor RoleLabelColor = bIsUser ? FClaudeTheme::UserAccent() : FClaudeTheme::AssistantAccent();

	FString RoleLabel = bIsUser ? CLAUDE_TEXT("RoleUser", "Você") : FString(TEXT("Claude"));
	const TSharedRef<SWidget> Actions = InArgs._Actions.IsValid() ? InArgs._Actions.ToSharedRef() : SNullWidget::NullWidget;

	// Claude messages render through SMarkdownWidget; user messages stay plain text
	TSharedPtr<SWidget> ContentWidget;
	if (bUseMarkdown)
	{
		SAssignNew(MarkdownWidget, SMarkdownWidget)
			.Text(Message)
			.bDarkTheme(true)
			.bSelectionMode_Lambda([this]() { return bSelectionModeAttr.Get(); });
		ContentWidget = MarkdownWidget;
	}
	else
	{
		ContentWidget = SNew(STextBlock)
			.Text(FText::FromString(Message))
			.TextStyle(FAppStyle::Get(), "NormalText")
			.ColorAndOpacity(FSlateColor(TextColor))
			.AutoWrapText(true);
	}

	if (bIsUser)
	{
		// User: rounded bubble aligned right, copy button underneath (chat-app style)
		ChildSlot
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(0.2f)
			[
				SNullWidget::NullWidget
			]

			+ SHorizontalBox::Slot()
			.FillWidth(0.8f)
			.HAlign(HAlign_Right)
			[
				SNew(SVerticalBox)

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				[
					SNew(SBorder)
					.BorderImage(ClaudeChatStyle::UserBubbleBrush())
					.Padding(FMargin(14.0f, 9.0f))
					[
						ContentWidget.ToSharedRef()
					]
				]

				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				.Padding(0.0f, 2.0f, 4.0f, 0.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						Actions
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SCopyButton)
						.OnGetText_Lambda([Message]() { return Message; })
					]
				]
			]
		];
		return;
	}

	// Claude: no bubble, content sits on the panel background like modern chat UIs
	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0, 0, 0, 4)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("✦ %s"), *RoleLabel)))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(RoleLabelColor))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				Actions
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SCopyButton)
				.OnGetText_Lambda([Message]() { return Message; })
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(2.0f, 0.0f, 8.0f, 0.0f)
		[
			ContentWidget.ToSharedRef()
		]
	];
}

// ============================================================================
// SCopyButton
// ============================================================================

void SCopyButton::Construct(const FArguments& InArgs)
{
	OnGetTextDelegate = InArgs._OnGetText;

	ChildSlot
	[
		SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(4.0f, 1.0f))
		.ToolTipText(InArgs._ToolTip.IsEmpty() ? LOCTEXT("CopyMessageTooltip", "Copiar esta mensagem para a área de transferência") : InArgs._ToolTip)
		.OnClicked(this, &SCopyButton::OnCopyClicked)
		[
			SAssignNew(Label, STextBlock)
			.Text(LOCTEXT("CopyMessage", "Copiar"))
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
		]
	];
}

FReply SCopyButton::OnCopyClicked()
{
	const FString TextToCopy = OnGetTextDelegate.IsBound() ? OnGetTextDelegate.Execute() : FString();
	FPlatformApplicationMisc::ClipboardCopy(*TextToCopy);

	if (Label.IsValid())
	{
		Label->SetText(LOCTEXT("CopiedMessage", "Copiado!"));
	}

	// Show the "Copied!" feedback for a short window. Re-clicking extends the deadline
	// rather than stacking timers.
	FeedbackDeadline = FSlateApplication::Get().GetCurrentTime() + 1.5;
	if (!bShowingFeedback)
	{
		bShowingFeedback = true;
		RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SCopyButton::TickFeedback));
	}

	return FReply::Handled();
}

EActiveTimerReturnType SCopyButton::TickFeedback(double InCurrentTime, float InDeltaTime)
{
	if (InCurrentTime < FeedbackDeadline)
	{
		return EActiveTimerReturnType::Continue;
	}

	if (Label.IsValid())
	{
		Label->SetText(LOCTEXT("CopyMessage", "Copiar"));
	}
	bShowingFeedback = false;
	return EActiveTimerReturnType::Stop;
}

// ============================================================================
// SClaudeEditorWidget
// ============================================================================

TWeakPtr<SClaudeEditorWidget> SClaudeEditorWidget::ActiveInstance;

void SClaudeEditorWidget::AskForHelp(const FString& ContextKey, const FString& Label, const FString& PromptContext, const FString& SuggestedPrompt)
{
	// Spawning the tab constructs the widget synchronously, so ActiveInstance is set right after
	FUnrealClaudeModule::OpenChatPanel();

	TSharedPtr<SClaudeEditorWidget> Widget = ActiveInstance.Pin();
	if (!Widget.IsValid() || !Widget->InputArea.IsValid())
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("AskForHelp: chat panel is not available"));
		return;
	}

	Widget->InputArea->AddContextItem({ ContextKey, Label, PromptContext });
	if (Widget->CurrentInputText.TrimStartAndEnd().IsEmpty())
	{
		Widget->InputArea->SetText(SuggestedPrompt);
		Widget->CurrentInputText = SuggestedPrompt;
	}
	Widget->InputArea->SetFocusToInputBox();
}

void SClaudeEditorWidget::Construct(const FArguments& InArgs)
{
	ActiveInstance = SharedThis(this);
	LoadPreferences();
	Tabs = MakeShared<FConversationTabs>(FClaudeCodeSubsystem::Get().GetCurrentConversationId());

	ChildSlot
	[
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			BuildToolbar()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SSeparator)
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			BuildTabStrip()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			BuildAuthBanner()
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			BuildChatArea()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.0f, 6.0f, 8.0f, 0.0f)
		[
			BuildSuggestions()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(8.0f, 6.0f, 8.0f, 8.0f)
		[
			BuildInputArea()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			BuildStatusBar()
		]
	];

	WelcomeMessage = MakeWelcomeMessage();
	AddMessage(WelcomeMessage, false);

	FClaudeLanguage::OnChanged().AddSP(this, &SClaudeEditorWidget::HandleLanguageChanged);
#if ALLOW_THEMES
	ThemeChangedHandle = USlateThemeManager::Get().OnThemeChanged().AddSP(this, &SClaudeEditorWidget::HandleThemeChanged);
#endif
}

FString SClaudeEditorWidget::MakeWelcomeMessage() const
{
	if (!IsClaudeAvailable())
	{
		return CLAUDE_TEXT("WelcomeNoCli", "⚠️ Claude CLI não encontrada.\n\nInstale o Claude Code:\n  npm install -g @anthropic-ai/claude-code\n\nDepois reabra este painel e use o botão **Entrar** no topo.");
	}
	return CLAUDE_TEXT("Welcome", "👋 Bem-vindo ao Martins Unreal Claude!\n\nPosso ajudar no seu projeto Unreal Engine com:\n• Código C++ e boas práticas\n• Blueprints e Animation Blueprints\n• Sistemas da engine (Nanite, Lumen, GAS, etc.)\n• Depuração e otimização\n\n")
		+ GenerateMCPStatusMessage()
		+ CLAUDE_TEXT("WelcomeStart", "\nEscolha o modelo na caixa de mensagem abaixo, escreva sua pergunta e pressione Enter.");
}

void SClaudeEditorWidget::HandleLanguageChanged()
{
	// Texts still on screen switch by themselves. Messages already written stay as they are, except the greeting
	const FString OldWelcome = WelcomeMessage;
	WelcomeMessage = MakeWelcomeMessage();
	if (MessageHistory.Num() > 0 && MessageHistory[0].Key == OldWelcome)
	{
		MessageHistory[0].Key = WelcomeMessage;
	}
	LastResultStats.Empty();
	bMessagesRebuildPending = true;
}

void SClaudeEditorWidget::HandleThemeChanged(FGuid ThemeId)
{
	// Brushes fetched through attributes switch by themselves; colors baked into the messages need a rebuild.
	// Rebuilding mid-reply would drop the streaming bubble, so Tick waits for the reply to end.
	bMessagesRebuildPending = true;
}

void SClaudeEditorWidget::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (bHasUnseenMessages && IsScrolledToBottom())
	{
		bHasUnseenMessages = false;
	}

	if (bMessagesRebuildPending && !bIsWaitingForResponse)
	{
		bMessagesRebuildPending = false;
		RebuildChatMessages();
	}

	const float NewWidth = AllottedGeometry.GetLocalSize().X;
	if (NewWidth <= 0.0f)
	{
		return;
	}

	const bool bWasCompact = IsCompact();
	PanelWidth = NewWidth;
	if (bWasCompact != IsCompact())
	{
		Invalidate(EInvalidateWidgetReason::Layout);  // Lambdas that read IsCompact() re-evaluate
	}
}

void SClaudeEditorWidget::LoadPreferences()
{
	// Per-user, per-project (Saved/Config/.../EditorPerProjectUserSettings.ini), so the choice isn't committed to source control
	if (GConfig)
	{
		GConfig->GetString(TEXT("UnrealClaude.Chat"), TEXT("Model"), SelectedModel, GEditorPerProjectIni);
		GConfig->GetString(TEXT("UnrealClaude.Chat"), TEXT("Effort"), SelectedEffort, GEditorPerProjectIni);
		GConfig->GetBool(TEXT("UnrealClaude.Chat"), TEXT("IncludeEngineContext"), bIncludeEngineContext, GEditorPerProjectIni);
		GConfig->GetBool(TEXT("UnrealClaude.Chat"), TEXT("IncludeProjectContext"), bIncludeProjectContext, GEditorPerProjectIni);
	}

	// A bit larger than the editor's 10pt by default: chat replies are long reads
	float FontScale = 1.2f;
	if (GConfig)
	{
		GConfig->GetFloat(TEXT("UnrealClaude.Chat"), TEXT("FontScale"), FontScale, GEditorPerProjectIni);
	}
	SMarkdownWidget::SetFontScale(FontScale);
}

void SClaudeEditorWidget::SavePreferences() const
{
	if (GConfig)
	{
		GConfig->SetString(TEXT("UnrealClaude.Chat"), TEXT("Model"), *SelectedModel, GEditorPerProjectIni);
		GConfig->SetString(TEXT("UnrealClaude.Chat"), TEXT("Effort"), *SelectedEffort, GEditorPerProjectIni);
		GConfig->SetBool(TEXT("UnrealClaude.Chat"), TEXT("IncludeEngineContext"), bIncludeEngineContext, GEditorPerProjectIni);
		GConfig->SetBool(TEXT("UnrealClaude.Chat"), TEXT("IncludeProjectContext"), bIncludeProjectContext, GEditorPerProjectIni);
		GConfig->SetFloat(TEXT("UnrealClaude.Chat"), TEXT("FontScale"), SMarkdownWidget::GetFontScale(), GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}
}

void SClaudeEditorWidget::SetEngineContext(bool bEnabled)
{
	bIncludeEngineContext = bEnabled;
	SavePreferences();
}

void SClaudeEditorWidget::SetProjectContext(bool bEnabled)
{
	bIncludeProjectContext = bEnabled;
	SavePreferences();
}

void SClaudeEditorWidget::ChangeFontScale(int32 Steps)
{
	// Rebuilding mid-reply would drop the streaming bubble
	if (bIsWaitingForResponse)
	{
		return;
	}

	const float OldScale = SMarkdownWidget::GetFontScale();
	SMarkdownWidget::SetFontScale(FMath::RoundToFloat((OldScale + 0.1f * Steps) * 10.0f) / 10.0f);
	if (!FMath::IsNearlyEqual(OldScale, SMarkdownWidget::GetFontScale()))
	{
		SavePreferences();
		RebuildChatMessages();
	}
}

FString SClaudeEditorWidget::GetModelDisplayName() const
{
	if (!ActiveModelName.IsEmpty())
	{
		return ActiveModelName;
	}
	return SClaudeToolbar::GetChoiceLabel(SClaudeToolbar::GetModelChoices(), SelectedModel).ToString();
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildAuthBanner()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor_Lambda([]() { return FClaudeTheme::WarningBannerBg(); })
		.Padding(FMargin(10.0f, 8.0f))
		.Visibility_Lambda([]()
		{
			const FClaudeAuthStatus& Status = FClaudeAuthManager::Get().GetStatus();
			return (FClaudeCodeRunner::IsClaudeAvailable() && Status.bChecked && !Status.bLoggedIn)
				? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(FClaudeTheme::WarningBannerText()))
				.Text_Lambda([]()
				{
					return FClaudeAuthManager::Get().IsWaitingForLogin()
						? LOCTEXT("AuthBannerWaiting", "Conclua o login no terminal/navegador que foi aberto. O status é verificado automaticamente.")
						: LOCTEXT("AuthBannerText", "Você não está autenticado no Claude Code. Entre para começar a conversar.");
				})
			]

			// Buttons wrap onto a second line when the panel is narrow
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f, 0.0f, 0.0f)
			[
				SNew(SWrapBox)
				.UseAllottedSize(true)
				.InnerSlotPadding(FVector2D(4.0f, 4.0f))

				+ SWrapBox::Slot()
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
					.Text(LOCTEXT("BannerLoginClaude", "Entrar com conta Claude"))
					.ToolTipText(LOCTEXT("BannerLoginClaudeTip", "Assinatura Claude Pro/Max (abre o navegador)"))
					.OnClicked_Lambda([]() { FClaudeAuthManager::Get().LaunchLogin(false); return FReply::Handled(); })
				]

				+ SWrapBox::Slot()
				[
					SNew(SButton)
					.Text(LOCTEXT("BannerLoginConsole", "Usar Console (API)"))
					.ToolTipText(LOCTEXT("BannerLoginConsoleTip", "Conta do Anthropic Console, cobrança por uso de API"))
					.OnClicked_Lambda([]() { FClaudeAuthManager::Get().LaunchLogin(true); return FReply::Handled(); })
				]

				+ SWrapBox::Slot()
				[
					SNew(SButton)
					.Text(LOCTEXT("BannerRecheck", "Verificar"))
					.ToolTipText(LOCTEXT("BannerRecheckTip", "Já entrou por outro terminal? Verificar novamente"))
					.IsEnabled_Lambda([]() { return !FClaudeAuthManager::Get().IsChecking(); })
					.OnClicked_Lambda([]() { FClaudeAuthManager::Get().RefreshStatus(); return FReply::Handled(); })
				]
			]
		];
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildSuggestions()
{
	static const TArray<FText> Suggestions = {
		LOCTEXT("Suggestion1", "Liste os atores do nível atual"),
		LOCTEXT("Suggestion2", "Explique o Blueprint que estou editando"),
		LOCTEXT("Suggestion3", "Capture o viewport e analise a cena"),
		LOCTEXT("Suggestion4", "Crie um ator C++ com um StaticMeshComponent"),
		LOCTEXT("Suggestion5", "Configure Enhanced Input para pular e correr"),
	};

	TSharedRef<SWrapBox> WrapBox = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0f, 4.0f));
	for (int32 Index = 0; Index < Suggestions.Num(); ++Index)
	{
		const FText& Suggestion = Suggestions[Index];
		WrapBox->AddSlot()
		[
			SNew(SButton)
			.ButtonStyle(&ClaudeChatStyle::ChipButtonStyle())
			.Visibility_Lambda([this, Index]()
			{
				return (IsCompact() && Index >= 3) ? EVisibility::Collapsed : EVisibility::Visible;
			})
			.ToolTipText(LOCTEXT("SuggestionTip", "Preencher a caixa de mensagem com esta sugestão"))
			.OnClicked_Lambda([this, Suggestion]()
			{
				if (InputArea.IsValid())
				{
					InputArea->SetText(Suggestion.ToString());
					CurrentInputText = Suggestion.ToString();
					InputArea->SetFocusToInputBox();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(Suggestion)
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
			]
		];
	}

	return SNew(SBox)
		.Visibility_Lambda([this]()
		{
			return (!bHasUserMessages && !bIsWaitingForResponse && IsClaudeAvailable())
				? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			WrapBox
		];
}

SClaudeEditorWidget::~SClaudeEditorWidget()
{
#if ALLOW_THEMES
	USlateThemeManager::Get().OnThemeChanged().Remove(ThemeChangedHandle);
#endif
	// Cancel any in-flight request so the worker thread can't fire callbacks into a destroyed widget
	FClaudeCodeSubsystem::Get().CancelCurrentRequest();
	if (bIsWaitingForResponse)
	{
		FClaudeUndoGroup::Get().EndResponse();
	}
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildToolbar()
{
	return SNew(SClaudeToolbar)
		.bEngineContextEnabled_Lambda([this]() { return bIncludeEngineContext; })
		.bProjectContextEnabled_Lambda([this]() { return bIncludeProjectContext; })
		.bRestoreEnabled_Lambda([this]() { return FClaudeCodeSubsystem::Get().HasSavedSession(); })
		.bSelectionMode_Lambda([this]() { return bSelectionMode; })
		.bCompact_Lambda([this]() { return IsCompact(); })
		.bFontButtonsEnabled_Lambda([this]() { return !bIsWaitingForResponse; })
		.OnFontSmaller_Lambda([this]() { ChangeFontScale(-1); })
		.OnFontLarger_Lambda([this]() { ChangeFontScale(1); })
		.OnEngineContextChanged_Lambda([this](bool bEnabled) { SetEngineContext(bEnabled); })
		.OnProjectContextChanged_Lambda([this](bool bEnabled) { SetProjectContext(bEnabled); })
		.OnSelectionModeChanged_Lambda([this](bool bEnabled) {
				bSelectionMode = bEnabled;
				// Force re-evaluation of dynamic _Lambda attributes that depend on bSelectionMode
				Invalidate(EInvalidateWidgetReason::Layout);
			})
		.OnRefreshContext_Lambda([this]() { RefreshProjectContext(); })
		.OnRestoreSession_Lambda([this]() { RestoreSession(); })
		.OnNewSession_Lambda([this]() { NewSession(); })
		.OnClear_Lambda([this]() { if (!RefuseWhileReplying()) { ClearChat(); } })
		.OnExport_Lambda([this]() { ExportConversation(); })
		.OnOpenConversation_Lambda([this](const FString& Id) { OpenConversation(Id); })
		.OnDeleteConversation_Lambda([this](const FString& Id) { DeleteConversation(Id); });
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildChatArea()
{
	TSharedRef<SScrollBox> ScrollBoxRef = SNew(SScrollBox)
		+ SScrollBox::Slot()
		[
			SAssignNew(ChatMessagesBox, SVerticalBox)
		];
	ChatScrollBox = ScrollBoxRef;

	// SRightClickDragBox sits above the scroll box so it can capture right-drag scroll input
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(4.0f)
		[
			SNew(SOverlay)

			+ SOverlay::Slot()
			[
			SNew(SRightClickDragBox)
			.ScrollBox(ChatScrollBox)
			[
				ScrollBoxRef
			]
			]

			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Bottom)
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				SNew(SButton)
				.ButtonStyle(&ClaudeChatStyle::ChipButtonStyle())
				.Visibility_Lambda([this]()
				{
					return (bHasUnseenMessages && !IsScrolledToBottom()) ? EVisibility::Visible : EVisibility::Collapsed;
				})
				.ToolTipText(LOCTEXT("JumpToEndTip", "Ir para o fim da conversa e voltar a acompanhar a resposta"))
				.OnClicked_Lambda([this]()
				{
					bHasUnseenMessages = false;
					ScrollToEnd();
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(LOCTEXT("JumpToEnd", "↓ Novas mensagens"))
					.ColorAndOpacity_Lambda([]() { return FSlateColor(FClaudeTheme::TextPrimary()); })
				]
			]
		];
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildInputArea()
{
	FOnToolbarChoiceChanged OnModelChanged = FOnToolbarChoiceChanged::CreateLambda([this](const FString& Model)
	{
		SelectedModel = Model;
		ActiveModelName.Empty();  // Shown again once the CLI reports the resolved name
		SavePreferences();
	});
	FOnToolbarChoiceChanged OnEffortChanged = FOnToolbarChoiceChanged::CreateLambda([this](const FString& Effort)
	{
		SelectedEffort = Effort;
		SavePreferences();
	});

	SAssignNew(InputArea, SClaudeInputArea)
		.bIsWaiting_Lambda([this]() { return bIsWaitingForResponse; })
		.bEngineContext_Lambda([this]() { return bIncludeEngineContext; })
		.bProjectContext_Lambda([this]() { return bIncludeProjectContext; })
		.OnEngineContextChanged_Lambda([this](bool bEnabled) { SetEngineContext(bEnabled); })
		.OnProjectContextChanged_Lambda([this](bool bEnabled) { SetProjectContext(bEnabled); })
		.OnSend_Lambda([this]() { SendMessage(); })
		.OnCancel_Lambda([this]() { CancelRequest(); })
		.OnTextChanged_Lambda([this](const FString& Text) { CurrentInputText = Text; })
		.FooterContent()
		[
			// Model / effort pickers sit inside the composer, like in claude.ai
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SClaudeToolbar::MakeChoicePicker(
					LOCTEXT("ModelLabel", "Modelo"),
					LOCTEXT("ModelPickerTip", "Modelo do Claude usado nas próximas mensagens (--model)"),
					SClaudeToolbar::GetModelChoices(),
					TAttribute<FString>::CreateLambda([this]() { return SelectedModel; }),
					OnModelChanged,
					TAttribute<FString>::CreateLambda([]() { return UUnrealClaudeSettings::ResolveModel(FString()); }))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				SClaudeToolbar::MakeChoicePicker(
					LOCTEXT("EffortLabel", "Esforço"),
					LOCTEXT("EffortPickerTip", "Quanto o Claude raciocina antes de responder (--effort)"),
					SClaudeToolbar::GetEffortChoices(),
					TAttribute<FString>::CreateLambda([this]() { return SelectedEffort; }),
					OnEffortChanged,
					TAttribute<FString>::CreateLambda([]() { return UUnrealClaudeSettings::ResolveEffort(FString()); }))
			]
		];

	return InputArea.ToSharedRef();
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildStatusBar()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(8.0f, 4.0f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(this, &SClaudeEditorWidget::GetStatusText)
				.ColorAndOpacity(this, &SClaudeEditorWidget::GetStatusColor)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(this, &SClaudeEditorWidget::GetUsageText)
				.ToolTipText(this, &SClaudeEditorWidget::GetUsageTooltip)
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity_Lambda([]() { return FSlateColor(FClaudeTheme::TextMuted()); })
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Visibility_Lambda([this]() { return IsCompact() ? EVisibility::Collapsed : EVisibility::Visible; })
				.Text_Lambda([]() -> FText {
					FString ProjectPath = FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath());
					FString HomeDir = FPlatformProcess::UserHomeDir();
					// Strip trailing slashes so the prefix match works regardless of UserHomeDir() format
					while (HomeDir.EndsWith(TEXT("/")))
					{
						HomeDir.LeftChopInline(1);
					}
					if (ProjectPath.StartsWith(HomeDir))
					{
						ProjectPath = TEXT("~") + ProjectPath.RightChop(HomeDir.Len());
					}
					return FText::FromString(ProjectPath);
				})
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
			]
		];
}

void SClaudeEditorWidget::AddMessage(const FString& Message, bool bIsUser)
{
	// MessageHistory drives RebuildChatDisplay when selection mode toggles
	const int32 Index = MessageHistory.Num();
	MessageHistory.Add(TPair<FString, bool>(Message, bIsUser));
	bHasUserMessages |= bIsUser;

	if (ChatMessagesBox.IsValid())
	{
		// Capture scroll position before mutation so we can preserve it (or auto-scroll) after
		bool bWasAtBottom = IsScrolledToBottom();

		if (ChatMessagesBox->NumSlots() > 0)
		{
			ChatMessagesBox->AddSlot()
			.AutoHeight()
			.Padding(FMargin(8.0f, 2.0f))
			[
				SNew(SSpacer)
				.Size(FVector2D(1.0f, 6.0f))
			];
		}

		ChatMessagesBox->AddSlot()
		.AutoHeight()
		.Padding(FMargin(10.0f, 6.0f, 6.0f, 6.0f))
		[
			SNew(SChatMessage)
			.Message(Message)
			.IsUser(bIsUser)
			.bRenderMarkdown(!bIsUser)  // Enable Markdown rendering for Claude messages
			.bSelectionMode_Lambda([this, bIsUser]() { return bSelectionMode && !bIsUser; })  // Dynamic: only for Claude messages
			.Actions(MakeMessageActions(Index, bIsUser))
		];

		FollowNewContent(bWasAtBottom);
	}
}

void SClaudeEditorWidget::RebuildChatMessages()
{
	if (!ChatMessagesBox.IsValid())
	{
		return;
	}

	bool bWasAtBottom = IsScrolledToBottom();

	ChatMessagesBox->ClearChildren();

	for (int32 i = 0; i < MessageHistory.Num(); ++i)
	{
		const FString& Message = MessageHistory[i].Key;
		bool bIsUser = MessageHistory[i].Value;

		if (i > 0)
		{
			ChatMessagesBox->AddSlot()
			.AutoHeight()
			.Padding(FMargin(8.0f, 2.0f))
			[
				SNew(SSpacer)
				.Size(FVector2D(1.0f, 6.0f))
			];
		}

		ChatMessagesBox->AddSlot()
		.AutoHeight()
		.Padding(FMargin(10.0f, 6.0f, 6.0f, 6.0f))
		[
			SNew(SChatMessage)
			.Message(Message)
			.IsUser(bIsUser)
			.bRenderMarkdown(!bIsUser)
			.bSelectionMode_Lambda([this, bIsUser]() { return bSelectionMode && !bIsUser; })
			.Actions(MakeMessageActions(i, bIsUser))
		];
	}

	if (bWasAtBottom)
	{
		ScrollToEnd();
	}
}

void SClaudeEditorWidget::SendMessage()
{
	FComposerCommandInvocation Command;
	if (FComposerCommands::Parse(CurrentInputText, Command))
	{
		RunCommand(Command);
		return;
	}

	TArray<FString> ImagePaths;
	if (InputArea.IsValid())
	{
		ImagePaths = InputArea->GetAttachedImagePaths();
	}

	bool bHasText = !CurrentInputText.IsEmpty();
	bool bHasImage = ImagePaths.Num() > 0;

	if ((!bHasText && !bHasImage) || bIsWaitingForResponse)
	{
		return;
	}

	// Typed text is kept in the box when this fails, so nothing is lost
	if (!CanStartRequest())
	{
		return;
	}

	FString DisplayMessage = bHasText ? CurrentInputText : FString();
	if (bHasImage)
	{
		FString ImageLabel;
		if (ImagePaths.Num() == 1)
		{
			ImageLabel = CLAUDE_TEXT("ImageAttached", "[Imagem anexada: {0}]", FPaths::GetCleanFilename(ImagePaths[0]));
		}
		else
		{
			TArray<FString> FileNames;
			for (const FString& Path : ImagePaths)
			{
				FileNames.Add(FPaths::GetCleanFilename(Path));
			}
			ImageLabel = CLAUDE_TEXT("ImagesAttached", "[{0} imagens anexadas: {1}]", ImagePaths.Num(), FString::Join(FileNames, TEXT(" ")));
		}

		if (bHasText)
		{
			DisplayMessage += TEXT("\n") + ImageLabel;
		}
		else
		{
			DisplayMessage = ImageLabel;
		}
	}

	// Context chips (selection, log errors...): the bubble shows the chip labels, Claude gets the full text
	TArray<FComposerContextItem> ContextItems;
	if (InputArea.IsValid())
	{
		ContextItems = InputArea->GetContextItems();
	}
	FString ContextBlock;
	for (const FComposerContextItem& Item : ContextItems)
	{
		DisplayMessage += CLAUDE_TEXT("ContextAttached", "\n[Anexado: {0}]", Item.Label);
		ContextBlock += Item.PromptContext + TEXT("\n");
	}

	// Image-only sends still need a prompt or the API rejects the request
	FString Prompt = bHasText ? CurrentInputText : CLAUDE_TEXT("ImageOnlyPrompt", "Analise esta imagem.");
	Prompt = ContextBlock + Prompt;

	LastExchange = MakeShared<FLastChatExchange>();
	LastExchange->HistoryIndex = MessageHistory.Num();
	LastExchange->TypedText = CurrentInputText;
	LastExchange->ImagePaths = ImagePaths;
	LastExchange->ContextItems = ContextItems;
	LastExchange->Prompt = Prompt;
	LastExchange->DisplayMessage = DisplayMessage;

	AddMessage(DisplayMessage, true);

	if (InputArea.IsValid())
	{
		InputArea->AddToHistory(CurrentInputText);
	}
	CurrentInputText.Empty();
	if (InputArea.IsValid())
	{
		InputArea->ClearText();
	}

	StartRequest(Prompt, ImagePaths, DisplayMessage);
}

bool SClaudeEditorWidget::CanStartRequest()
{
	if (!IsClaudeAvailable())
	{
		AddMessage(CLAUDE_TEXT("CliUnavailable", "A CLI do Claude não está disponível. Instale-a primeiro: npm install -g @anthropic-ai/claude-code"), false);
		return false;
	}

	const FClaudeAuthStatus& AuthStatus = FClaudeAuthManager::Get().GetStatus();
	if (AuthStatus.bChecked && !AuthStatus.bLoggedIn)
	{
		AddMessage(CLAUDE_TEXT("NotLoggedInMessage", "⚠️ Você não está autenticado no Claude Code. Use **Entrar** no topo do painel e tente novamente."), false);
		return false;
	}

	const IClaudeRunner* Runner = FClaudeCodeSubsystem::Get().GetRunner();
	// bCancelPending clears when the cancelled request's completion arrives (the runner always reports one)
	if (bCancelPending || (Runner && Runner->IsExecuting()))
	{
		AddMessage(CLAUDE_TEXT("StillStopping", "Aguarde um instante: a requisição anterior ainda está sendo encerrada."), false);
		return false;
	}
	return true;
}

void SClaudeEditorWidget::StartRequest(const FString& Prompt, const TArray<FString>& ImagePaths, const FString& DisplayMessage)
{
	bIsWaitingForResponse = true;

	// Everything Claude changes in the editor during this response becomes one Ctrl+Z step
	FClaudeUndoGroup::Get().BeginResponse(DisplayMessage);

	StartStreamingResponse();

	FOnClaudeResponse OnComplete;
	OnComplete.BindSP(this, &SClaudeEditorWidget::OnClaudeResponse);

	FClaudePromptOptions Options;
	Options.bIncludeEngineContext = bIncludeEngineContext;
	Options.bIncludeProjectContext = bIncludeProjectContext;
	Options.OnProgress.BindSP(this, &SClaudeEditorWidget::OnClaudeProgress);
	Options.OnStreamEvent.BindSP(this, &SClaudeEditorWidget::OnClaudeStreamEvent);
	Options.AttachedImagePaths = ImagePaths;
	Options.Model = SelectedModel;
	Options.Effort = SelectedEffort;
	Options.DisplayPrompt = DisplayMessage;

	const bool bStarted = FClaudeCodeSubsystem::Get().SendPrompt(Prompt, OnComplete, Options);

	// Some start failures report through OnComplete (already handled); others return
	// false silently and would otherwise leave the bubble stuck on "Pensando..."
	if (!bStarted && bIsWaitingForResponse)
	{
		OnClaudeResponse(CLAUDE_TEXT("CouldNotStart", "Não foi possível iniciar o Claude. Veja o Output Log (LogUnrealClaude) para detalhes."), false);
	}
}

bool SClaudeEditorWidget::CanRetryMessage(int32 Index, bool bIsUser) const
{
	return LastExchange.IsValid() && !bIsWaitingForResponse && !bCancelPending
		&& Index == LastExchange->HistoryIndex + (bIsUser ? 0 : 1);
}

TSharedRef<SWidget> SClaudeEditorWidget::MakeMessageActions(int32 Index, bool bIsUser)
{
	TSharedRef<SWidget> Button = bIsUser
		? MakeMessageActionButton(
			LOCTEXT("EditMessage", "Editar"),
			LOCTEXT("EditMessageTip", "Remover esta mensagem e a resposta e devolver o texto (com imagens e anexos) para a caixa de mensagem. O que o Claude já alterou no editor não é desfeito (use Ctrl+Z)."),
			[this]() { EditLastMessage(); })
		: MakeMessageActionButton(
			LOCTEXT("RegenerateResponse", "Regenerar"),
			LOCTEXT("RegenerateResponseTip", "Pedir outra resposta para a mesma mensagem. O que o Claude já alterou no editor não é desfeito (use Ctrl+Z)."),
			[this]() { RegenerateLastResponse(); });

	return SNew(SBox)
		.Visibility_Lambda([this, Index, bIsUser]()
		{
			return CanRetryMessage(Index, bIsUser) ? EVisibility::Visible : EVisibility::Collapsed;
		})
		[
			Button
		];
}

void SClaudeEditorWidget::RemoveMessagesFrom(int32 Index)
{
	if (Index < 0 || Index >= MessageHistory.Num())
	{
		return;
	}

	// Every bubble but the first has a spacer slot before it, so bubble Index starts at slot 2 * Index - 1
	if (ChatMessagesBox.IsValid())
	{
		const int32 FirstSlot = Index == 0 ? 0 : 2 * Index - 1;
		FChildren* Children = ChatMessagesBox->GetChildren();
		while (ChatMessagesBox->NumSlots() > FirstSlot)
		{
			ChatMessagesBox->RemoveSlot(Children->GetChildAt(ChatMessagesBox->NumSlots() - 1));
		}
	}

	MessageHistory.SetNum(Index);
	bHasUserMessages = MessageHistory.ContainsByPredicate([](const TPair<FString, bool>& Entry) { return Entry.Value; });
}

void SClaudeEditorWidget::RegenerateLastResponse()
{
	if (!CanRetryMessage(LastExchange.IsValid() ? LastExchange->HistoryIndex + 1 : INDEX_NONE, false) || !CanStartRequest())
	{
		return;
	}

	if (LastExchange->bSaved)
	{
		FClaudeCodeSubsystem::Get().RemoveLastExchange();
		LastExchange->bSaved = false;
	}
	RemoveMessagesFrom(LastExchange->HistoryIndex + 1);

	// Pasted/captured images are cleaned up after an hour; send what is still there
	TArray<FString> ImagePaths = LastExchange->ImagePaths;
	ImagePaths.RemoveAll([](const FString& Path) { return !FPaths::FileExists(Path); });

	StartRequest(LastExchange->Prompt, ImagePaths, LastExchange->DisplayMessage);
}

void SClaudeEditorWidget::EditLastMessage()
{
	if (!CanRetryMessage(LastExchange.IsValid() ? LastExchange->HistoryIndex : INDEX_NONE, true) || !InputArea.IsValid())
	{
		return;
	}

	const bool bHasDraft = !CurrentInputText.TrimStartAndEnd().IsEmpty() || InputArea->HasAttachedImages() || InputArea->GetContextItems().Num() > 0;
	if (bHasDraft && FMessageDialog::Open(EAppMsgType::YesNo,
		LOCTEXT("ConfirmReplaceDraft", "A caixa de mensagem já tem um rascunho. Substituí-lo pela mensagem que você vai editar?")) != EAppReturnType::Yes)
	{
		return;
	}

	const TSharedPtr<FLastChatExchange> Exchange = LastExchange;
	LastExchange.Reset();
	if (Exchange->bSaved)
	{
		FClaudeCodeSubsystem::Get().RemoveLastExchange();
	}
	RemoveMessagesFrom(Exchange->HistoryIndex);

	InputArea->ClearText();
	InputArea->SetText(Exchange->TypedText);
	CurrentInputText = Exchange->TypedText;
	InputArea->RestoreAttachments(Exchange->ImagePaths, Exchange->ContextItems);
	InputArea->SetFocusToInputBox();
}

void SClaudeEditorWidget::ExportConversation()
{
	FString FilePath, Error;
	if (!FClaudeCodeSubsystem::Get().ExportConversation(FilePath, Error))
	{
		FNotificationInfo Info(FText::FromString(Error));
		Info.ExpireDuration = 5.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
		return;
	}

	FNotificationInfo Info(LOCTEXT("ConversationExported", "Conversa exportada para Markdown"));
	Info.SubText = FText::FromString(FPaths::GetCleanFilename(FilePath));
	Info.ExpireDuration = 10.0f;
	Info.bFireAndForget = true;
	Info.ButtonDetails.Add(FNotificationButtonInfo(
		LOCTEXT("OpenExport", "Abrir arquivo"),
		LOCTEXT("OpenExportTip", "Abrir o .md no programa padrão"),
		FSimpleDelegate::CreateLambda([FilePath]() { FPlatformProcess::LaunchFileInDefaultExternalApplication(*FilePath); }),
		SNotificationItem::CS_None));
	Info.ButtonDetails.Add(FNotificationButtonInfo(
		LOCTEXT("ShowExport", "Mostrar na pasta"),
		LOCTEXT("ShowExportTip", "Abrir Saved/UnrealClaude/Exports no Explorer"),
		FSimpleDelegate::CreateLambda([FilePath]() { FPlatformProcess::ExploreFolder(*FilePath); }),
		SNotificationItem::CS_None));
	FSlateNotificationManager::Get().AddNotification(Info);
}

void SClaudeEditorWidget::RunCommand(const FComposerCommandInvocation& Command)
{
	if (!Command.Command || !InputArea.IsValid())
	{
		return;
	}

	// Only the text: images and chips already attached stay for the next message
	InputArea->AddToHistory(CurrentInputText);
	CurrentInputText.Empty();
	InputArea->SetText(FString());

	const FString& Args = Command.Args;
	switch (Command.Command->Id)
	{
	case EComposerCommand::Help:
		AddMessage(FComposerCommands::MakeHelpText() + CLAUDE_TEXT("HelpButtonHint", "\n\nPara todas as funções do painel, use o botão **Ajuda** na barra do topo (**?** com o painel estreito)."), false);
		break;

	case EComposerCommand::New:
	case EComposerCommand::Clear:
		if (bIsWaitingForResponse)
		{
			AddMessage(CLAUDE_TEXT("WaitBeforeClear", "Aguarde a resposta atual terminar (ou pare com Esc) antes de limpar a conversa."), false);
		}
		else if (Command.Command->Id == EComposerCommand::New)
		{
			NewSession();
		}
		else
		{
			ClearChat();
		}
		break;

	case EComposerCommand::Model:
	case EComposerCommand::Effort:
	{
		const bool bModel = Command.Command->Id == EComposerCommand::Model;
		const TArray<FClaudeToolbarChoice>& Choices = *FComposerCommands::GetChoices(Command.Command->Id);
		FString& Selected = bModel ? SelectedModel : SelectedEffort;
		const FText What = bModel ? LOCTEXT("ModelLabel", "Modelo") : LOCTEXT("EffortLabel", "Esforço");
		const FString Usage = CLAUDE_TEXT("ChoiceUsage", "Opções: {0}. Ex.: `/{1} {2}`",
			FComposerCommands::DescribeChoices(Choices), Command.Command->Name, FComposerCommands::GetChoiceToken(Choices.Last()));

		FString Value;
		if (Args.IsEmpty())
		{
			AddMessage(CLAUDE_TEXT("ChoiceCurrent", "{0} atual: **{1}**. {2}", What, SClaudeToolbar::GetChoiceLabel(Choices, Selected), Usage), false);
		}
		else if (!FComposerCommands::ResolveChoice(Choices, Args, Value))
		{
			AddMessage(CLAUDE_TEXT("ChoiceUnknown", "{0} desconhecido: \"{1}\". {2}", What, Args, Usage), false);
		}
		else
		{
			Selected = Value;
			if (bModel)
			{
				ActiveModelName.Empty();  // Shown again once the CLI reports the resolved name
			}
			SavePreferences();
			AddMessage(CLAUDE_TEXT("ChoiceChanged", "{0}: **{1}** (vale para as próximas mensagens).", What, SClaudeToolbar::GetChoiceLabel(Choices, Value)), false);
		}
		break;
	}

	case EComposerCommand::Capture:
		if (InputArea->AttachViewportCapture() && !Args.IsEmpty())
		{
			// "/capturar <pergunta>": the question goes out with the capture, unless Claude is still replying
			InputArea->SetText(Args);
			CurrentInputText = Args;
			if (!bIsWaitingForResponse)
			{
				SendMessage();
			}
		}
		break;

	case EComposerCommand::Log:
		InputArea->AttachRecentLog();
		break;

	case EComposerCommand::Selection:
		InputArea->UseSelection();
		break;

	case EComposerCommand::Blueprint:
		InputArea->AttachOpenBlueprint();
		break;

	case EComposerCommand::ReadOnly:
		FClaudeReadOnlyMode::SetEnabled(!FClaudeReadOnlyMode::IsEnabled());
		{
			FNotificationInfo Info(FClaudeReadOnlyMode::IsEnabled()
				? LOCTEXT("ReadOnlyOn", "Somente leitura ligado: o Claude só consulta, sem alterar arquivos nem o nível.")
				: LOCTEXT("ReadOnlyOff", "Somente leitura desligado: o Claude volta a poder fazer alterações."));
			Info.ExpireDuration = 4.0f;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
		break;

	case EComposerCommand::Export:
		ExportConversation();
		break;
	}

	InputArea->SetFocusToInputBox();
}

void SClaudeEditorWidget::OnClaudeResponse(const FString& Response, bool bSuccess)
{
	// The subsystem stores every successful reply, even one that arrives after a cancel
	if (bSuccess && LastExchange.IsValid())
	{
		LastExchange->bSaved = true;
	}

	if (bCancelPending)
	{
		// Late completion of a request the user already cancelled; the bubble was finalized in CancelRequest
		bCancelPending = false;
		StreamingResponse.Empty();
		return;
	}

	bIsWaitingForResponse = false;
	FClaudeUndoGroup::Get().EndResponse();
	SyncActiveTab();

	// Formatting the reply changes its height
	const bool bWasAtBottom = IsScrolledToBottom();

	if (bSuccess)
	{
		// If we have a streaming bubble but no progress was received (e.g., image mode
		// suppresses progress callbacks), populate it with the final response so
		// FinalizeStreamingResponse updates the existing bubble instead of leaving "Thinking..."
		if (StreamingResponse.IsEmpty() && StreamingTextBlock.IsValid())
		{
			StreamingResponse = Response;
			CurrentSegmentText = Response;
			if (StreamingTextBlock.IsValid())
			{
				StreamingTextBlock->SetText(FText::FromString(Response));
			}
		}

		FinalizeStreamingResponse();

		// Only add a new bubble if we had no streaming bubble at all
		if (StreamingResponse.IsEmpty())
		{
			AddMessage(Response, false);
		}
	}
	else
	{
		FinalizeStreamingResponse();
		// Only show error message if there's actual error text to display.
		// Refusals produce an empty response (AccumulatedResponseText was cleared)
		// and already show a banner via HandleRefusalEvent, so skip the redundant message.
		if (!Response.IsEmpty())
		{
			AddMessage(CLAUDE_TEXT("ErrorMessage", "Erro: {0}", Response), false);
		}
	}
	FollowNewContent(bWasAtBottom);

	StreamingResponse.Empty();
}

void SClaudeEditorWidget::ClearChat()
{
	StartEmptyConversation(CLAUDE_TEXT("ChatCleared", "Chat limpo. Pronto para novas perguntas!"));
}

void SClaudeEditorWidget::CancelRequest()
{
	if (!bIsWaitingForResponse)
	{
		return;
	}

	// The runner still delivers a (failed, possibly partial) completion after termination;
	// bCancelPending makes OnClaudeResponse swallow it instead of showing it as an error.
	bCancelPending = true;
	FClaudeCodeSubsystem::Get().CancelCurrentRequest();
	bIsWaitingForResponse = false;
	FClaudeUndoGroup::Get().EndResponse();

	// Close the streaming bubble now so it doesn't stay on "Pensando..."
	if (StreamingContentBox.IsValid())
	{
		StreamingContentBox->AddSlot()
		.AutoHeight()
		.Padding(0, 6, 0, 0)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("RequestCancelled", "Cancelado pelo usuário."))
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(FSlateColor(FClaudeTheme::AssistantAccent()))
		];
	}
	const int32 CancelledIndex = StreamingHistoryIndex;
	FinalizeStreamingResponse();
	if (MessageHistory.IsValidIndex(CancelledIndex))
	{
		FString& Text = MessageHistory[CancelledIndex].Key;
		Text += (Text.IsEmpty() ? TEXT("") : TEXT("\n\n")) + LOCTEXT("RequestCancelled", "Cancelado pelo usuário.").ToString();
	}
	StreamingResponse.Empty();
}

void SClaudeEditorWidget::RestoreSession()
{
	if (RefuseWhileReplying())
	{
		return;
	}

	const TArray<FClaudeConversationInfo> Conversations = FClaudeCodeSubsystem::Get().ListConversations();
	if (Conversations.Num() > 0)
	{
		OpenConversation(Conversations[0].Id);
	}
	else
	{
		AddMessage(CLAUDE_TEXT("RestoreFailed", "Não foi possível restaurar a sessão anterior. O arquivo pode estar corrompido ou inacessível."), false);
	}
}

void SClaudeEditorWidget::OpenConversation(const FString& ConversationId)
{
	if (RefuseWhileReplying())
	{
		return;
	}

	const int32 OpenTab = Tabs->Find(ConversationId);
	if (OpenTab != INDEX_NONE && OpenTab != Tabs->GetActiveIndex())
	{
		SwitchToTab(OpenTab);
		return;
	}

	const bool bNewTab = OpenTab == INDEX_NONE && bHasUserMessages;
	if (FClaudeCodeSubsystem::Get().LoadConversation(ConversationId))
	{
		if (bNewTab)
		{
			// The text being written goes along to the opened conversation
			Tabs->GetActive().LastExchange = LastExchange;
			Tabs->Open(ConversationId, FString());
		}
		ShowLoadedConversation(CLAUDE_TEXT("ConversationOpened", "Conversa anterior aberta. As próximas mensagens continuam a partir dela."));
	}
	else
	{
		AddMessage(CLAUDE_TEXT("OpenFailed", "Não foi possível abrir esta conversa. O arquivo pode estar corrompido ou ter sido apagado."), false);
	}
}

void SClaudeEditorWidget::DeleteConversation(const FString& ConversationId)
{
	FClaudeCodeSubsystem& Subsystem = FClaudeCodeSubsystem::Get();
	const bool bIsCurrent = ConversationId == Subsystem.GetCurrentConversationId();
	if (bIsCurrent && bIsWaitingForResponse)
	{
		AddMessage(CLAUDE_TEXT("WaitBeforeDelete", "Aguarde a resposta atual terminar antes de excluir esta conversa."), false);
		return;
	}

	const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNo,
		LOCTEXT("ConfirmDeleteConversation", "Excluir esta conversa do histórico? O arquivo será apagado do disco."));
	if (Answer != EAppReturnType::Yes)
	{
		return;
	}

	Subsystem.DeleteConversation(ConversationId);
	if (bIsCurrent)
	{
		// The subsystem already started a fresh conversation; mirror that in the panel
		StartEmptyConversation(CLAUDE_TEXT("ConversationDeleted", "Conversa excluída. Pronto para uma nova."));
	}
	else if (Tabs->Close(Tabs->Find(ConversationId)))
	{
		RebuildTabStrip();
	}
}

void SClaudeEditorWidget::ShowLoadedConversation(const FString& Header)
{
	LastExchange.Reset();
	FClaudeCodeSubsystem& Subsystem = FClaudeCodeSubsystem::Get();

	if (ChatMessagesBox.IsValid())
	{
		ChatMessagesBox->ClearChildren();
	}
	MessageHistory.Empty();
	ResetStreamingState();
	SyncActiveTab();

	const TArray<TPair<FString, FString>>& History = Subsystem.GetHistory();
	if (History.Num() == 0)
	{
		bHasUserMessages = false;
		AddMessage(CLAUDE_TEXT("ConversationEmpty", "Esta conversa não tem mensagens."), false);
		return;
	}

	bHasUserMessages = true;
	if (!Header.IsEmpty())
	{
		AddMessage(Header, false);
	}
	for (int32 i = 0; i < History.Num(); ++i)
	{
		// The bubble text, without the selection context that was sent along with it
		AddMessage(Subsystem.GetDisplayPrompt(i), true);
		AddMessage(History[i].Value, false);
	}
	ScrollToEnd();
}

void SClaudeEditorWidget::StartEmptyConversation(const FString& Notice)
{
	LastExchange.Reset();
	if (ChatMessagesBox.IsValid())
	{
		ChatMessagesBox->ClearChildren();
	}

	MessageHistory.Empty();
	bHasUserMessages = false;
	FClaudeCodeSubsystem::Get().ClearHistory();
	ResetStreamingState();
	SyncActiveTab();

	AddMessage(Notice, false);
}

void SClaudeEditorWidget::NewSession()
{
	if (RefuseWhileReplying())
	{
		return;
	}
	if (bHasUserMessages)
	{
		// The text being written goes along to the new conversation
		Tabs->GetActive().LastExchange = LastExchange;
		Tabs->Open(FString(), FString());
	}
	StartEmptyConversation(CLAUDE_TEXT("ConversationStarted", "Nova conversa iniciada. As anteriores continuam no **Histórico**."));
}

bool SClaudeEditorWidget::RefuseWhileReplying() const
{
	if (!bIsWaitingForResponse)
	{
		return false;
	}
	FNotificationInfo Info(LOCTEXT("WaitForReply", "Aguarde a resposta atual terminar (ou pare com Esc) antes de trocar de conversa."));
	Info.ExpireDuration = 4.0f;
	FSlateNotificationManager::Get().AddNotification(Info);
	return true;
}

TSharedRef<SWidget> SClaudeEditorWidget::BuildTabStrip()
{
	TSharedRef<SWidget> Strip = SNew(SBox)
		.Padding(FMargin(6.0f, 4.0f, 6.0f, 0.0f))
		// A single conversation needs no tabs
		.Visibility_Lambda([this]() { return Tabs->Num() > 1 ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SScrollBox)
			.Orientation(Orient_Horizontal)
			.ScrollBarThickness(FVector2D(3.0f, 3.0f))
			+ SScrollBox::Slot()
			[
				SAssignNew(TabStripBox, SHorizontalBox)
			]
		];
	RebuildTabStrip();
	return Strip;
}

void SClaudeEditorWidget::RebuildTabStrip()
{
	if (!TabStripBox.IsValid())
	{
		return;
	}
	TabStripBox->ClearChildren();

	for (int32 Index = 0; Index < Tabs->Num(); ++Index)
	{
		const bool bActive = Index == Tabs->GetActiveIndex();
		const FString& Title = Tabs->Get(Index).Title;
		const FText Label = Title.IsEmpty() ? LOCTEXT("NewConversationTab", "Nova conversa") : FText::FromString(Title);

		TabStripBox->AddSlot()
		.AutoWidth()
		.Padding(0.0f, 0.0f, 3.0f, 0.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([bActive]() { return bActive ? FClaudeTheme::ChipFill() : FLinearColor::Transparent; })
			.Padding(0.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ContentPadding(FMargin(6.0f, 2.0f, 2.0f, 2.0f))
					.ToolTipText(Label)
					.OnClicked_Lambda([this, Index]() { SwitchToTab(Index); return FReply::Handled(); })
					[
						SNew(SBox)
						.MaxDesiredWidth(150.0f)
						[
							SNew(STextBlock)
							.Text(Label)
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.ColorAndOpacity_Lambda([bActive]() { return FSlateColor(bActive ? FClaudeTheme::TextPrimary() : FClaudeTheme::TextMuted()); })
						]
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ContentPadding(FMargin(4.0f, 2.0f))
					.ToolTipText(LOCTEXT("CloseTabTip", "Fechar a aba (a conversa continua no Histórico)"))
					.OnClicked_Lambda([this, Index]() { CloseTab(Index); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Text(LOCTEXT("CloseTab", "×"))
						.ColorAndOpacity_Lambda([]() { return FSlateColor(FClaudeTheme::TextMuted()); })
					]
				]
			]
		];
	}
}

void SClaudeEditorWidget::SyncActiveTab()
{
	FClaudeCodeSubsystem& Subsystem = FClaudeCodeSubsystem::Get();
	FConversationTab& Tab = Tabs->GetActive();
	Tab.Id = Subsystem.GetCurrentConversationId();
	Tab.Title = Subsystem.GetCurrentConversationTitle();
	RebuildTabStrip();
}

void SClaudeEditorWidget::StoreActiveTab()
{
	FConversationTab& Tab = Tabs->GetActive();
	Tab.LastExchange = LastExchange;
	Tab.DraftText = CurrentInputText;
	if (InputArea.IsValid())
	{
		Tab.DraftImages = InputArea->GetAttachedImagePaths();
		Tab.DraftItems = InputArea->GetContextItems();
	}
}

void SClaudeEditorWidget::SwitchToTab(int32 Index)
{
	if (Index == Tabs->GetActiveIndex() || !Tabs->IsValidIndex(Index) || RefuseWhileReplying())
	{
		return;
	}
	StoreActiveTab();
	Tabs->Activate(Index);
	ShowActiveTab();
}

void SClaudeEditorWidget::CloseTab(int32 Index)
{
	const bool bActive = Index == Tabs->GetActiveIndex();
	if ((bActive && RefuseWhileReplying()) || !Tabs->Close(Index))
	{
		return;
	}
	if (bActive)
	{
		ShowActiveTab();
	}
	else
	{
		RebuildTabStrip();
	}
}

void SClaudeEditorWidget::ShowActiveTab()
{
	const FConversationTab Tab = Tabs->GetActive();
	if (FClaudeSessionManager::ConversationExists(Tab.Id) && FClaudeCodeSubsystem::Get().LoadConversation(Tab.Id))
	{
		ShowLoadedConversation(FString());
		if (Tab.LastExchange.IsValid() && Tab.LastExchange->bSaved && MessageHistory.Num() >= 2)
		{
			// The last saved exchange is again the last one on screen
			LastExchange = Tab.LastExchange;
			LastExchange->HistoryIndex = MessageHistory.Num() - 2;
			RebuildChatMessages();
			ScrollToEnd();
		}
	}
	else
	{
		StartEmptyConversation(CLAUDE_TEXT("ConversationBlank", "Conversa sem mensagens. Escreva a primeira pergunta abaixo."));
	}

	if (InputArea.IsValid())
	{
		InputArea->ClearText();
		InputArea->SetText(Tab.DraftText);
		CurrentInputText = Tab.DraftText;
		InputArea->RestoreAttachments(Tab.DraftImages, Tab.DraftItems);
		InputArea->SetFocusToInputBox();
	}
}

bool SClaudeEditorWidget::IsClaudeAvailable() const
{
	return FClaudeCodeRunner::IsClaudeAvailable();
}

FText SClaudeEditorWidget::GetUsageText() const
{
	const FClaudeUsage Usage = FClaudeCodeSubsystem::Get().GetConversationUsage();
	return Usage.IsEmpty() ? FText::GetEmpty() : FText::FromString(Usage.ToShortString());
}

FText SClaudeEditorWidget::GetUsageTooltip() const
{
	const FClaudeUsage Usage = FClaudeCodeSubsystem::Get().GetConversationUsage();
	return FText::Format(LOCTEXT("UsageTip", "Total desta conversa\nEntrada: {0} tokens\nEntrada lida do cache: {1}\nEntrada gravada no cache: {2}\nSaída: {3}\n\nO valor em dólares é o preço da API. Com assinatura Pro/Max ele não é cobrado: serve só de referência."),
		FText::AsNumber(Usage.InputTokens), FText::AsNumber(Usage.CacheReadTokens), FText::AsNumber(Usage.CacheWriteTokens), FText::AsNumber(Usage.OutputTokens));
}

FText SClaudeEditorWidget::GetStatusText() const
{
	if (bIsWaitingForResponse)
	{
		const IClaudeRunner* Runner = FClaudeCodeSubsystem::Get().GetRunner();
		if (Runner && Runner->IsSilenceWarningActive())
		{
			const int32 SilenceSec = FMath::FloorToInt(Runner->GetSilenceSeconds());
			return FText::Format(LOCTEXT("StatusSilent", "⚠ Sem resposta do Claude há {0}s. Pode estar travado; cancele (Esc) e tente de novo se persistir."),
				SilenceSec);
		}

		const double ElapsedSec = FPlatformTime::Seconds() - StreamingStartTime;
		FString StatusStr = CLAUDE_TEXT("StatusThinking", "● Claude está pensando... {0}s · {1}", FString::Printf(TEXT("%.1f"), ElapsedSec), GetModelDisplayName());

		if (StreamingToolCallCount > 0)
		{
			StatusStr += StreamingToolCallCount == 1
				? CLAUDE_TEXT("StatusOneTool", " | 1 ferramenta")
				: CLAUDE_TEXT("StatusTools", " | {0} ferramentas", StreamingToolCallCount);
		}

		return FText::FromString(StatusStr);
	}

	if (!IsClaudeAvailable())
	{
		return LOCTEXT("StatusUnavailable", "● Claude CLI não encontrada");
	}

	const FClaudeAuthStatus& AuthStatus = FClaudeAuthManager::Get().GetStatus();
	if (AuthStatus.bChecked && !AuthStatus.bLoggedIn)
	{
		return LOCTEXT("StatusNotLoggedIn", "● Não autenticado: use Entrar no topo do painel");
	}

	if (!LastResultStats.IsEmpty())
	{
		return FText::FromString(FString::Printf(TEXT("● %s · %s"), *LastResultStats, *GetModelDisplayName()));
	}

	return FText::Format(LOCTEXT("StatusReady", "● Pronto · {0}"), FText::FromString(GetModelDisplayName()));
}

FSlateColor SClaudeEditorWidget::GetStatusColor() const
{
	if (bIsWaitingForResponse)
	{
		const IClaudeRunner* Runner = FClaudeCodeSubsystem::Get().GetRunner();
		if (Runner && Runner->IsSilenceWarningActive())
		{
			return FSlateColor(FClaudeTheme::Warning());
		}
		return FSlateColor(FClaudeTheme::Caution());
	}

	const FClaudeAuthStatus& AuthStatus = FClaudeAuthManager::Get().GetStatus();
	if (!IsClaudeAvailable() || (AuthStatus.bChecked && !AuthStatus.bLoggedIn))
	{
		return FSlateColor(FClaudeTheme::Error());
	}

	if (!LastResultStats.IsEmpty())
	{
		return FSlateColor(FClaudeTheme::TextMuted());
	}

	return FSlateColor(FClaudeTheme::Success());
}

void SClaudeEditorWidget::ResetStreamingState()
{
	StreamingResponse.Empty();
	CurrentSegmentText.Empty();
	StreamingTextBlock.Reset();
	StreamingContentBox.Reset();
	StreamingRoleLabel.Reset();
	ToolCallStatusLabels.Empty();
	ToolCallResultTexts.Empty();
	ToolCallExpandables.Empty();
	ToolCallNames.Empty();
	AllTextSegments.Empty();
	TextSegmentBlocks.Empty();
	TextSegmentContainers.Empty();
	ToolGroupExpandArea.Reset();
	ToolGroupInnerBox.Reset();
	ToolGroupSummaryText.Reset();
	ToolGroupCount = 0;
	ToolGroupDoneCount = 0;
	ToolGroupCallIds.Empty();
	StreamingToolCallCount = 0;
	LastResultStats.Empty();
	StreamingHistoryIndex = INDEX_NONE;
}

void SClaudeEditorWidget::StartStreamingResponse()
{
	ResetStreamingState();
	StreamingStartTime = FPlatformTime::Seconds();

	if (ChatMessagesBox.IsValid())
	{
		// Reserved now so later notices (e.g. /modelo while streaming) keep bubble order; text is set on finalize
		StreamingHistoryIndex = MessageHistory.Num();
		MessageHistory.Add(TPair<FString, bool>(FString(), false));

		if (ChatMessagesBox->NumSlots() > 0)
		{
			ChatMessagesBox->AddSlot()
			.AutoHeight()
			.Padding(FMargin(8.0f, 2.0f))
			[
				SNew(SSpacer)
				.Size(FVector2D(1.0f, 6.0f))
			];
		}

		// First text segment is wrapped in its own container so it can be swapped for Markdown / code blocks on finalize
		TSharedPtr<SVerticalBox> FirstSegmentContainer;

		// Per-bubble copy text: the button reads this ref so it always copies this
		// response, even after later requests overwrite the streaming members.
		StreamingCopyTextRef = MakeShared<FString>();
		TSharedPtr<FString> CopyTextRef = StreamingCopyTextRef;

		SAssignNew(StreamingContentBox, SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SAssignNew(StreamingRoleLabel, STextBlock)
				.Text(FText::FromString(TEXT("✦ Claude")))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::AssistantAccent()))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				MakeMessageActions(StreamingHistoryIndex, false)
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SCopyButton)
				.OnGetText_Lambda([CopyTextRef]() { return CopyTextRef.IsValid() ? *CopyTextRef : FString(); })
			]
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SAssignNew(FirstSegmentContainer, SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SAssignNew(StreamingTextBlock, STextBlock)
				.Text(LOCTEXT("Thinking", "Pensando..."))
				.TextStyle(&SMarkdownWidget::GetNormalTextStyle())
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextPrimary()))
				.AutoWrapText(true)
			]
		];

		TextSegmentBlocks.Add(StreamingTextBlock);
		TextSegmentContainers.Add(FirstSegmentContainer);

		// Claude replies have no bubble (same look as SChatMessage for Claude)
		ChatMessagesBox->AddSlot()
		.AutoHeight()
		.Padding(FMargin(10.0f, 6.0f, 6.0f, 6.0f))
		[
			StreamingContentBox.ToSharedRef()
		];
		}

		ScrollToEnd();
	}

	void SClaudeEditorWidget::OnClaudeProgress(const FString& PartialOutput)
	{
		if (bCancelPending)
		{
			return;
		}

		bool bWasAtBottom = IsScrolledToBottom();

		StreamingResponse += PartialOutput;
		CurrentSegmentText += PartialOutput;

		if (StreamingTextBlock.IsValid())
		{
			StreamingTextBlock->SetText(FText::FromString(CurrentSegmentText));
		}

		FollowNewContent(bWasAtBottom);
	}
void SClaudeEditorWidget::OnClaudeStreamEvent(const FClaudeStreamEvent& Event)
{
	// Events still queued from a cancelled request must not touch the next bubble
	if (bCancelPending)
	{
		return;
	}

	// Tool cards are taller than the "at bottom" tolerance: follow them too
	const bool bWasAtBottom = IsScrolledToBottom();

	switch (Event.Type)
	{
	case EClaudeStreamEventType::SessionInit:
		UE_LOG(LogUnrealClaude, Log, TEXT("[StreamEvent] SessionInit: session_id=%s model=%s"), *Event.SessionId, *Event.Model);
		if (!Event.Model.IsEmpty())
		{
			ActiveModelName = Event.Model;
			if (StreamingRoleLabel.IsValid())
			{
				StreamingRoleLabel->SetText(FText::FromString(FString::Printf(TEXT("✦ Claude · %s"), *Event.Model)));
			}
		}
		break;

	case EClaudeStreamEventType::TextContent:
		UE_LOG(LogUnrealClaude, Log, TEXT("[StreamEvent] TextContent: %d chars"), Event.Text.Len());
		break;

	case EClaudeStreamEventType::ToolUse:
		UE_LOG(LogUnrealClaude, Log, TEXT("[StreamEvent] ToolUse: %s (id=%s)"), *Event.ToolName, *Event.ToolCallId);
		HandleToolUseEvent(Event);
		break;

	case EClaudeStreamEventType::ToolResult:
		UE_LOG(LogUnrealClaude, Log, TEXT("[StreamEvent] ToolResult: tool_id=%s, %d chars"),
			*Event.ToolCallId, Event.ToolResultContent.Len());
		HandleToolResultEvent(Event);
		break;

	case EClaudeStreamEventType::Result:
		UE_LOG(LogUnrealClaude, Log, TEXT("[StreamEvent] Result: error=%d, duration=%dms, turns=%d, cost=$%.4f"),
			Event.bIsError, Event.DurationMs, Event.NumTurns, Event.TotalCostUsd);
		HandleResultEvent(Event);
		break;

	case EClaudeStreamEventType::Refusal:
		UE_LOG(LogUnrealClaude, Warning, TEXT("[StreamEvent] Refusal: stop_reason=%s"), *Event.StopReason);
		HandleRefusalEvent(Event);
		break;

	default:
		UE_LOG(LogUnrealClaude, Log, TEXT("[StreamEvent] Unknown type: %d"), static_cast<int32>(Event.Type));
		break;
	}

	if (Event.Type != EClaudeStreamEventType::SessionInit)
	{
		FollowNewContent(bWasAtBottom);
	}
}

void SClaudeEditorWidget::FinalizeStreamingResponse()
{
	AllTextSegments.Add(CurrentSegmentText);

	// Stitch all segments back together so the per-message copy button gets the full response
	FString Rebuilt;
	for (const FString& Segment : AllTextSegments)
	{
		Rebuilt += Segment;
	}
	if (!Rebuilt.IsEmpty())
	{
		StreamingResponse = Rebuilt;
	}

	// Freeze this bubble's copy text so its copy button keeps copying this response
	if (StreamingCopyTextRef.IsValid())
	{
		*StreamingCopyTextRef = StreamingResponse.IsEmpty() ? CurrentSegmentText : StreamingResponse;
	}
	StreamingCopyTextRef.Reset();

	// So a rebuild (A-/A+) redraws this reply instead of dropping it
	if (MessageHistory.IsValidIndex(StreamingHistoryIndex))
	{
		MessageHistory[StreamingHistoryIndex].Key = StreamingResponse.IsEmpty() ? CurrentSegmentText : StreamingResponse;
	}
	StreamingHistoryIndex = INDEX_NONE;

	// Render each segment in its own container so text appears before/after tool blocks in the right order
	for (int32 i = 0; i < TextSegmentContainers.Num() && i < AllTextSegments.Num(); ++i)
	{
		if (TextSegmentContainers[i].IsValid() && !AllTextSegments[i].IsEmpty())
		{
			TextSegmentContainers[i]->ClearChildren();
			TextSegmentContainers[i]->AddSlot()
			.AutoHeight()
			[
				SNew(SMarkdownWidget)
				.Text(AllTextSegments[i])
				.bDarkTheme(true)
				.bSelectionMode_Lambda([this]() { return bSelectionMode; })
			];
		}
		else if (TextSegmentContainers[i].IsValid() && AllTextSegments[i].IsEmpty())
		{
			TextSegmentContainers[i]->SetVisibility(EVisibility::Collapsed);
		}
	}

	// StreamingResponse intentionally NOT reset here — OnClaudeResponse reads it after this returns
	StreamingTextBlock.Reset();
	StreamingContentBox.Reset();
	CurrentSegmentText.Empty();
	ToolCallStatusLabels.Empty();
	ToolCallResultTexts.Empty();
	ToolCallExpandables.Empty();
	ToolCallNames.Empty();
	AllTextSegments.Empty();
	TextSegmentBlocks.Empty();
	TextSegmentContainers.Empty();
	ToolGroupExpandArea.Reset();
	ToolGroupInnerBox.Reset();
	ToolGroupSummaryText.Reset();
	ToolGroupCount = 0;
	ToolGroupDoneCount = 0;
	ToolGroupCallIds.Empty();
}

void SClaudeEditorWidget::HandleToolUseEvent(const FClaudeStreamEvent& Event)
{
	if (!StreamingContentBox.IsValid())
	{
		return;
	}

	StreamingToolCallCount++;

	// Tool name is stored by call id so the matching tool_result event can look it back up
	ToolCallNames.Add(Event.ToolCallId, Event.ToolName);

	FString DisplayName = GetDisplayToolName(Event.ToolName);

	// Consecutive tool calls (no intervening text) merge into the same expandable group
	bool bIsConsecutive = CurrentSegmentText.IsEmpty() && ToolGroupInnerBox.IsValid();

	if (!bIsConsecutive)
	{
		// Freeze the current text segment before starting a new tool group
		AllTextSegments.Add(CurrentSegmentText);
		CurrentSegmentText.Empty();

		if (AllTextSegments.Last().IsEmpty() && TextSegmentContainers.Num() > 0)
		{
			TextSegmentContainers.Last()->SetVisibility(EVisibility::Collapsed);
		}

		ToolGroupCount = 0;
		ToolGroupDoneCount = 0;
		ToolGroupCallIds.Empty();

		StreamingContentBox->AddSlot()
		.AutoHeight()
		.Padding(0, 3, 0, 3)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
			.BorderBackgroundColor(FClaudeTheme::Surface())
			.Padding(FMargin(4.0f, 2.0f))
			[
				SAssignNew(ToolGroupExpandArea, SExpandableArea)
				.InitiallyCollapsed(false)
				.HeaderPadding(FMargin(4.0f, 2.0f))
				.HeaderContent()
				[
					SAssignNew(ToolGroupSummaryText, STextBlock)
					.TextStyle(FAppStyle::Get(), "SmallText")
					.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
				]
				.BodyContent()
				[
					SAssignNew(ToolGroupInnerBox, SVerticalBox)
				]
			]
		];

		// New text segment container catches any text that arrives after this tool group
		TSharedPtr<SVerticalBox> NewSegmentContainer;

		StreamingContentBox->AddSlot()
		.AutoHeight()
		[
			SAssignNew(NewSegmentContainer, SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SAssignNew(StreamingTextBlock, STextBlock)
				.Text(FText::GetEmpty())
				.TextStyle(FAppStyle::Get(), "NormalText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextPrimary()))
				.AutoWrapText(true)
			]
		];

		TextSegmentBlocks.Add(StreamingTextBlock);
		TextSegmentContainers.Add(NewSegmentContainer);
	}
	else
	{
		// Consecutive tool - transition from single to grouped display
		if (ToolGroupCount == 1)
		{
			// Collapse the group (was expanded for single tool)
			if (ToolGroupExpandArea.IsValid())
			{
				ToolGroupExpandArea->SetExpanded(false);
			}

			// Show the first tool's inner status label (was hidden for single-tool display)
			if (ToolGroupCallIds.Num() > 0)
			{
				TSharedPtr<STextBlock>* FirstStatusPtr = ToolCallStatusLabels.Find(ToolGroupCallIds[0]);
				if (FirstStatusPtr && FirstStatusPtr->IsValid())
				{
					(*FirstStatusPtr)->SetVisibility(EVisibility::Visible);
				}
			}
		}
	}

	ToolGroupCount++;
	ToolGroupCallIds.Add(Event.ToolCallId);

	TSharedPtr<STextBlock> StatusLabel;
	TSharedPtr<STextBlock> ResultText;
	TSharedPtr<SExpandableArea> ExpandArea;

	ToolGroupInnerBox->AddSlot()
	.AutoHeight()
	.Padding(FMargin(4.0f, 1.0f, 0.0f, 1.0f))
	[
		SNew(SVerticalBox)

		// Tool status line (hidden when single tool - header shows name instead)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SAssignNew(StatusLabel, STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("> %s..."), *DisplayName)))
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
			.Visibility(ToolGroupCount == 1 ? EVisibility::Collapsed : EVisibility::Visible)
		]

		// Result expandable (hidden until result arrives)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SAssignNew(ExpandArea, SExpandableArea)
			.InitiallyCollapsed(true)
			.HeaderContent()
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ToolResult", "Resultado"))
				.TextStyle(FAppStyle::Get(), "SmallText")
				.ColorAndOpacity(FSlateColor(FClaudeTheme::TextFaint()))
			]
			.BodyContent()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
				.BorderBackgroundColor(FClaudeTheme::CodeBg())
				.Padding(FMargin(8.0f, 6.0f))
				[
					SAssignNew(ResultText, STextBlock)
					.Text(FText::GetEmpty())
					.TextStyle(FAppStyle::Get(), "SmallText")
					.ColorAndOpacity(FSlateColor(FClaudeTheme::TextMuted()))
					.AutoWrapText(true)
				]
			]
			.Visibility(EVisibility::Collapsed)
		]
	];

	ToolCallStatusLabels.Add(Event.ToolCallId, StatusLabel);
	ToolCallResultTexts.Add(Event.ToolCallId, ResultText);
	ToolCallExpandables.Add(Event.ToolCallId, ExpandArea);

	UpdateToolGroupSummary();

}
void SClaudeEditorWidget::HandleToolResultEvent(const FClaudeStreamEvent& Event)
{
	const FString* ToolNamePtr = ToolCallNames.Find(Event.ToolCallId);
	FString ToolName = ToolNamePtr ? GetDisplayToolName(*ToolNamePtr) : TEXT("Tool");

	TSharedPtr<STextBlock>* StatusLabelPtr = ToolCallStatusLabels.Find(Event.ToolCallId);
	if (StatusLabelPtr && StatusLabelPtr->IsValid())
	{
		(*StatusLabelPtr)->SetText(FText::Format(LOCTEXT("ToolDone", "✓ {0} concluído"), FText::FromString(ToolName)));
		(*StatusLabelPtr)->SetColorAndOpacity(FSlateColor(FClaudeTheme::Success()));
	}

	// Truncate large tool outputs so the expandable doesn't blow up the widget
	TSharedPtr<STextBlock>* ResultTextPtr = ToolCallResultTexts.Find(Event.ToolCallId);
	if (ResultTextPtr && ResultTextPtr->IsValid())
	{
		FString ResultContent = Event.ToolResultContent;
		if (ResultContent.Len() > 2000)
		{
			ResultContent = ResultContent.Left(2000) + CLAUDE_TEXT("ResultTruncated", "\n... (truncado)");
		}
		(*ResultTextPtr)->SetText(FText::FromString(ResultContent));
	}

	TSharedPtr<SExpandableArea>* ExpandPtr = ToolCallExpandables.Find(Event.ToolCallId);
	if (ExpandPtr && ExpandPtr->IsValid())
	{
		(*ExpandPtr)->SetVisibility(EVisibility::Visible);
	}

	ToolGroupDoneCount++;
	UpdateToolGroupSummary();
	}


void SClaudeEditorWidget::HandleResultEvent(const FClaudeStreamEvent& Event)
{
	if (!StreamingContentBox.IsValid())
	{
		return;
	}

	// Collapse the trailing text block if no text was emitted after the last tool group
	if (CurrentSegmentText.IsEmpty() && TextSegmentContainers.Num() > 0)
	{
		TextSegmentContainers.Last()->SetVisibility(EVisibility::Collapsed);
	}

	float DurationSec = Event.DurationMs / 1000.0f;
	FString StatsText = CLAUDE_TEXT("StatsDone", "Concluído em {0}s", FString::Printf(TEXT("%.1f"), DurationSec));

	if (Event.NumTurns > 0)
	{
		StatsText += Event.NumTurns == 1
			? CLAUDE_TEXT("StatsOneTurn", " | 1 turno")
			: CLAUDE_TEXT("StatsTurns", " | {0} turnos", Event.NumTurns);
	}

	if (Event.TotalCostUsd > 0.0f)
	{
		StatsText += FString::Printf(TEXT(" | $%.4f"), Event.TotalCostUsd);
	}

	LastResultStats = StatsText;

	StreamingContentBox->AddSlot()
	.AutoHeight()
	.Padding(0, 8, 0, 0)
	[
		SNew(STextBlock)
		.Text(FText::FromString(StatsText))
		.TextStyle(FAppStyle::Get(), "SmallText")
		.ColorAndOpacity(FSlateColor(FClaudeTheme::TextFaint()))
	];
}

void SClaudeEditorWidget::HandleRefusalEvent(const FClaudeStreamEvent& Event)
{
	if (!StreamingContentBox.IsValid())
	{
		return;
	}

	FString RefusalMessage = CLAUDE_TEXT("Refused", "Resposta recusada pelo filtro de segurança. Reformule o pedido.");

	StreamingContentBox->AddSlot()
	.AutoHeight()
	.Padding(0, 8, 0, 4)
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.BorderBackgroundColor(FClaudeTheme::ErrorBannerBg())
		.Padding(FMargin(10.0f, 8.0f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(RefusalMessage))
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(FSlateColor(FClaudeTheme::ErrorBannerText()))
			.AutoWrapText(true)
		]
	];
}

FString SClaudeEditorWidget::GetDisplayToolName(const FString& FullToolName)
{
	FString Name = FullToolName;
	// Bridge prefixes every tool with mcp__unrealclaude__unreal_; trim it for the chat label
	Name.RemoveFromStart(TEXT("mcp__unrealclaude__unreal_"));
	return Name;
}

void SClaudeEditorWidget::UpdateToolGroupSummary()
{
	if (!ToolGroupSummaryText.IsValid())
	{
		return;
	}

	if (ToolGroupCount == 1)
	{
		FString DisplayName = TEXT("Tool");
		if (ToolGroupCallIds.Num() > 0)
		{
			const FString* NamePtr = ToolCallNames.Find(ToolGroupCallIds[0]);
			if (NamePtr)
			{
				DisplayName = GetDisplayToolName(*NamePtr);
			}
		}

		if (ToolGroupDoneCount >= 1)
		{
			ToolGroupSummaryText->SetText(FText::Format(
				LOCTEXT("ToolDone", "✓ {0} concluído"), FText::FromString(DisplayName)));
			ToolGroupSummaryText->SetColorAndOpacity(
				FSlateColor(FClaudeTheme::Success()));
		}
		else
		{
			ToolGroupSummaryText->SetText(FText::Format(
				LOCTEXT("ToolRunning", "> Usando {0}..."), FText::FromString(DisplayName)));
		}
	}
	else
	{
		if (ToolGroupDoneCount >= ToolGroupCount)
		{
			ToolGroupSummaryText->SetText(FText::Format(
				LOCTEXT("ToolsDone", "✓ {0} ferramentas concluídas"), ToolGroupCount));
			ToolGroupSummaryText->SetColorAndOpacity(
				FSlateColor(FClaudeTheme::Success()));
		}
		else
		{
			ToolGroupSummaryText->SetText(FText::Format(
				LOCTEXT("ToolsRunning", "> {0} ferramentas ({1}/{0} concluídas)"),
				ToolGroupCount, ToolGroupDoneCount));
		}
	}
}

void SClaudeEditorWidget::ParseCodeFences(const FString& Input, TArray<TPair<FString, bool>>& OutSections)
{
	OutSections.Empty();

	int32 SearchFrom = 0;
	bool bInCodeBlock = false;
	int32 LastSplitPos = 0;

	while (SearchFrom < Input.Len())
	{
		int32 FencePos = Input.Find(TEXT("```"), ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
		if (FencePos == INDEX_NONE)
		{
			break;
		}

		if (!bInCodeBlock)
		{
			// Opening fence - text before it is plain text
			FString PlainText = Input.Mid(LastSplitPos, FencePos - LastSplitPos);
			if (!PlainText.IsEmpty())
			{
				OutSections.Add(TPair<FString, bool>(PlainText, false));
			}

			// Skip past the opening fence line (including language tag)
			int32 LineEnd = Input.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, FencePos + 3);
			if (LineEnd == INDEX_NONE)
			{
				LineEnd = Input.Len();
			}

			LastSplitPos = LineEnd + 1;
			SearchFrom = LastSplitPos;
			bInCodeBlock = true;
		}
		else
		{
			// Closing fence - text before it is code
			FString CodeText = Input.Mid(LastSplitPos, FencePos - LastSplitPos);
			CodeText.TrimEndInline();
			if (!CodeText.IsEmpty())
			{
				OutSections.Add(TPair<FString, bool>(CodeText, true));
			}

			// Skip past the closing fence
			int32 LineEnd = Input.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, FencePos + 3);
			if (LineEnd == INDEX_NONE)
			{
				LastSplitPos = FencePos + 3;
			}
			else
			{
				LastSplitPos = LineEnd + 1;
			}

			SearchFrom = LastSplitPos;
			bInCodeBlock = false;
		}
	}

	// Remaining text after last fence
	if (LastSplitPos < Input.Len())
	{
		FString Remaining = Input.Mid(LastSplitPos);
		if (!Remaining.IsEmpty())
		{
			OutSections.Add(TPair<FString, bool>(Remaining, bInCodeBlock));
		}
	}
}

void SClaudeEditorWidget::ParseAndRenderCodeBlocks()
{
	for (int32 i = 0; i < TextSegmentBlocks.Num() && i < TextSegmentContainers.Num(); ++i)
	{
		TSharedPtr<STextBlock> Block = TextSegmentBlocks[i];
		TSharedPtr<SVerticalBox> Container = TextSegmentContainers[i];

		if (!Block.IsValid() || !Container.IsValid())
		{
			continue;
		}

		FString SegmentText;
		if (i < AllTextSegments.Num())
		{
			SegmentText = AllTextSegments[i];
		}
		else
		{
			SegmentText = Block->GetText().ToString();
		}

		if (!SegmentText.Contains(TEXT("```")))
		{
			continue;
		}

		TArray<TPair<FString, bool>> Sections;
		ParseCodeFences(SegmentText, Sections);

		if (Sections.Num() <= 1)
		{
			continue;
		}

		Container->ClearChildren();

		for (const TPair<FString, bool>& Section : Sections)
		{
			if (Section.Value)
			{
				// Code block: dark background + monospace font
				Container->AddSlot()
				.AutoHeight()
				.Padding(0, 4, 0, 4)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
					.BorderBackgroundColor(FClaudeTheme::CodeBg())
					.Padding(FMargin(10.0f, 8.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Section.Key))
						.Font(FCoreStyle::GetDefaultFontStyle("Mono", SMarkdownWidget::CodeTextSize()))
						.ColorAndOpacity(FSlateColor(FClaudeTheme::CodeText()))
						.AutoWrapText(true)
					]
				];
			}
			else
			{
				Container->AddSlot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Section.Key))
					.TextStyle(&SMarkdownWidget::GetNormalTextStyle())
					.ColorAndOpacity(FSlateColor(FClaudeTheme::TextPrimary()))
					.AutoWrapText(true)
				];
			}
		}
	}
}

void SClaudeEditorWidget::AppendToLastResponse(const FString& Text)
{
	OnClaudeProgress(Text);
}

void SClaudeEditorWidget::RefreshProjectContext()
{
	AddMessage(CLAUDE_TEXT("RefreshingContext", "Atualizando contexto do projeto..."), false);

	FProjectContextManager::Get().RefreshContext();

	FString Summary = FProjectContextManager::Get().GetContextSummary();
	AddMessage(CLAUDE_TEXT("ContextRefreshed", "Contexto do projeto atualizado: {0}", Summary), false);
}

FText SClaudeEditorWidget::GetProjectContextSummary() const
{
	if (FProjectContextManager::Get().HasContext())
	{
		return FText::FromString(FProjectContextManager::Get().GetContextSummary());
	}
	return LOCTEXT("NoContext", "Contexto ainda não coletado");
}

FString SClaudeEditorWidget::GenerateMCPStatusMessage() const
{
	FString StatusMessage = CLAUDE_TEXT("McpHeader", "**Ferramentas do editor (MCP):** ");

	// Check module availability first to avoid race conditions during startup
	if (!FUnrealClaudeModule::IsAvailable())
	{
		StatusMessage += CLAUDE_TEXT("McpNoModule", "❌ módulo não carregado\n");
		return StatusMessage;
	}

	TSharedPtr<FUnrealClaudeMCPServer> MCPServer = FUnrealClaudeModule::Get().GetMCPServer();

	if (!MCPServer.IsValid() || !MCPServer->IsRunning())
	{
		StatusMessage += CLAUDE_TEXT("McpStopped", "❌ servidor MCP parado\n\n⚠️ As ferramentas do editor estão indisponíveis.\n\nComo resolver:\n  • Veja erros de MCP no Output Log\n  • Rode: npm install em Resources/mcp-bridge\n  • Verifique se a porta {0} está livre\n",
			static_cast<int32>(UUnrealClaudeUserSettings::GetMCPServerPort()));
		return StatusMessage;
	}

	TSharedPtr<FMCPToolRegistry> ToolRegistry = MCPServer->GetToolRegistry();
	if (!ToolRegistry.IsValid())
	{
		StatusMessage += CLAUDE_TEXT("McpNoRegistry", "❌ registro de ferramentas não inicializado\n");
		return StatusMessage;
	}

	TArray<FMCPToolInfo> RegisteredTools = ToolRegistry->GetAllTools();

	// Build a set for O(1) lookup instead of N*M Contains scans below
	TSet<FString> RegisteredToolNames;
	for (const FMCPToolInfo& Tool : RegisteredTools)
	{
		RegisteredToolNames.Add(Tool.Name);
	}

	const TArray<FString>& ExpectedTools = UnrealClaudeConstants::MCPServer::ExpectedTools;

	int32 AvailableCount = 0;
	TArray<FString> MissingTools;

	for (const FString& ToolName : ExpectedTools)
	{
		if (RegisteredToolNames.Contains(ToolName))
		{
			AvailableCount++;
		}
		else
		{
			MissingTools.Add(ToolName);
		}
	}

	if (MissingTools.Num() == 0)
	{
		// "User-visible" count reflects what the bridge advertises to MCP clients (12 simple
		// tools + the unreal_ue mega-router + 2 bridge helpers = 15). The other 13 backend
		// handlers are routed through unreal_ue (7 mega tools) or hidden infrastructure
		// (9: task_*, execute_script, cleanup_scripts, get_script_history, run_console_command).
		StatusMessage += CLAUDE_TEXT("McpAllAvailable", "✓ todas disponíveis ({0})\n", AvailableCount);
	}
	else
	{
		StatusMessage += CLAUDE_TEXT("McpSomeAvailable", "⚠️ {0} de {1} disponíveis\n", AvailableCount, ExpectedTools.Num());
		StatusMessage += CLAUDE_TEXT("McpMissing", "\nFaltando:\n");
		for (const FString& ToolName : MissingTools)
		{
			StatusMessage += FString::Printf(TEXT("  ✗ %s\n"), *ToolName);
		}
		StatusMessage += CLAUDE_TEXT("McpSeeLog", "\nVeja o Output Log para detalhes.\n");
	}


	return StatusMessage;
}

bool SClaudeEditorWidget::IsScrolledToBottom() const
{
	if (!ChatScrollBox.IsValid())
	{
		return true;  // Default to true so initial messages scroll to bottom
	}

	float CurrentOffset = ChatScrollBox->GetScrollOffset();
	float EndOffset = ChatScrollBox->GetScrollOffsetOfEnd();

	// "At bottom" tolerance: within 50px of end so slow streaming + sub-pixel rounding don't break stickiness
	return (EndOffset - CurrentOffset) <= 50.0f;
}

void SClaudeEditorWidget::ScrollToEnd()
{
	if (ChatScrollBox.IsValid())
	{
		ChatScrollBox->ScrollToEnd();
	}
}

void SClaudeEditorWidget::FollowNewContent(bool bWasAtBottom)
{
	if (bWasAtBottom)
	{
		ScrollToEnd();
	}
	else
	{
		bHasUnseenMessages = true;
	}
}

#undef LOCTEXT_NAMESPACE
