// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "ClaudeLanguage.generated.h"

/** Languages of the plugin's own texts */
UENUM()
enum class EClaudePanelLanguage : uint8
{
	Portuguese UMETA(DisplayName = "Português (Brasil)"),
	English UMETA(DisplayName = "English")
};

/** One text of the plugin: as written in the source (Portuguese) and its English translation */
struct FClaudeTextEntry
{
	const TCHAR* Key;
	const TCHAR* Portuguese;
	const TCHAR* English;
};

/**
 * Language of the plugin's texts, chosen by the user ("Idioma do painel") instead of following the editor.
 *
 * The source language is Portuguese. Every LOCTEXT (namespace "UnrealClaude") and CLAUDE_TEXT needs an entry in
 * ClaudeLanguageTexts.cpp; the UnrealClaude.Language tests fail when one is missing or outdated.
 */
class UNREALCLAUDE_API FClaudeLanguage
{
public:
	/** Hook the texts into the engine and apply the language of the user settings */
	static void Startup();

	static EClaudePanelLanguage Get();
	static bool IsEnglish() { return Get() == EClaudePanelLanguage::English; }

	/** Show the texts in a language, without saving the choice */
	static void Apply(EClaudePanelLanguage Language);

	/** Apply a language and save it in the user settings */
	static void Choose(EClaudePanelLanguage Language);

	/** Fired after the language changes. FTexts update by themselves; strings built from them don't */
	static FSimpleMulticastDelegate& OnChanged();

	static TConstArrayView<FClaudeTextEntry> GetTexts();

	/** Pattern with {0}, {1}... replaced. Numbers are written without digit grouping */
	template <typename... ArgTypes>
	static FString Format(const FText& Pattern, const ArgTypes&... Args)
	{
		if constexpr (sizeof...(Args) == 0)
		{
			return Pattern.ToString();
		}
		else
		{
			return FText::Format(Pattern, ToArgument(Args)...).ToString();
		}
	}

private:
	static FText ToArgument(const FText& Value) { return Value; }
	static FText ToArgument(const FString& Value) { return FText::FromString(Value); }
	static FText ToArgument(const TCHAR* Value) { return FText::FromString(FString(Value)); }
	static FText ToArgument(int32 Value) { return FText::FromString(FString::FromInt(Value)); }
};

/** FString in the panel's language, for texts that aren't FText (chat messages, prompts): CLAUDE_TEXT("Key", "Texto {0}", Value) */
#define CLAUDE_TEXT(Key, Portuguese, ...) FClaudeLanguage::Format(NSLOCTEXT("UnrealClaude", Key, Portuguese), ##__VA_ARGS__)
