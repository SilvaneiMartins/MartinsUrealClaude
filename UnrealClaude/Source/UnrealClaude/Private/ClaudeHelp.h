// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/** One question of the help window; the answer is Markdown */
struct FClaudeHelpEntry
{
	FText Question;
	FText Answer;
};

/** Questions about one part of the plugin */
struct FClaudeHelpSection
{
	FText Title;
	TArray<FClaudeHelpEntry> Entries;
};

/**
 * Questions and answers shown by the "Ajuda" button (see SClaudeHelp).
 * New features of the panel should get an entry here.
 */
class FClaudeHelp
{
public:
	static const TArray<FClaudeHelpSection>& GetSections();

	/** True when every word of Search is in the section title, question or answer, ignoring case and accents (an empty search matches) */
	static bool Matches(const FClaudeHelpSection& Section, const FClaudeHelpEntry& Entry, const FString& Search);
};
