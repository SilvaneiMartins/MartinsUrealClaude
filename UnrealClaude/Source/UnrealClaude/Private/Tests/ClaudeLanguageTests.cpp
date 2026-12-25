// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the panel language: every text in the source is translated and up to date, and switching languages
 * changes texts that already exist. Each test goes back to the language of the user settings.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeLanguage.h"
#include "ClaudeHelp.h"
#include "ComposerCommands.h"
#include "Widgets/SClaudeToolbar.h"
#include "ClaudeSessionManager.h"
#include "UnrealClaudeSettings.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Internationalization/Regex.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FClaudeLanguageSpec,
	"UnrealClaude.Language",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	/** The {0}, {1}... of a text, sorted and without repetition */
	static FString Placeholders(const FString& Text)
	{
		TSet<FString> Found;
		FRegexMatcher Matcher(FRegexPattern(TEXT("\\{[0-9]\\}")), Text);
		while (Matcher.FindNext())
		{
			Found.Add(Matcher.GetCaptureGroup(0));
		}
		TArray<FString> Sorted = Found.Array();
		Sorted.Sort();
		return FString::Join(Sorted, TEXT(""));
	}

	static FString Unescape(const FString& Literal)
	{
		FString Result;
		for (int32 i = 0; i < Literal.Len(); ++i)
		{
			if (Literal[i] == TEXT('\\') && i + 1 < Literal.Len())
			{
				++i;
				Result += Literal[i] == TEXT('n') ? TEXT('\n') : Literal[i];
			}
			else
			{
				Result += Literal[i];
			}
		}
		return Result;
	}

END_DEFINE_SPEC(FClaudeLanguageSpec)

