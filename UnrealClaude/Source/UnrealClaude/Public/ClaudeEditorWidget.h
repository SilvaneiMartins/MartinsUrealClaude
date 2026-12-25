// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "IClaudeRunner.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SMultiLineEditableTextBox;
class SScrollBox;
class SVerticalBox;
class SHorizontalBox;
class SClaudeInputArea;
class SExpandableArea;
class SMarkdownWidget;
class STextBlock;
struct FComposerCommandInvocation;
struct FLastChatExchange;
class FConversationTabs;

/**
 * Helper widget that wraps a scroll box and provides right-click drag scrolling
 */
class SRightClickDragBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRightClickDragBox)
	{}
		SLATE_ARGUMENT(TSharedPtr<SScrollBox>, ScrollBox)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual TOptional<EMouseCursor::Type> GetCursor() const override;

private:
	TSharedPtr<SScrollBox> TargetScrollBox;
	bool bIsDragging = false;
	FVector2D DragStartMousePos;
	float DragStartScrollOffset = 0.0f;
};

/** Returns the text that a copy button should place on the clipboard (evaluated at click time) */
DECLARE_DELEGATE_RetVal(FString, FOnGetCopyText)

/**
 * Small "Copy" button that copies a caller-provided string to the clipboard and
 * briefly shows "Copied!" feedback. The text is resolved lazily via OnGetText so it
 * works for content that is still streaming when the button is created.
 */
class SCopyButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SCopyButton)
	{}
		/** Called on click to obtain the text to copy */
		SLATE_EVENT(FOnGetCopyText, OnGetText)
		/** Tooltip (defaults to copying the message) */
		SLATE_ARGUMENT(FText, ToolTip)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	FReply OnCopyClicked();
	EActiveTimerReturnType TickFeedback(double InCurrentTime, float InDeltaTime);

	FOnGetCopyText OnGetTextDelegate;
	TSharedPtr<STextBlock> Label;
	bool bShowingFeedback = false;
	double FeedbackDeadline = 0.0;
};

/**
 * Chat message display widget with optional Markdown rendering
 */
class SChatMessage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SChatMessage)
		: _IsUser(true)
		, _bRenderMarkdown(true)
	{}
		SLATE_ARGUMENT(FString, Message)
		SLATE_ARGUMENT(bool, IsUser)
		SLATE_ARGUMENT(bool, bRenderMarkdown)
		SLATE_ATTRIBUTE(bool, bSelectionMode)
		/** Extra buttons shown beside "Copiar" (e.g. "Editar" / "Regenerar") */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, Actions)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedPtr<SMarkdownWidget> MarkdownWidget;
	bool bUseMarkdown = true;
	TAttribute<bool> bSelectionModeAttr;
};

/**
 * Main Claude chat widget for the editor
 */
class UNREALCLAUDE_API SClaudeEditorWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SClaudeEditorWidget)
	{}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SClaudeEditorWidget();

	/** Tracks the panel width to switch between the wide and compact (docked) layouts */
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/**
	 * Open the chat panel, attach a context chip and suggest a question (used by the error notifications).
	 * The question is only written when the input is empty, so a draft is never lost; nothing is sent.
	 */
	static void AskForHelp(const FString& ContextKey, const FString& Label, const FString& PromptContext, const FString& SuggestedPrompt);

