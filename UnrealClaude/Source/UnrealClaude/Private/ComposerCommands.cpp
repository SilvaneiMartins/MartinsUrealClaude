// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ComposerCommands.h"
#include "Widgets/SClaudeToolbar.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

namespace
{
	/** Name typed for the choice with an empty value (CLI default) */
	const TCHAR* DefaultChoiceToken = TEXT("padrão");

	/** "/name" and the rest of a single line, or false if Text doesn't start with '/' */
	bool SplitCommandLine(const FString& Text, FString& OutName, FString& OutArgs, bool& bOutHasSpace)
	{
		if (!Text.StartsWith(TEXT("/")))
		{
			return false;
		}
		int32 NameEnd = 1;
		while (NameEnd < Text.Len() && !FChar::IsWhitespace(Text[NameEnd]))
		{
			++NameEnd;
		}
		OutName = Text.Mid(1, NameEnd - 1);
		OutArgs = Text.Mid(NameEnd).TrimStartAndEnd();
		bOutHasSpace = NameEnd < Text.Len();
		return true;
	}

	/** Unlike FString::StartsWith, an empty prefix matches everything */
	bool HasPrefix(const FString& Text, const FString& Prefix)
	{
		return Prefix.IsEmpty() || Text.StartsWith(Prefix);
	}

	bool NameStartsWith(const FComposerCommand& Command, const FString& FoldedPrefix)
	{
		if (HasPrefix(FComposerCommands::Fold(Command.Name), FoldedPrefix))
		{
			return true;
		}
		for (const FString& Alias : Command.Aliases)
		{
			if (HasPrefix(FComposerCommands::Fold(Alias), FoldedPrefix))
			{
				return true;
			}
		}
		return false;
	}
}

const TArray<FComposerCommand>& FComposerCommands::GetCommands()
{
	using EArgs = FComposerCommand::EArgs;
	static const TArray<FComposerCommand> Commands = {
		// Help first: "/" + Enter shouldn't wipe the conversation
		{ EComposerCommand::Help, TEXT("ajuda"), { TEXT("help") }, EArgs::None, FString(),
			LOCTEXT("CmdHelp", "Lista os comandos") },
		{ EComposerCommand::Model, TEXT("modelo"), { TEXT("model") }, EArgs::Choice, TEXT("<modelo>"),
			LOCTEXT("CmdModel", "Troca o modelo das próximas mensagens") },
		{ EComposerCommand::Effort, TEXT("esforço"), { TEXT("effort") }, EArgs::Choice, TEXT("<nível>"),
			LOCTEXT("CmdEffort", "Troca o nível de raciocínio") },
		{ EComposerCommand::Capture, TEXT("capturar"), { TEXT("capture"), TEXT("print") }, EArgs::Optional, TEXT("[pergunta]"),
			LOCTEXT("CmdCapture", "Anexa uma captura do viewport; com uma pergunta, já envia") },
		{ EComposerCommand::Log, TEXT("log"), {}, EArgs::None, FString(),
			LOCTEXT("CmdLog", "Anexa os erros e warnings recentes do Output Log") },
		{ EComposerCommand::Selection, TEXT("seleção"), { TEXT("selection") }, EArgs::None, FString(),
			LOCTEXT("CmdSelection", "Anexa os atores e assets selecionados") },
		{ EComposerCommand::Blueprint, TEXT("blueprint"), { TEXT("bp") }, EArgs::None, FString(),
			LOCTEXT("CmdBlueprint", "Anexa um resumo do Blueprint aberto no editor") },
		{ EComposerCommand::ReadOnly, TEXT("somenteleitura"), { TEXT("readonly") }, EArgs::None, FString(),
			LOCTEXT("CmdReadOnly", "Liga ou desliga o modo somente leitura (o Claude só consulta)") },
		{ EComposerCommand::Export, TEXT("exportar"), { TEXT("export") }, EArgs::None, FString(),
			LOCTEXT("CmdExport", "Salva a conversa como Markdown em Saved/UnrealClaude/Exports") },
		{ EComposerCommand::New, TEXT("nova"), { TEXT("new") }, EArgs::None, FString(),
			LOCTEXT("CmdNew", "Começa uma nova conversa em outra aba") },
		{ EComposerCommand::Clear, TEXT("limpar"), { TEXT("clear") }, EArgs::None, FString(),
			LOCTEXT("CmdClear", "Limpa o chat e o contexto da conversa") },
	};
	return Commands;
}

