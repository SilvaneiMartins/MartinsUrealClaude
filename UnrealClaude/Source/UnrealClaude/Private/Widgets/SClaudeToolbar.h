// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

DECLARE_DELEGATE(FOnToolbarAction)
DECLARE_DELEGATE_OneParam(FOnCheckboxChanged, bool)
DECLARE_DELEGATE_OneParam(FOnToolbarChoiceChanged, const FString&)

/** One selectable option in a toolbar dropdown (model or effort level) */
struct FClaudeToolbarChoice
{
	/** Value passed to the CLI (empty = CLI default) */
	FString Value;
	FText Label;
	FText Tooltip;
};

/**
 * Toolbar widget for Claude Editor
 * Row 1: title, authentication status and account menu.
 * Row 2: model / effort pickers, new conversation and an overflow menu
 *        (context toggles, refresh, restore, clear, view mode).
 */
class SClaudeToolbar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SClaudeToolbar)
		: _bEngineContextEnabled(true)
		, _bProjectContextEnabled(true)
		, _bRestoreEnabled(false)
		, _bSelectionMode(false)
	{}
		SLATE_ATTRIBUTE(bool, bEngineContextEnabled)
		SLATE_ATTRIBUTE(bool, bProjectContextEnabled)
		SLATE_ATTRIBUTE(bool, bRestoreEnabled)
		SLATE_ATTRIBUTE(bool, bSelectionMode)
		SLATE_ATTRIBUTE(FString, SelectedModel)
		SLATE_ATTRIBUTE(FString, SelectedEffort)
		SLATE_EVENT(FOnCheckboxChanged, OnEngineContextChanged)
		SLATE_EVENT(FOnCheckboxChanged, OnProjectContextChanged)
		SLATE_EVENT(FOnCheckboxChanged, OnSelectionModeChanged)
		SLATE_EVENT(FOnToolbarChoiceChanged, OnModelChanged)
		SLATE_EVENT(FOnToolbarChoiceChanged, OnEffortChanged)
		SLATE_EVENT(FOnToolbarAction, OnRefreshContext)
		SLATE_EVENT(FOnToolbarAction, OnRestoreSession)
		SLATE_EVENT(FOnToolbarAction, OnNewSession)
		SLATE_EVENT(FOnToolbarAction, OnClear)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Models offered in the picker */
	static const TArray<FClaudeToolbarChoice>& GetModelChoices();

	/** Effort levels offered in the picker */
	static const TArray<FClaudeToolbarChoice>& GetEffortChoices();

	/** Label for a value in a choice list (falls back to the raw value) */
	static FText GetChoiceLabel(const TArray<FClaudeToolbarChoice>& Choices, const FString& Value);

private:
	TSharedRef<SWidget> BuildChoiceMenu(const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current, FOnToolbarChoiceChanged OnChanged) const;
	TSharedRef<SWidget> BuildAuthMenu() const;
	TSharedRef<SWidget> BuildOverflowMenu() const;

	FText GetAuthBadgeText() const;
	FSlateColor GetAuthBadgeColor() const;

	TAttribute<bool> bEngineContextEnabled;
	TAttribute<bool> bProjectContextEnabled;
	TAttribute<bool> bRestoreEnabled;
	TAttribute<bool> bSelectionMode;
	TAttribute<FString> SelectedModel;
	TAttribute<FString> SelectedEffort;

	FOnCheckboxChanged OnEngineContextChanged;
	FOnCheckboxChanged OnProjectContextChanged;
	FOnCheckboxChanged OnSelectionModeChanged;
	FOnToolbarChoiceChanged OnModelChanged;
	FOnToolbarChoiceChanged OnEffortChanged;
	FOnToolbarAction OnRefreshContext;
	FOnToolbarAction OnRestoreSession;
	FOnToolbarAction OnNewSession;
	FOnToolbarAction OnClear;
};
