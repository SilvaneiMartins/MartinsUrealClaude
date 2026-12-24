// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the composer's "/" commands (FComposerCommands): which text counts as a command,
 * the suggestion list while typing, and matching model / effort choices.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ComposerCommands.h"
#include "Widgets/SClaudeToolbar.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FComposerCommandsSpec,
	"UnrealClaude.Composer.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	/** "a, b, c" */
	FString Labels(const TArray<TSharedPtr<FComposerCommandSuggestion>>& Rows)
	{
		TArray<FString> Result;
		for (const TSharedPtr<FComposerCommandSuggestion>& Row : Rows)
		{
			Result.Add(Row->Label);
		}
		return FString::Join(Result, TEXT(", "));
	}

END_DEFINE_SPEC(FComposerCommandsSpec)

void FComposerCommandsSpec::Define()
{
	Describe(TEXT("Parse"), [this]()
	{
		It("recognizes names and aliases, ignoring case, accents and spaces around", [this]()
		{
			FComposerCommandInvocation Invocation;
			TestTrue(TEXT("/nova"), FComposerCommands::Parse(TEXT("/nova"), Invocation) && Invocation.Command->Id == EComposerCommand::New);
			TestTrue(TEXT("/NEW"), FComposerCommands::Parse(TEXT("  /NEW  "), Invocation) && Invocation.Command->Id == EComposerCommand::New);
			TestTrue(TEXT("/esforco"), FComposerCommands::Parse(TEXT("/esforco alto"), Invocation) && Invocation.Command->Id == EComposerCommand::Effort);
			TestTrue(TEXT("/Seleção"), FComposerCommands::Parse(TEXT("/Seleção"), Invocation) && Invocation.Command->Id == EComposerCommand::Selection);
		});

		It("keeps the arguments, trimmed", [this]()
		{
			FComposerCommandInvocation Invocation;
			TestTrue(TEXT("parsed"), FComposerCommands::Parse(TEXT("/capturar   o que há de errado na luz?  "), Invocation));
			TestEqual(TEXT("args"), Invocation.Args, FString(TEXT("o que há de errado na luz?")));
		});

		It("leaves other text starting with a slash for Claude", [this]()
		{
			FComposerCommandInvocation Invocation;
			TestFalse(TEXT("asset path"), FComposerCommands::Parse(TEXT("/Game/Maps/Main o que tem aqui?"), Invocation));
			TestFalse(TEXT("unknown"), FComposerCommands::Parse(TEXT("/compact"), Invocation));
			TestFalse(TEXT("slash only"), FComposerCommands::Parse(TEXT("/"), Invocation));
			TestFalse(TEXT("no slash"), FComposerCommands::Parse(TEXT("nova"), Invocation));
			TestFalse(TEXT("prefix only"), FComposerCommands::Parse(TEXT("/mod"), Invocation));
		});
	});

	Describe(TEXT("Suggest"), [this]()
	{
		It("lists every command for a lone slash, help first", [this]()
		{
			const TArray<TSharedPtr<FComposerCommandSuggestion>> Rows = FComposerCommands::Suggest(TEXT("/"));
			TestEqual(TEXT("count"), Rows.Num(), FComposerCommands::GetCommands().Num());
			TestTrue(TEXT("help first"), Rows.Num() > 0 && Rows[0]->RunText == TEXT("/ajuda"));
		});

		It("filters by prefix of the name or an alias", [this]()
		{
			const TArray<TSharedPtr<FComposerCommandSuggestion>> Rows = FComposerCommands::Suggest(TEXT("/mo"));
			TestEqual(TEXT("one match"), Rows.Num(), 1);
			if (Rows.Num() == 1)
			{
				TestEqual(TEXT("completion"), Rows[0]->Completion, FString(TEXT("/modelo ")));
				TestTrue(TEXT("Enter only completes a choice command"), Rows[0]->RunText.IsEmpty());
			}
			TestEqual(TEXT("English alias"), FComposerCommands::Suggest(TEXT("/eff")).Num(), 1);
			TestEqual(TEXT("accent-free prefix"), FComposerCommands::Suggest(TEXT("/sele")).Num(), 1);
		});

		It("runs commands without a choice right away", [this]()
		{
			const TArray<TSharedPtr<FComposerCommandSuggestion>> Rows = FComposerCommands::Suggest(TEXT("/cap"));
			if (TestEqual(TEXT("one match"), Rows.Num(), 1))
			{
				TestEqual(TEXT("run"), Rows[0]->RunText, FString(TEXT("/capturar")));
				TestEqual(TEXT("Tab adds a space for the question"), Rows[0]->Completion, FString(TEXT("/capturar ")));
			}
		});

		It("lists the choices after a choice command", [this]()
		{
			TestEqual(TEXT("all models"), FComposerCommands::Suggest(TEXT("/modelo ")).Num(), SClaudeToolbar::GetModelChoices().Num());
			const TArray<TSharedPtr<FComposerCommandSuggestion>> Rows = FComposerCommands::Suggest(TEXT("/modelo so"));
			if (TestEqual(TEXT("sonnet only"), Rows.Num(), 1))
			{
				TestEqual(TEXT("label"), Rows[0]->Label, FString(TEXT("sonnet")));
				TestEqual(TEXT("run"), Rows[0]->RunText, FString(TEXT("/modelo sonnet")));
				TestTrue(TEXT("choice row"), Rows[0]->bIsChoice);
			}
			TestEqual(TEXT("effort by Portuguese label"), Labels(FComposerCommands::Suggest(TEXT("/esforço medio"))), FString(TEXT("medium")));
		});

		It("stays closed for anything that isn't a command being typed", [this]()
		{
			TestEqual(TEXT("asset path"), FComposerCommands::Suggest(TEXT("/Game/Maps")).Num(), 0);
			TestEqual(TEXT("free-text args"), FComposerCommands::Suggest(TEXT("/capturar o que")).Num(), 0);
			TestEqual(TEXT("multi-line"), FComposerCommands::Suggest(TEXT("/modelo\nopus")).Num(), 0);
			TestEqual(TEXT("plain text"), FComposerCommands::Suggest(TEXT("olá")).Num(), 0);
			TestEqual(TEXT("unknown choice"), FComposerCommands::Suggest(TEXT("/modelo xyz")).Num(), 0);
		});
	});

	Describe(TEXT("ResolveChoice"), [this]()
	{
		It("matches values, labels and unique prefixes", [this]()
		{
			const TArray<FClaudeToolbarChoice>& Models = SClaudeToolbar::GetModelChoices();
			const TArray<FClaudeToolbarChoice>& Efforts = SClaudeToolbar::GetEffortChoices();
			FString Value;
			TestTrue(TEXT("value"), FComposerCommands::ResolveChoice(Models, TEXT("opus"), Value) && Value == TEXT("opus"));
			TestTrue(TEXT("label"), FComposerCommands::ResolveChoice(Models, TEXT("Sonnet"), Value) && Value == TEXT("sonnet"));
			TestTrue(TEXT("prefix"), FComposerCommands::ResolveChoice(Models, TEXT("hai"), Value) && Value == TEXT("haiku"));
			TestTrue(TEXT("Portuguese label with accent"), FComposerCommands::ResolveChoice(Efforts, TEXT("Médio"), Value) && Value == TEXT("medium"));
			TestTrue(TEXT("Portuguese label without accent"), FComposerCommands::ResolveChoice(Efforts, TEXT("maximo"), Value) && Value == TEXT("max"));
		});

		It("maps padrão / default to the empty value", [this]()
		{
			const TArray<FClaudeToolbarChoice>& Models = SClaudeToolbar::GetModelChoices();
			FString Value = TEXT("x");
			TestTrue(TEXT("padrão"), FComposerCommands::ResolveChoice(Models, TEXT("padrão"), Value) && Value.IsEmpty());
			Value = TEXT("x");
			TestTrue(TEXT("padrao"), FComposerCommands::ResolveChoice(Models, TEXT("padrao"), Value) && Value.IsEmpty());
			Value = TEXT("x");
			TestTrue(TEXT("default"), FComposerCommands::ResolveChoice(Models, TEXT("default"), Value) && Value.IsEmpty());
		});

		It("rejects unknown and ambiguous text", [this]()
		{
			const TArray<FClaudeToolbarChoice>& Efforts = SClaudeToolbar::GetEffortChoices();
			FString Value;
			TestFalse(TEXT("unknown"), FComposerCommands::ResolveChoice(SClaudeToolbar::GetModelChoices(), TEXT("gpt"), Value));
			TestFalse(TEXT("empty"), FComposerCommands::ResolveChoice(Efforts, TEXT("  "), Value));
			// "m" starts medium, max, Médio, Muito alto, Máximo
			TestFalse(TEXT("ambiguous"), FComposerCommands::ResolveChoice(Efforts, TEXT("m"), Value));
		});
	});

	It("Fold lowercases and strips Portuguese accents", [this]()
	{
		TestEqual(TEXT("fold"), FComposerCommands::Fold(TEXT("Seleção ESFORÇO Máximo")), FString(TEXT("selecao esforco maximo")));
	});
}

#endif
