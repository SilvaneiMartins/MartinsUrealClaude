// Copyright Silvanei Martins. Todos os direitos reservados.

#include "SClaudeInputArea.h"
#include "ClipboardImageUtils.h"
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

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace ClaudeComposerStyle
{
	// Claude-orange accent used for the send button and the focused composer outline
	const FLinearColor Accent(0.85f, 0.47f, 0.34f, 1.0f);
	const FLinearColor Fill(0.075f, 0.075f, 0.085f, 1.0f);

	const FSlateBrush* FrameBrush(bool bFocused)
	{
		static const FSlateRoundedBoxBrush Idle(Fill, 10.0f, FLinearColor(0.22f, 0.22f, 0.25f, 1.0f), 1.0f);
		static const FSlateRoundedBoxBrush Focused(Fill, 10.0f, Accent, 1.0f);
		return bFocused ? &Focused : &Idle;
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

	const FButtonStyle& RoundButton(bool bPrimary)
	{
		auto Make = [](const FLinearColor& Base)
		{
			FButtonStyle Result = FAppStyle::Get().GetWidgetStyle<FButtonStyle>("Button");
			Result.SetNormal(FSlateRoundedBoxBrush(Base, 8.0f))
				.SetHovered(FSlateRoundedBoxBrush(Base * 1.15f, 8.0f))
				.SetPressed(FSlateRoundedBoxBrush(Base * 0.85f, 8.0f))
				.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.2f, 0.2f, 0.22f, 1.0f), 8.0f))
				.SetNormalPadding(FMargin(14.0f, 5.0f))
				.SetPressedPadding(FMargin(14.0f, 6.0f, 14.0f, 4.0f));
			return Result;
		};
		static const FButtonStyle Primary = Make(Accent);
		static const FButtonStyle Secondary = Make(FLinearColor(0.32f, 0.32f, 0.36f, 1.0f));
		return bPrimary ? Primary : Secondary;
	}
}

void SClaudeInputArea::Construct(const FArguments& InArgs)
{
	bIsWaiting = InArgs._bIsWaiting;
	OnSend = InArgs._OnSend;
	OnCancel = InArgs._OnCancel;
	OnTextChangedDelegate = InArgs._OnTextChanged;
	OnImagesChangedDelegate = InArgs._OnImagesChanged;

	const FSlateColor MutedText(FLinearColor(0.5f, 0.5f, 0.55f));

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

				// Footer: paste, caller pickers, char count, send/stop
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)

					// Paste (not focusable to preserve IME state)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.ContentPadding(FMargin(6.0f, 2.0f))
						.OnClicked(this, &SClaudeInputArea::HandlePasteClicked)
						.ToolTipText(LOCTEXT("PasteTip", "Colar texto ou imagem (print) da área de transferência"))
						.IsFocusable(false)
						[
							SNew(STextBlock)
							.Text(LOCTEXT("Paste", "+ Colar imagem/texto"))
							.TextStyle(FAppStyle::Get(), "SmallText")
							.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.75f)))
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						InArgs._FooterContent.Widget
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SNullWidget::NullWidget
					]

					// Character count
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0.0f, 0.0f, 8.0f, 0.0f)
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

					// Send / Stop (not focusable to preserve IME state)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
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

		// Keyboard hint under the composer
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f, 4.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ComposerHint", "Enter envia  ·  Shift+Enter quebra linha  ·  seta para cima repete a última mensagem  ·  Esc para a resposta"))
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(MutedText)
		]
	];

	RegisterActiveTimer(0.1f, FWidgetActiveTimerDelegate::CreateSP(this, &SClaudeInputArea::SyncSendButtonStyle));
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
	return ClaudeComposerStyle::FrameBrush(InputTextBox.IsValid() && InputTextBox->HasKeyboardFocus());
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
	OnTextChangedDelegate.ExecuteIfBound(CurrentInputText);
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
		const double CurrentTime = FPlatformTime::Seconds();
		const double TimeSinceLastChange = CurrentTime - LastTextChangeTime;

		// If text changed within 100ms, likely IME composition confirmation - don't send
		if (TimeSinceLastChange < 0.1)
		{
			// IME composition confirmation - reset timestamp and don't send
			LastTextChangeTime = 0.0;
		}
		else if (!CurrentInputText.IsEmpty() && !bIsWaiting.Get())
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

	AttachedImagePaths.Add(SavedPath);
	ThumbnailBrushes.Add(CreateThumbnailBrush(SavedPath));
	RebuildImagePreviewStrip();

	OnImagesChangedDelegate.ExecuteIfBound(AttachedImagePaths);
	return true;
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
					.ToolTipText(LOCTEXT("RemoveImageTip", "Remove this image"))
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
		.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.7f)))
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