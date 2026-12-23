// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "EditorSelectionContext.h"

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

	/** Editor selection captured with "Usar seleção" (empty PromptContext when none) */
	const FEditorSelectionSnapshot& GetSelectionContext() const { return SelectionContext; }

	/** Drop the captured selection (chip "x", or after sending) */
	void ClearSelectionContext();

	/** Set focus to the input text box (for IME support) */
	void SetFocusToInputBox();

	/** Remember a sent prompt so it can be recalled with the Up/Down arrows */
	void AddToHistory(const FString& Prompt);

	// Drag and drop: image files are attached; other files, Content Browser assets and Outliner actors
	// are inserted into the text as references Claude can act on
	virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

private:
	/** True if the operation carries files, assets or actors the composer accepts */
	static bool IsSupportedDragDrop(TSharedPtr<FDragDropOperation> Operation);

	/** Insert dropped references at the cursor, one per line when there are several */
	void InsertReferences(const TArray<FString>& References);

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

	/** Snapshot the current level / Content Browser selection as context for the next message */
	FReply HandleUseSelectionClicked();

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

	/** Selection captured by "Usar seleção", sent with the next message */
	FEditorSelectionSnapshot SelectionContext;

	/** True while a supported drag hovers the composer (highlights the frame) */
	bool bIsDragHovering = false;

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