private:
	/** Most recently constructed panel (there is one chat tab) */
	static TWeakPtr<SClaudeEditorWidget> ActiveInstance;

	/** Narrow layout, e.g. docked beside Details */
	bool IsCompact() const { return PanelWidth < 640.0f; }

	/** Last allotted width of the whole panel */
	float PanelWidth = 1000.0f;

	/** UI Construction */
	TSharedRef<SWidget> BuildToolbar();
	TSharedRef<SWidget> BuildChatArea();
	TSharedRef<SWidget> BuildInputArea();
	TSharedRef<SWidget> BuildStatusBar();
	TSharedRef<SWidget> BuildAuthBanner();
	TSharedRef<SWidget> BuildSuggestions();
	TSharedRef<SWidget> BuildTabStrip();

	/** Redraw the conversation tabs (after opening, closing or switching) */
	void RebuildTabStrip();

	/** Show another open conversation; the unsent message stays with its tab */
	void SwitchToTab(int32 Index);

	/** Close a tab; the conversation stays in "Histórico" */
	void CloseTab(int32 Index);

	/** Load the active tab's conversation into the chat and its draft into the composer */
	void ShowActiveTab();

	/** Keep the composer and the retry data with the active tab before showing another one */
	void StoreActiveTab();

	/** The active tab follows the subsystem's current conversation (after clearing or loading in place) */
	void SyncActiveTab();

	/** True (with a notification) while a reply is running: the conversation can't change then */
	bool RefuseWhileReplying() const;

	/** Load / save model, effort and text size (per user, per project) */
	void LoadPreferences();
	void SavePreferences() const;

	/** Turn the engine / project system context on or off (chips and options menu) and save the choice */
	void SetEngineContext(bool bEnabled);
	void SetProjectContext(bool bEnabled);

	/** Grow or shrink Claude's text by Steps (0.1 each) and redraw the chat */
	void ChangeFontScale(int32 Steps);

	/** Display name of the model for the status bar */
	FString GetModelDisplayName() const;
	
	/** Add a message to the chat display */
	void AddMessage(const FString& Message, bool bIsUser);
	
	/** Add streaming response (appends to last assistant message) */
	void AppendToLastResponse(const FString& Text);
	
	/** Send the current input to Claude (or run it, when it is a "/" command) */
	void SendMessage();

	/** Save the conversation as Markdown and show a notification to open it */
	void ExportConversation();

	/** Run a "/" command typed in the composer; the command line is consumed like a sent prompt */
	void RunCommand(const FComposerCommandInvocation& Command);

	/** CLI installed, logged in and idle; otherwise explains why in the chat */
	bool CanStartRequest();

	/** Stream a reply for an already displayed user message */
	void StartRequest(const FString& Prompt, const TArray<FString>& ImagePaths, const FString& DisplayMessage);

	/** "Regenerar": drop the last reply and ask again with the same prompt, context and images */
	void RegenerateLastResponse();

	/** "Editar": drop the last exchange and put its text, images and chips back in the composer */
	void EditLastMessage();

	/** True when the message at MessageHistory[Index] shows the "Editar" (user) or "Regenerar" (Claude) button */
	bool CanRetryMessage(int32 Index, bool bIsUser) const;

	/** "Editar" / "Regenerar" button for the message at MessageHistory[Index] */
	TSharedRef<SWidget> MakeMessageActions(int32 Index, bool bIsUser);

	/** Remove MessageHistory[Index] and everything after it from the chat */
	void RemoveMessagesFrom(int32 Index);

	/** Clear chat history */
	void ClearChat();

	/** Cancel current request */
	void CancelRequest();

	/** Restore previous session context */
	void RestoreSession();

	/** Start a new conversation in a new tab (or in this one, when it has no messages); the composer's text is kept */
	void NewSession();

	/** Empty the chat and start a new conversation in the current tab */
	void StartEmptyConversation(const FString& Notice);

	/** Open a conversation from the "Histórico" menu */
	void OpenConversation(const FString& ConversationId);

	/** Delete a conversation from the "Histórico" menu (asks for confirmation) */
	void DeleteConversation(const FString& ConversationId);

	/** Replace the chat display with the subsystem's current history */
	void ShowLoadedConversation(const FString& Header);
	
	/** Handle response from Claude */
	void OnClaudeResponse(const FString& Response, bool bSuccess);
	
	/** Check if Claude CLI is available */
	bool IsClaudeAvailable() const;
	
	/** Get status text */
	FText GetStatusText() const;

	/** Tokens and cost of the conversation, for the status bar */
	FText GetUsageText() const;
	FText GetUsageTooltip() const;
	
	/** Get status color */
	FSlateColor GetStatusColor() const;
	
