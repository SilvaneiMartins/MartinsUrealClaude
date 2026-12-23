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
 * (context toggles, refresh, restore, clear, view mode).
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
		SLATE_EVENT(FOnCheckboxChanged, OnEngineContextChanged)
		SLATE_EVENT(FOnCheckboxChanged, OnProjectContextChanged)
		SLATE_EVENT(FOnCheckboxChanged, OnSelectionModeChanged)
		SLATE_EVENT(FOnToolbarAction, OnRefreshContext)
		SLATE_EVENT(FOnToolbarAction, OnRestoreSession)
		SLATE_EVENT(FOnToolbarAction, OnNewSession)
		SLATE_EVENT(FOnToolbarAction, OnClear)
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

	/** Compact dropdown ("Modelo: Opus") for a choice list */
	static TSharedRef<SWidget> MakeChoicePicker(const FText& Caption, const FText& Tooltip, const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current, FOnToolbarChoiceChanged OnChanged);

private:
	static TSharedRef<SWidget> BuildChoiceMenu(const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current, FOnToolbarChoiceChanged OnChanged);
	TSharedRef<SWidget> BuildAuthMenu() const;
	TSharedRef<SWidget> BuildOverflowMenu() const;
	TSharedRef<SWidget> BuildHistoryMenu() const;

	FText GetAuthBadgeText() const;
	FSlateColor GetAuthBadgeColor() const;

	TAttribute<bool> bEngineContextEnabled;
	TAttribute<bool> bProjectContextEnabled;
	TAttribute<bool> bRestoreEnabled;
	TAttribute<bool> bSelectionMode;
	TAttribute<bool> bCompact;

	FOnCheckboxChanged OnEngineContextChanged;
	FOnCheckboxChanged OnProjectContextChanged;
	FOnCheckboxChanged OnSelectionModeChanged;
	FOnToolbarAction OnRefreshContext;
	FOnToolbarAction OnRestoreSession;
	FOnToolbarAction OnNewSession;
	FOnToolbarAction OnClear;
	FOnConversationAction OnOpenConversation;
	FOnConversationAction OnDeleteConversation;
};