FString FComposerCommands::Fold(const FString& Text)
{
	// Upper-case accented letters are listed too: ToLower isn't guaranteed to handle non-ASCII
	FString Result = Text.ToLower();
	for (TCHAR& Char : Result)
	{
		switch (Char)
		{
		case TEXT('á'): case TEXT('à'): case TEXT('â'): case TEXT('ã'):
		case TEXT('Á'): case TEXT('À'): case TEXT('Â'): case TEXT('Ã'): Char = TEXT('a'); break;
		case TEXT('é'): case TEXT('ê'): case TEXT('É'): case TEXT('Ê'): Char = TEXT('e'); break;
		case TEXT('í'): case TEXT('Í'): Char = TEXT('i'); break;
		case TEXT('ó'): case TEXT('ô'): case TEXT('õ'):
		case TEXT('Ó'): case TEXT('Ô'): case TEXT('Õ'): Char = TEXT('o'); break;
		case TEXT('ú'): case TEXT('ü'): case TEXT('Ú'): case TEXT('Ü'): Char = TEXT('u'); break;
		case TEXT('ç'): case TEXT('Ç'): Char = TEXT('c'); break;
		default: break;
		}
	}
	return Result;
}

const FComposerCommand* FComposerCommands::FindCommand(const FString& NameOrAlias)
{
	const FString Folded = Fold(NameOrAlias);
	for (const FComposerCommand& Command : GetCommands())
	{
		if (Fold(Command.Name) == Folded)
		{
			return &Command;
		}
		for (const FString& Alias : Command.Aliases)
		{
			if (Fold(Alias) == Folded)
			{
				return &Command;
			}
		}
	}
	return nullptr;
}

bool FComposerCommands::Parse(const FString& Text, FComposerCommandInvocation& Out)
{
	FString Name, Args;
	bool bHasSpace = false;
	if (!SplitCommandLine(Text.TrimStartAndEnd(), Name, Args, bHasSpace))
	{
		return false;
	}
	const FComposerCommand* Command = FindCommand(Name);
	if (!Command)
	{
		return false;
	}
	Out.Command = Command;
	Out.Args = Args;
	return true;
}

TArray<TSharedPtr<FComposerCommandSuggestion>> FComposerCommands::Suggest(const FString& Text)
{
	TArray<TSharedPtr<FComposerCommandSuggestion>> Result;

	FString Name, Args;
	bool bHasSpace = false;
	if (Text.Contains(TEXT("\n")) || !SplitCommandLine(Text, Name, Args, bHasSpace))
	{
		return Result;
	}

	if (!bHasSpace)
	{
		// Still typing the name: commands starting with it ("/" alone lists them all)
		const FString Prefix = Fold(Name);
		for (const FComposerCommand& Command : GetCommands())
		{
			if (!NameStartsWith(Command, Prefix))
			{
				continue;
			}
			TSharedPtr<FComposerCommandSuggestion> Row = MakeShared<FComposerCommandSuggestion>();
			Row->Label = TEXT("/") + Command.Name + (Command.ArgsHint.IsEmpty() ? FString() : TEXT(" ") + Command.ArgsHint);
			Row->Detail = Command.Description.ToString();
			Row->Completion = TEXT("/") + Command.Name + (Command.Args == FComposerCommand::EArgs::None ? TEXT("") : TEXT(" "));
			Row->RunText = Command.Args == FComposerCommand::EArgs::Choice ? FString() : TEXT("/") + Command.Name;
			Result.Add(Row);
		}
		return Result;
	}

	// Typing the argument: only choice commands have something to list
	const FComposerCommand* Command = FindCommand(Name);
	const TArray<FClaudeToolbarChoice>* Choices = Command ? GetChoices(Command->Id) : nullptr;
	if (!Choices)
	{
		return Result;
	}
	const FString Prefix = Fold(Args);
	for (const FClaudeToolbarChoice& Choice : *Choices)
	{
		const FString Token = GetChoiceToken(Choice);
		if (!HasPrefix(Fold(Token), Prefix) && !HasPrefix(Fold(Choice.Label.ToString()), Prefix))
		{
			continue;
		}
		TSharedPtr<FComposerCommandSuggestion> Row = MakeShared<FComposerCommandSuggestion>();
		Row->Label = Token;
		Row->Detail = Choice.Tooltip.IsEmpty() ? Choice.Label.ToString() : FString::Printf(TEXT("%s · %s"), *Choice.Label.ToString(), *Choice.Tooltip.ToString());
		Row->Completion = FString::Printf(TEXT("/%s %s"), *Command->Name, *Token);
		Row->RunText = Row->Completion;
		Row->bIsChoice = true;
		Result.Add(Row);
	}
	return Result;
}