void FClaudeLanguageSpec::Define()
{
	AfterEach([]()
	{
		FClaudeLanguage::Apply(GetDefault<UUnrealClaudeUserSettings>()->PanelLanguage);
	});

	It("has unique keys, both languages and the same placeholders", [this]()
	{
		TSet<FString> Keys;
		for (const FClaudeTextEntry& Entry : FClaudeLanguage::GetTexts())
		{
			const FString Key(Entry.Key);
			TestFalse(FString::Printf(TEXT("unique: %s"), *Key), Keys.Contains(Key));
			Keys.Add(Key);
			TestFalse(FString::Printf(TEXT("translated: %s"), *Key), FString(Entry.English).IsEmpty());
			TestEqual(FString::Printf(TEXT("placeholders: %s"), *Key), Placeholders(Entry.English), Placeholders(Entry.Portuguese));
		}
	});

	It("covers every text of the source code", [this]()
	{
		TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("UnrealClaude"));
		const FString SourceDir = Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Source")) : FString();
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *SourceDir, TEXT("*.cpp"), true, false);
		IFileManager::Get().FindFilesRecursive(Files, *SourceDir, TEXT("*.h"), true, false, false);
		if (Files.Num() == 0)
		{
			return;  // Packaged without source
		}

		TMap<FString, FString> Table;
		for (const FClaudeTextEntry& Entry : FClaudeLanguage::GetTexts())
		{
			Table.Add(Entry.Key, Entry.Portuguese);
		}

		const FRegexPattern Pattern(TEXT("\\b(?:NSLOCTEXT\\(\\s*\"UnrealClaude\",|LOCTEXT\\(|CLAUDE_TEXT\\()\\s*\"((?:[^\"\\\\]|\\\\.)*)\"\\s*,\\s*\"((?:[^\"\\\\]|\\\\.)*)\""));
		TSet<FString> Used;
		for (const FString& File : Files)
		{
			if (File.Contains(TEXT("/Tests/")) || File.Contains(TEXT("ClaudeLanguage")))
			{
				continue;
			}
			FString Source;
			FFileHelper::LoadFileToString(Source, *File);
			FRegexMatcher Matcher(Pattern, Source);
			while (Matcher.FindNext())
			{
				const FString Key = Matcher.GetCaptureGroup(1);
				Used.Add(Key);
				const FString* Portuguese = Table.Find(Key);
				if (TestNotNull(FString::Printf(TEXT("in ClaudeLanguageTexts.cpp: %s"), *Key), Portuguese))
				{
					TestTrue(FString::Printf(TEXT("Portuguese column up to date: %s"), *Key),
						Portuguese->Equals(Unescape(Matcher.GetCaptureGroup(2)), ESearchCase::CaseSensitive));
				}
			}
		}
		TestTrue(TEXT("texts found"), Used.Num() > 500);
		for (const TPair<FString, FString>& Entry : Table)
		{
			TestTrue(FString::Printf(TEXT("still used: %s"), *Entry.Key), Used.Contains(Entry.Key));
		}
	});

	It("switches texts that already exist, in both directions", [this]()
	{
		FClaudeLanguage::Apply(EClaudePanelLanguage::Portuguese);
		const FText Send = NSLOCTEXT("UnrealClaude", "Send", "Enviar");
		const FText Formatted = FText::Format(NSLOCTEXT("UnrealClaude", "CharCount", "{0} caracteres"), 7);
		TestEqual(TEXT("Portuguese"), Send.ToString(), FString(TEXT("Enviar")));

		FClaudeLanguage::Apply(EClaudePanelLanguage::English);
		TestEqual(TEXT("English"), Send.ToString(), FString(TEXT("Send")));
		TestEqual(TEXT("formatted text"), Formatted.ToString(), FString(TEXT("7 characters")));
		TestEqual(TEXT("string"), CLAUDE_TEXT("Actors", "{0} atores", 1234), FString(TEXT("1234 actors")));

		FClaudeLanguage::Apply(EClaudePanelLanguage::Portuguese);
		TestEqual(TEXT("back to Portuguese"), Send.ToString(), FString(TEXT("Enviar")));
	});

	It("keeps the language when the engine reloads its translations", [this]()
	{
		FClaudeLanguage::Apply(EClaudePanelLanguage::English);
		FTextLocalizationManager::Get().RefreshResources();
		FTextLocalizationManager::Get().WaitForAsyncTasks();
		TestEqual(TEXT("English"), NSLOCTEXT("UnrealClaude", "Send", "Enviar").ToString(), FString(TEXT("Send")));

		FClaudeLanguage::Apply(EClaudePanelLanguage::Portuguese);
		FTextLocalizationManager::Get().RefreshResources();
		FTextLocalizationManager::Get().WaitForAsyncTasks();
		TestEqual(TEXT("Portuguese"), NSLOCTEXT("UnrealClaude", "Send", "Enviar").ToString(), FString(TEXT("Enviar")));
	});

	It("tells the open windows about the change", [this]()
	{
		int32 Calls = 0;
		const FDelegateHandle Handle = FClaudeLanguage::OnChanged().AddLambda([&Calls]() { ++Calls; });
		FClaudeLanguage::Apply(EClaudePanelLanguage::English);
		FClaudeLanguage::OnChanged().Remove(Handle);
		TestEqual(TEXT("one notification"), Calls, 1);
	});

	It("shows the commands in the panel's language and accepts both", [this]()
	{
		FClaudeLanguage::Apply(EClaudePanelLanguage::English);
		FComposerCommandInvocation Invocation;
		TestTrue(TEXT("Portuguese name"), FComposerCommands::Parse(TEXT("/modelo sonnet"), Invocation) && Invocation.Command->Id == EComposerCommand::Model);
		TestEqual(TEXT("shown in English"), Invocation.Command ? Invocation.Command->Name : FString(), FString(TEXT("model")));
		TestTrue(TEXT("short alias"), FComposerCommands::Parse(TEXT("/bp"), Invocation) && Invocation.Command->Id == EComposerCommand::Blueprint);

		const TArray<FClaudeToolbarChoice>& Models = *FComposerCommands::GetChoices(EComposerCommand::Model);
		TestTrue(TEXT("default choice"), FComposerCommands::DescribeChoices(Models).StartsWith(TEXT("default")));
		FString Value = TEXT("x");
		TestTrue(TEXT("padrão still accepted"), FComposerCommands::ResolveChoice(Models, TEXT("padrão"), Value) && Value.IsEmpty());

		const FString Help = FComposerCommands::MakeHelpText();
		TestTrue(TEXT("help in English"), Help.Contains(TEXT("`/capture [question]`")) && !Help.Contains(TEXT("capturar")));

		int32 Found = 0;
		for (const FClaudeHelpSection& Section : FClaudeHelp::GetSections())
		{
			for (const FClaudeHelpEntry& Entry : Section.Entries)
			{
				Found += Entry.Answer.ToString().Contains(TEXT("`/capture [question]`")) ? 1 : 0;
			}
		}
		TestEqual(TEXT("commands answer in English"), Found, 1);
	});

	It("writes usage totals in the panel's language", [this]()
	{
		FClaudeUsage Usage;
		Usage.InputTokens = 12400;
		Usage.CostUsd = 0.05;
		FClaudeLanguage::Apply(EClaudePanelLanguage::English);
		TestEqual(TEXT("English"), Usage.ToShortString(), FString(TEXT("12.4K tokens · US$ 0.05")));
		FClaudeLanguage::Apply(EClaudePanelLanguage::Portuguese);
		TestEqual(TEXT("Portuguese"), Usage.ToShortString(), FString(TEXT("12,4 mil tokens · US$ 0,05")));
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
