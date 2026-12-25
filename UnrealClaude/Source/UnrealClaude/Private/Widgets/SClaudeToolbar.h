// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

DECLARE_DELEGATE(FOnToolbarAction)
DECLARE_DELEGATE_OneParam(FOnCheckboxChanged, bool)
DECLARE_DELEGATE_OneParam(FOnToolbarChoiceChanged, const FString&)
DECLARE_DELEGATE_OneParam(FOnConversationAction, const FString& /*ConversationId*/)

/** One selectable option in a toolbar dropdown (model or effort level) */
struct FClaudeToolbarChoice
{
	/** Value passed to the CLI (empty = CLI default) */
	FString Value;
	FText Label;
	FText Tooltip;
};

/**
 * Toolbar widget for Claude Editor (single row):
 * title, authentication status + account menu, new conversation and an overflow menu
 * (context toggles, refresh, restore, clear, view mode) and the help window.
 * Model / effort pickers live in the input composer (see MakeChoicePicker).
 */
class SClaudeToolbar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SClaudeToolbar)
		: _bEngineContextEnabled(true)
		, _bProjectContextEnabled(true)
		, _bRestoreEnabled(false)
		, _bSelectionMode(false)
		, _bCompact(false)
	{}
		SLATE_ATTRIBUTE(bool, bEngineContextEnabled)
		SLATE_ATTRIBUTE(bool, bProjectContextEnabled)
		SLATE_ATTRIBUTE(bool, bRestoreEnabled)
		SLATE_ATTRIBUTE(bool, bSelectionMode)
		/** Narrow layout (panel docked beside Details): shorter labels, account shown as a dot */
		SLATE_ATTRIBUTE(bool, bCompact)
		/** Font buttons are disabled while Claude is replying (resizing rebuilds the chat) */
		SLATE_ATTRIBUTE(bool, bFontButtonsEnabled)
		SLATE_EVENT(FOnCheckboxChanged, OnEngineContextChanged)
		SLATE_EVENT(FOnCheckboxChanged, OnProjectContextChanged)
		SLATE_EVENT(FOnCheckboxChanged, OnSelectionModeChanged)
		SLATE_EVENT(FOnToolbarAction, OnRefreshContext)
		SLATE_EVENT(FOnToolbarAction, OnRestoreSession)
		SLATE_EVENT(FOnToolbarAction, OnNewSession)
		SLATE_EVENT(FOnToolbarAction, OnClear)
		SLATE_EVENT(FOnToolbarAction, OnExport)
		/** A- / A+: size of Claude's text */
		SLATE_EVENT(FOnToolbarAction, OnFontSmaller)
		SLATE_EVENT(FOnToolbarAction, OnFontLarger)
		/** "Histórico" menu: open or delete a saved conversation */
		SLATE_EVENT(FOnConversationAction, OnOpenConversation)
		SLATE_EVENT(FOnConversationAction, OnDeleteConversation)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Models offered in the picker */
	static const TArray<FClaudeToolbarChoice>& GetModelChoices();

	/** Effort levels offered in the picker */
	static const TArray<FClaudeToolbarChoice>& GetEffortChoices();

	/** Label for a value in a choice list (falls back to the raw value) */
	static FText GetChoiceLabel(const TArray<FClaudeToolbarChoice>& Choices, const FString& Value);

	/**
	 * Compact dropdown ("Modelo: Opus") for a choice list.
	 * ProjectDefault: what the empty choice ("Padrão") resolves to, shown as "Padrão do projeto (Opus)" when set.
	 */
	static TSharedRef<SWidget> MakeChoicePicker(const FText& Caption, const FText& Tooltip, const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current,
		FOnToolbarChoiceChanged OnChanged, TAttribute<FString> ProjectDefault = TAttribute<FString>());

private:
	static TSharedRef<SWidget> BuildChoiceMenu(const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current, FOnToolbarChoiceChanged OnChanged);
	TSharedRef<SWidget> BuildAuthMenu() const;
	TSharedRef<SWidget> BuildOverflowMenu() const;
	TSharedRef<SWidget> BuildHistoryMenu() const;

	/** One conversation in the history menu: open on click, "x" deletes */
	TSharedRef<SWidget> MakeConversationRow(const struct FClaudeConversationInfo& Info, bool bIsCurrent) const;

	/** "Assunto desta conversa", "+ Novo assunto..." and "Excluir assunto" */
	void AddTopicActions(class FMenuBuilder& MenuBuilder, const TArray<FString>& Topics) const;

	/** Tighter buttons in the compact layout, so the row fits a panel docked beside Details */
	FMargin GetButtonPadding() const;

	FText GetAuthBadgeText() const;
	FSlateColor GetAuthBadgeColor() const;

	TAttribute<bool> bEngineContextEnabled;
	TAttribute<bool> bProjectContextEnabled;
	TAttribute<bool> bRestoreEnabled;
	TAttribute<bool> bSelectionMode;
	TAttribute<bool> bCompact;
	TAttribute<bool> bFontButtonsEnabled;

	FOnCheckboxChanged OnEngineContextChanged;
	FOnCheckboxChanged OnProjectContextChanged;
	FOnCheckboxChanged OnSelectionModeChanged;
	FOnToolbarAction OnRefreshContext;
	FOnToolbarAction OnRestoreSession;
	FOnToolbarAction OnNewSession;
	FOnToolbarAction OnClear;
	FOnToolbarAction OnExport;
	FOnToolbarAction OnFontSmaller;
	FOnToolbarAction OnFontLarger;
	FOnConversationAction OnOpenConversation;
	FOnConversationAction OnDeleteConversation;
};