const TArray<FClaudeToolbarChoice>* FComposerCommands::GetChoices(EComposerCommand Id)
{
	switch (Id)
	{
	case EComposerCommand::Model:
		return &SClaudeToolbar::GetModelChoices();
	case EComposerCommand::Effort:
		return &SClaudeToolbar::GetEffortChoices();
	default:
		return nullptr;
	}
}

FString FComposerCommands::GetChoiceToken(const FClaudeToolbarChoice& Choice)
{
	return Choice.Value.IsEmpty() ? FString(DefaultChoiceToken) : Choice.Value;
}

bool FComposerCommands::ResolveChoice(const TArray<FClaudeToolbarChoice>& Choices, const FString& Arg, FString& OutValue)
{
	const FString Folded = Fold(Arg.TrimStartAndEnd());
	if (Folded.IsEmpty())
	{
		return false;
	}

	// Exact value or label first ("default" is the CLI's own word for it)
	for (const FClaudeToolbarChoice& Choice : Choices)
	{
		if (Folded == Fold(GetChoiceToken(Choice)) || Folded == Fold(Choice.Label.ToString())
			|| (Choice.Value.IsEmpty() && Folded == TEXT("default")))
		{
			OutValue = Choice.Value;
			return true;
		}
	}

	// Then a prefix that only one choice has ("son" -> sonnet)
	const FClaudeToolbarChoice* Match = nullptr;
	for (const FClaudeToolbarChoice& Choice : Choices)
	{
		if (Fold(GetChoiceToken(Choice)).StartsWith(Folded) || Fold(Choice.Label.ToString()).StartsWith(Folded))
		{
			if (Match)
			{
				return false;
			}
			Match = &Choice;
		}
	}
	if (Match)
	{
		OutValue = Match->Value;
		return true;
	}
	return false;
}

FString FComposerCommands::DescribeChoices(const TArray<FClaudeToolbarChoice>& Choices)
{
	TArray<FString> Tokens;
	for (const FClaudeToolbarChoice& Choice : Choices)
	{
		Tokens.Add(GetChoiceToken(Choice));
	}
	return FString::Join(Tokens, TEXT(", "));
}

FString FComposerCommands::MakeHelpText()
{
	FString Help = TEXT("**Comandos** (digite `/` na caixa de mensagem para ver a lista):\n\n");
	for (const FComposerCommand& Command : GetCommands())
	{
		Help += FString::Printf(TEXT("• `/%s%s` — %s\n"),
			*Command.Name,
			Command.ArgsHint.IsEmpty() ? TEXT("") : *(TEXT(" ") + Command.ArgsHint),
			*Command.Description.ToString());
		if (const TArray<FClaudeToolbarChoice>* Choices = GetChoices(Command.Id))
		{
			Help += FString::Printf(TEXT("    opções: %s\n"), *DescribeChoices(*Choices));
		}
	}
	Help += TEXT("\nOs comandos rodam no editor e não são enviados ao Claude.");
	return Help;
}

#undef LOCTEXT_NAMESPACE
