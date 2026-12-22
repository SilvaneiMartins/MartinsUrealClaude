// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Brushes/SlateDynamicImageBrush.h"

class SMultiLineEditableTextBox;
class SHorizontalBox;
class SScrollBox;
class SButton;

DECLARE_DELEGATE(FOnInputAction)
DECLARE_DELEGATE_OneParam(FOnTextChangedEvent, const FString&)
DECLARE_DELEGATE_OneParam(FOnImagesChanged, const TArray<FString>&)

/**
 * Input area widget for Claude Editor
 * Chat-style composer: a rounded box holding the multi-line input, image thumbnails and a footer
 * (paste, caller-provided pickers, send/cancel), with a keyboard hint line underneath
 */
class SClaudeInputArea : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SClaudeInputArea)
		: _bIsWaiting(false)
	{}
		SLATE_ATTRIBUTE(bool, bIsWaiting)
		SLATE_EVENT(FOnInputAction, OnSend)
		SLATE_EVENT(FOnInputAction, OnCancel)
		SLATE_EVENT(FOnTextChangedEvent, OnTextChanged)
		SLATE_EVENT(FOnImagesChanged, OnImagesChanged)
		/** Extra controls shown in the composer footer, left of the send button (e.g. model pickers) */
		SLATE_NAMED_SLOT(FArguments, FooterContent)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Set the input text */
	void SetText(const FString& NewText);

	/** Get the current input text */
	FString GetText() const;

	/** Clear the input */
	void ClearText();

	/** Check if any images are currently attached */
	bool HasAttachedImages() const;

	/** Get the number of attached images */
	int32 GetAttachedImageCount() const;

	/** Get all attached image file paths */
	TArray<FString> GetAttachedImagePaths() const;

	/** Clear all attached images */
	void ClearAttachedImages();

	/** Remove a specific attached image by index */
	void RemoveAttachedImage(int32 Index);

	/** Set focus to the input text box (for IME support) */
	void SetFocusToInputBox();

	/** Remember a sent prompt so it can be recalled with the Up/Down arrows */
	void AddToHistory(const FString& Prompt);

private:
	/** Handle text change */
	void HandleTextChanged(const FText& NewText);

	/** Up/Down history navigation and Escape-to-cancel */
	FReply HandleInputKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent);

	/** Move through prompt history (-1 = older, +1 = newer) */
	void NavigateHistory(int32 Direction);

	/** Handle text committed */
	void HandleTextCommitted(const FText& NewText, ETextCommit::Type CommitType);

	/** Handle paste button click */
	FReply HandlePasteClicked();

	/** Handle send/cancel button click */
	FReply HandleSendCancelClicked();

	/** Try to paste an image from clipboard. Returns true if image was found and attached. */
	bool TryPasteImageFromClipboard();

	/** Handle remove image button click for a specific index */
	FReply HandleRemoveImageClicked(int32 Index);

	/** Open a file dialog and attach the chosen images */
	FReply HandleAttachImageClicked();

	/** Convert an image on disk to PNG in the screenshots folder and attach it. Returns false (with a notification) on failure. */
	bool AttachImageFromFile(const FString& SourcePath);

	/** Small text button used in the composer footer */
	static TSharedRef<SWidget> MakeFooterButton(const FText& Label, const FText& Tooltip, FOnClicked OnClicked);

	/** Rebuild the horizontal thumbnail strip from current attached images */
	void RebuildImagePreviewStrip();

	/** Composer frame brush (outline highlights while the input has focus) */
	const FSlateBrush* GetComposerBrush() const;

	/** Swap the send button between the orange "Enviar" and gray "Parar" styles */
	EActiveTimerReturnType SyncSendButtonStyle(double InCurrentTime, float InDeltaTime);

	/** Create a dynamic image brush from a PNG file on disk */
	TSharedPtr<FSlateDynamicImageBrush> CreateThumbnailBrush(const FString& FilePath) const;

private:
	TSharedPtr<SMultiLineEditableTextBox> InputTextBox;
	FString CurrentInputText;

	/** Send / stop button (style follows bIsWaiting) */
	TSharedPtr<SButton> SendButton;
	bool bSendButtonShowsStop = false;

	/** Attached image file paths (up to MaxImagesPerMessage) */
	TArray<FString> AttachedImagePaths;

	/** Horizontal thumbnail strip container */
	TSharedPtr<SHorizontalBox> ImagePreviewStrip;

	/** Dynamic brushes for thumbnails (must outlive the SImage widgets) */
	TArray<TSharedPtr<FSlateDynamicImageBrush>> ThumbnailBrushes;

	/** Timestamp of last text change (used to detect IME composition confirmation) */
	double LastTextChangeTime = 0.0;

	/** Folder the image picker opened last (session only) */
	FString LastImageDirectory;

	/** Previously sent prompts, oldest first */
	TArray<FString> PromptHistory;

	/** Entry currently shown from PromptHistory, INDEX_NONE while editing a fresh draft */
	int32 HistoryIndex = INDEX_NONE;

	/** Draft that was in the box before history navigation started */
	FString HistoryDraft;

	/** True while SetText is applying a history entry (so it doesn't reset navigation) */
	bool bApplyingHistory = false;

	TAttribute<bool> bIsWaiting;
	FOnInputAction OnSend;
	FOnInputAction OnCancel;
	FOnTextChangedEvent OnTextChangedDelegate;
	FOnImagesChanged OnImagesChangedDelegate;
};