private:
	/** Chat message container */
	TSharedPtr<SVerticalBox> ChatMessagesBox;

	/** Scroll box for chat */
	TSharedPtr<SScrollBox> ChatScrollBox;

	/** Input area widget */
	TSharedPtr<SClaudeInputArea> InputArea;

	/** Open conversations and the widget listing them */
	TSharedPtr<FConversationTabs> Tabs;
	TSharedPtr<SHorizontalBox> TabStripBox;

	/** Something arrived below while the user was scrolled up (shows "↓ Novas mensagens") */
	bool bHasUnseenMessages = false;

	/** Stored Claude message widgets for updating selection mode */
	TArray<TSharedPtr<SMarkdownWidget>> ClaudeMessageWidgets;

	/** Stored message texts for rebuilding on mode change; one entry per chat bubble, in order
	 *  (the streaming bubble reserves its entry when it starts) */
	TArray<TPair<FString, bool>> MessageHistory;  // Message text + IsUser flag

	/** Current input text */
	FString CurrentInputText;
	
	/** Is currently waiting for response */
	bool bIsWaitingForResponse = false;

	/** Timestamp when the current streaming request started (FPlatformTime::Seconds) */
	double StreamingStartTime = 0.0;

	/** Number of tool calls observed during current streaming response */
	int32 StreamingToolCallCount = 0;

	/** Final stats from the Result event (persists after streaming ends until next request) */
	FString LastResultStats;

	/** Accumulated streaming response */
	FString StreamingResponse;

	/** Per-bubble copy text for the current streaming response, filled in on finalize.
	 *  Held by shared ref so the streaming bubble's copy button keeps copying its own
	 *  text even after later requests overwrite StreamingResponse. */
	TSharedPtr<FString> StreamingCopyTextRef;

	/** Current streaming message widget (for updating in place) */
	TSharedPtr<STextBlock> StreamingTextBlock;

	/** Inner content box for streaming bubble (holds text segments + tool indicators) */
	TSharedPtr<SVerticalBox> StreamingContentBox;

	/** Text accumulated for the current segment only (reset on each tool use) */
	FString CurrentSegmentText;

	/** Tool call status labels by call ID */
	TMap<FString, TSharedPtr<STextBlock>> ToolCallStatusLabels;

	/** Tool call result text blocks by call ID */
	TMap<FString, TSharedPtr<STextBlock>> ToolCallResultTexts;

	/** Tool call expandable areas by call ID */
	TMap<FString, TSharedPtr<SExpandableArea>> ToolCallExpandables;

	/** Tool names by call ID */
	TMap<FString, FString> ToolCallNames;

	/** All text segments in order (frozen when tool events arrive) */
	TArray<FString> AllTextSegments;

	/** Text block widgets for each segment (for code block post-processing) */
	TArray<TSharedPtr<STextBlock>> TextSegmentBlocks;

	/** Container vertical boxes wrapping each text segment (for code block replacement) */
	TArray<TSharedPtr<SVerticalBox>> TextSegmentContainers;

	/** Current tool group expandable area */
	TSharedPtr<SExpandableArea> ToolGroupExpandArea;

	/** Inner box holding tool entries in current group */
	TSharedPtr<SVerticalBox> ToolGroupInnerBox;

	/** Summary text for current tool group header */
	TSharedPtr<STextBlock> ToolGroupSummaryText;

	/** Number of tools in current group */
	int32 ToolGroupCount = 0;

	/** Number of completed tools in current group */
	int32 ToolGroupDoneCount = 0;

	/** Tool call IDs in current group (for showing/hiding labels on transition) */
	TArray<FString> ToolGroupCallIds;

	/** Include UE context in prompts */
	bool bIncludeEngineContext = true;

	/** Include project context in prompts */
	bool bIncludeProjectContext = true;

	/** Selection mode for Claude responses (true = plain text for copying) */
	bool bSelectionMode = false;

	/** Model passed to --model (empty = CLI default) */
	FString SelectedModel;

	/** Effort passed to --effort (empty = CLI default) */
	FString SelectedEffort;

	/** Resolved model name reported by the CLI for the latest request */
	FString ActiveModelName;

	/** Role label of the streaming bubble (updated with the model name once known) */
	TSharedPtr<STextBlock> StreamingRoleLabel;

	/** Set when the user cancels; the cancelled request's late callbacks are ignored */
	bool bCancelPending = false;

	/** True once the user has sent a message in this conversation (hides the suggestions) */
	bool bHasUserMessages = false;

	/** Last message sent from this panel, for "Editar" / "Regenerar" (null after a new / loaded conversation) */
	TSharedPtr<FLastChatExchange> LastExchange;

	/** MessageHistory entry of the streaming bubble, filled with the reply text on finalize */
	int32 StreamingHistoryIndex = INDEX_NONE;

	/** Handle streaming progress from Claude (legacy, still used for accumulation) */
	void OnClaudeProgress(const FString& PartialOutput);

	/** Handle structured NDJSON stream events from Claude */
	void OnClaudeStreamEvent(const FClaudeStreamEvent& Event);

	/** Reset all streaming and tool tracking state to defaults */
	void ResetStreamingState();

	/** Start a new streaming response message */
	void StartStreamingResponse();

	/** Finalize streaming response */
	void FinalizeStreamingResponse();

	/** Handle a ToolUse stream event (insert tool indicator, start new text segment) */
	void HandleToolUseEvent(const FClaudeStreamEvent& Event);

	/** Handle a ToolResult stream event (update tool indicator with completion + result) */
	void HandleToolResultEvent(const FClaudeStreamEvent& Event);

	/** Handle a Result stream event (append stats footer) */
	void HandleResultEvent(const FClaudeStreamEvent& Event);

	/** Handle a Refusal stream event (display refusal message, reset context) */
	void HandleRefusalEvent(const FClaudeStreamEvent& Event);

	/** Update tool group summary text based on pending/completed state */
	void UpdateToolGroupSummary();

	/** Get display-friendly tool name (strips MCP server prefix) */
	static FString GetDisplayToolName(const FString& FullToolName);

	/** Post-process text segments to render code blocks with monospace styling */
	void ParseAndRenderCodeBlocks();

	/** Parse text into alternating plain/code sections split on triple-backtick fences */
	static void ParseCodeFences(const FString& Input, TArray<TPair<FString, bool>>& OutSections);

	/** Refresh project context */
	void RefreshProjectContext();

	/** Get project context summary for status bar */
	FText GetProjectContextSummary() const;

	/** Generate MCP tool status message for greeting */
	FString GenerateMCPStatusMessage() const;

	/** Rebuild all chat messages with current selection mode */
	void RebuildChatMessages();

	/** Editor theme changed: the messages are rebuilt with the new colors (after the current reply, if any) */
	void HandleThemeChanged(FGuid ThemeId);
	FDelegateHandle ThemeChangedHandle;
	bool bMessagesRebuildPending = false;

	/** Panel language changed: retranslate the greeting and rebuild the messages */
	void HandleLanguageChanged();

	/** Greeting (or install instructions) shown when the panel opens */
	FString MakeWelcomeMessage() const;
	FString WelcomeMessage;

	/** Check if scroll box is at or near the bottom */
	bool IsScrolledToBottom() const;

	/** Scroll to end (use when user was at bottom before content update) */
	void ScrollToEnd();

	/** Call after adding content: follow it when the user was at the bottom, else offer the jump button */
	void FollowNewContent(bool bWasAtBottom);
};
