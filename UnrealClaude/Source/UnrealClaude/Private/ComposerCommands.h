// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

struct FClaudeToolbarChoice;

/** Commands typed as "/name" in the composer; they run in the panel instead of going to Claude */
enum class EComposerCommand : uint8
{
	Help,
	New,
	Clear,
	Model,
	Effort,
	Capture,
	Log,
	Selection,
	Blueprint,
	ReadOnly,
	Export
};

struct FComposerCommand
{
	enum class EArgs : uint8
	{
		None,
		/** Free text after the name, e.g. "/capturar o que há de errado?" */
		Optional,
		/** One of GetChoices(), e.g. "/modelo sonnet" */
		Choice
	};

	EComposerCommand Id = EComposerCommand::Help;

	/** Canonical name without the slash, as shown in the list (may have accents: matching ignores them) */
	FString Name;

	/** Other accepted names, e.g. the one of the other language */
	TArray<FString> Aliases;

	EArgs Args = EArgs::None;

	/** Shown after the name in the help, e.g. "<modelo>" */
	FString ArgsHint;

	FText Description;
};

/** A parsed "/name args" line */
struct FComposerCommandInvocation
{
	const FComposerCommand* Command = nullptr;
	FString Args;
};

/** One row of the "/" list */
struct FComposerCommandSuggestion
{
	/** Main text, e.g. "/modelo" or "sonnet" */
	FString Label;

	/** Secondary text (description or choice label) */
	FString Detail;

	/** Text Tab puts in the box, e.g. "/modelo " */
	FString Completion;

	/** Text Enter runs; empty when Enter only completes (commands that need a choice) */
	FString RunText;

	/** True for choice rows (shown with a different tag) */
	bool bIsChoice = false;
};

/**
 * Parsing, suggestions and help text for composer slash commands. Running them is up to the chat panel.
 * Only known names count as commands, so text like "/Game/Maps/Main" is still sent to Claude.
 */
class FComposerCommands
{
public:
	static const TArray<FComposerCommand>& GetCommands();

	/** Command by name or alias, ignoring case and accents */
	static const FComposerCommand* FindCommand(const FString& NameOrAlias);

	/** True if Text (trimmed) is "/name [args]" with a known name */
	static bool Parse(const FString& Text, FComposerCommandInvocation& Out);

	/** Rows for the "/" list while typing Text; empty when the list should stay closed */
	static TArray<TSharedPtr<FComposerCommandSuggestion>> Suggest(const FString& Text);

	/** Choices of a EArgs::Choice command (models, effort levels); null otherwise */
	static const TArray<FClaudeToolbarChoice>* GetChoices(EComposerCommand Id);

	/** What the user types for a choice: its value, or "padrão" / "default" (panel in English) for the default (empty value) */
	static FString GetChoiceToken(const FClaudeToolbarChoice& Choice);

	/**
	 * Choice matching Arg by value or label ("sonnet", "Médio", "medio", "padrão"), or by a prefix
	 * that matches only one choice. False when nothing or more than one choice matches.
	 */
	static bool ResolveChoice(const TArray<FClaudeToolbarChoice>& Choices, const FString& Arg, FString& OutValue);

	/** "padrão, opus, sonnet, ..." */
	static FString DescribeChoices(const TArray<FClaudeToolbarChoice>& Choices);

	/** Markdown list of the commands for "/ajuda" */
	static FString MakeHelpText();

	/** Lowercase without Portuguese accents, for matching */
	static FString Fold(const FString& Text);
};
