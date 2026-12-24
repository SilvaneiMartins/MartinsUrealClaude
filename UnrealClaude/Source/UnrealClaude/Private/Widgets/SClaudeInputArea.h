// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "EditorSelectionContext.h"
#include "ComposerMentions.h"
#include "ComposerCommands.h"
#include "Widgets/Views/SListView.h"

class SMultiLineEditableTextBox;
class SHorizontalBox;
class SScrollBox;
class SButton;
class SWrapBox;
class SMenuAnchor;
class ITableRow;
class STableViewBase;
class UBlueprint;

/** Extra context sent with the next message, shown as a removable chip above the text */
struct FComposerContextItem
{
	/** Kind of context ("selection", "log", "livecoding", "pie"); adding the same key replaces the chip */
	FString Key;

	/** Chip text, e.g. "Seleção: 3 atores" */
	FString Label;

	/** Markdown block prepended to the prompt */
	FString PromptContext;
};

DECLARE_DELEGATE(FOnInputAction)
DECLARE_DELEGATE_OneParam(FOnTextChangedEvent, const FString&)
DECLARE_DELEGATE_OneParam(FOnImagesChanged, const TArray<FString>&)
DECLARE_DELEGATE_OneParam(FOnContextToggled, bool)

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
		, _bEngineContext(true)
		, _bProjectContext(true)
	{}
		SLATE_ATTRIBUTE(bool, bIsWaiting)
		/** Standing context sent with every message, shown as chips that can be switched off and on */
		SLATE_ATTRIBUTE(bool, bEngineContext)
		SLATE_ATTRIBUTE(bool, bProjectContext)
		SLATE_EVENT(FOnContextToggled, OnEngineContextChanged)
		SLATE_EVENT(FOnContextToggled, OnProjectContextChanged)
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

	/** Context attached for the next message (selection, log errors...) */
	const TArray<FComposerContextItem>& GetContextItems() const { return ContextItems; }

	/** Attach context; an item with the same Key is replaced */
	void AddContextItem(const FComposerContextItem& Item);

	/** Remove the chip with this key */
	void RemoveContextItem(const FString& Key);

	/** Drop all attached context (after sending) */
	void ClearContextItems();

	/** Attach the level / Content Browser selection as a chip (notification when nothing is selected) */
	void UseSelection();

	/** Attach the recent Output Log errors and warnings as a chip (notification when there are none) */
	void AttachRecentLog();

	/** Attach a capture of the PIE or level viewport as an image. Returns false (with a notification) on failure. */
	bool AttachViewportCapture();

	/** Attach a summary of the Blueprint whose editor was used last. Returns false (with a notification) when none is open. */
	bool AttachOpenBlueprint();

	/** Put back the images and chips of a sent message ("Editar"); images that were cleaned up are skipped */
	void RestoreAttachments(const TArray<FString>& ImagePaths, const TArray<FComposerContextItem>& Items);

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

	// "@" mentions: typing @ followed by a name lists open assets, level actors and project assets;
	// picking one replaces "@name" with the same reference text drag and drop inserts

	/** Look at the word before the caret and open / filter / close the mention list */
	void UpdateMention();

	/** Replace "@query" with the mention's reference */
	void AcceptMention(TSharedPtr<FComposerMention> Mention);

	void CloseMention();
	bool IsMentionOpen() const;

	/** Move the highlighted entry (-1 up, +1 down) */
	void MoveMentionSelection(int32 Direction);

	TSharedRef<ITableRow> GenerateMentionRow(TSharedPtr<FComposerMention> Mention, const TSharedRef<STableViewBase>& OwnerTable);

	// "/" commands: while the whole input is "/name..." on one line, list matching commands (then the
	// choices of /modelo and /esforço). Enter runs the command through OnSend; Tab only completes it

	/** Open / filter / close the command list from the current text */
	void UpdateCommandList();

	/** Put the row's text in the box; when bRun and the row is runnable, send it right away */
	void AcceptCommand(TSharedPtr<FComposerCommandSuggestion> Suggestion, bool bRun);

	void CloseCommandList();
	bool IsCommandListOpen() const;
	void MoveCommandSelection(int32 Direction);

	TSharedRef<ITableRow> GenerateCommandRow(TSharedPtr<FComposerCommandSuggestion> Suggestion, const TSharedRef<STableViewBase>& OwnerTable);

	/** Row layout shared by the "@" and "/" lists: colored tag, main text, optional detail line */
	static TSharedRef<SWidget> MakePopupRowContent(const FText& TagText, const FLinearColor& TagColor, const FString& Label, const FString& Detail, bool bDimmed);

	/** Replace the text and put the caret at the end */
	void SetTextAndMoveCaretToEnd(const FString& NewText);

	/** Input lines without carriage returns (caret offsets are per line) */
	TArray<FString> GetInputLines() const;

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

	/** Attach the recent Output Log errors and warnings as context for the next message */
	FReply HandleAttachLogClicked();

	/** Rebuild the chip row from ContextItems (plus the "+ Incluir BP_Xyz" suggestion) */
	void RebuildContextChips();

	/**
	 * Chip for standing context: "Label ×" while enabled, a dim "+ Label" while disabled.
	 * Reads Enabled every frame, so toggling from the options menu needs no rebuild.
	 */
	TSharedRef<SWidget> MakeStandingContextChip(const FText& Label, TAttribute<FText> Tooltip, TAttribute<bool> Enabled, FOnContextToggled OnToggled);

	/** Attach the summary of this Blueprint as a chip */
	void AttachBlueprint(UBlueprint* Blueprint);

	/** Follow which Blueprint editor is active, to offer it as context */
	EActiveTimerReturnType PollOpenBlueprint(double InCurrentTime, float InDeltaTime);

	/** Open a file dialog and attach the chosen images */
	FReply HandleAttachImageClicked();

	/** Convert an image on disk to PNG in the screenshots folder and attach it. Returns false (with a notification) on failure. */
	bool AttachImageFromFile(const FString& SourcePath);

	/** Add a PNG that is already in the screenshots folder to the attachments */
	void AddAttachedImage(const FString& SavedPath);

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

	/** Context sent with the next message, one chip each */
	TArray<FComposerContextItem> ContextItems;

	/** Row of context chips above the text input */
	TSharedPtr<SWrapBox> ContextChips;

	/** Blueprint offered by the "+ Incluir" chip (the one whose editor was used last) */
	TWeakObjectPtr<UBlueprint> SuggestedBlueprint;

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

	/** Popup above the text input holding the mention list */
	TSharedPtr<SMenuAnchor> MentionMenu;
	TSharedPtr<SListView<TSharedPtr<FComposerMention>>> MentionList;
	TArray<TSharedPtr<FComposerMention>> MentionItems;
	FComposerMentions MentionSource;

	/** True from the "@" until the mention is accepted or dismissed */
	bool bMentionActive = false;

	/** Where "@query" sits: line, column of '@', column of the caret */
	int32 MentionLine = 0;
	int32 MentionAtColumn = 0;
	int32 MentionCaretColumn = 0;

	/** True while AcceptMention rewrites the text (so the change doesn't reopen the list) */
	bool bApplyingMention = false;

	/** Popup above the text input holding the "/" command list */
	TSharedPtr<SMenuAnchor> CommandMenu;
	TSharedPtr<SListView<TSharedPtr<FComposerCommandSuggestion>>> CommandList;
	TArray<TSharedPtr<FComposerCommandSuggestion>> CommandItems;

	/** True while AcceptCommand rewrites the text */
	bool bApplyingCommand = false;

	TAttribute<bool> bIsWaiting;
	TAttribute<bool> bEngineContext;
	TAttribute<bool> bProjectContext;
	FOnContextToggled OnEngineContextChanged;
	FOnContextToggled OnProjectContextChanged;
	FOnInputAction OnSend;
	FOnInputAction OnCancel;
	FOnTextChangedEvent OnTextChangedDelegate;
	FOnImagesChanged OnImagesChangedDelegate;
};
