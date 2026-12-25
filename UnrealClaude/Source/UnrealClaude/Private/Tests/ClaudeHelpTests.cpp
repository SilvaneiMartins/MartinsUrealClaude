// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "Ajuda" window: complete questions and answers, every "/" command documented,
 * search, and the accordion widget.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeHelp.h"
#include "ComposerCommands.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SClaudeHelp.h"
#include "Widgets/SMarkdownWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FClaudeHelpSpec,
	"UnrealClaude.Help",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	/** Questions matching a search */
	TArray<FString> Find(const FString& Search)
	{
		TArray<FString> Result;
		for (const FClaudeHelpSection& Section : FClaudeHelp::GetSections())
		{
			for (const FClaudeHelpEntry& Entry : Section.Entries)
			{
				if (FClaudeHelp::Matches(Section, Entry, Search))
				{
					Result.Add(Entry.Question.ToString());
				}
			}
		}
		return Result;
	}

END_DEFINE_SPEC(FClaudeHelpSpec)

void FClaudeHelpSpec::Define()
{
	It("has a unique question and an answer in every entry", [this]()
	{
		TSet<FString> Questions;
		for (const FClaudeHelpSection& Section : FClaudeHelp::GetSections())
		{
			TestTrue(TEXT("section with title and entries"), !Section.Title.IsEmpty() && Section.Entries.Num() > 0);
			for (const FClaudeHelpEntry& Entry : Section.Entries)
			{
				const FString Question = Entry.Question.ToString();
				TestFalse(FString::Printf(TEXT("unique: %s"), *Question), Questions.Contains(Question));
				Questions.Add(Question);
				TestFalse(FString::Printf(TEXT("answered: %s"), *Question), Entry.Answer.IsEmpty());
				TestTrue(FString::Printf(TEXT("renders: %s"), *Question), SMarkdownWidget::ParseMarkdown(Entry.Answer.ToString()).Num() > 0);
			}
		}
	});

	It("documents every slash command", [this]()
	{
		for (const FComposerCommand& Command : FComposerCommands::GetCommands())
		{
			TestTrue(Command.Name, Find(TEXT("/") + Command.Name).Num() > 0);
		}
	});

	It("searches all words, ignoring case and accents", [this]()
	{
		const int32 Total = Find(FString()).Num();
		TestEqual(TEXT("blank search lists everything"), Find(TEXT("   ")).Num(), Total);
		TestTrue(TEXT("no accents"), Find(TEXT("APROVACAO botoes")).Contains(TEXT("Qual a diferença entre os botões de aprovação?")));
		TestEqual(TEXT("every word is required"), Find(TEXT("aprovação xyzinexistente")).Num(), 0);
	});

	It("filters the accordion", [this]()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}
		TSharedRef<SClaudeHelp> Help = SNew(SClaudeHelp);
		TestEqual(TEXT("all listed"), Help->GetVisibleCount(), Find(FString()).Num());
		Help->SetSearch(TEXT("niagara"));
		TestEqual(TEXT("filtered"), Help->GetVisibleCount(), Find(TEXT("niagara")).Num());
		Help->SetSearch(TEXT("xyzinexistente"));
		TestEqual(TEXT("nothing"), Help->GetVisibleCount(), 0);
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
