// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for SMarkdownWidget::ParseInlineFormatting: inline code inside bold / italic must come out as
 * code elements (no visible backticks), with the surrounding text keeping its emphasis.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Widgets/SMarkdownWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FMarkdownInlineSpec,
	"UnrealClaude.Markdown.Inline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	/** "Bold:Use|InlineCode:Foo" for easy comparison */
	FString Describe(const FString& Text)
	{
		TArray<FString> Parts;
		for (const FMarkdownElement& Element : SMarkdownWidget::ParseInlineFormatting(Text))
		{
			const TCHAR* Type = TEXT("?");
			switch (Element.Type)
			{
			case EMarkdownElementType::Paragraph: Type = TEXT("Text"); break;
			case EMarkdownElementType::Bold: Type = TEXT("Bold"); break;
			case EMarkdownElementType::Italic: Type = TEXT("Italic"); break;
			case EMarkdownElementType::BoldItalic: Type = TEXT("BoldItalic"); break;
			case EMarkdownElementType::InlineCode: Type = TEXT("Code"); break;
			case EMarkdownElementType::Link: Type = TEXT("Link"); break;
			default: break;
			}
			Parts.Add(FString::Printf(TEXT("%s:%s"), Type, *Element.Content));
		}
		return FString::Join(Parts, TEXT("|"));
	}
END_DEFINE_SPEC(FMarkdownInlineSpec)

void FMarkdownInlineSpec::Define()
{
	It("renders code wrapped in bold as code", [this]()
	{
		TestEqual(TEXT("whole bold is code"), Describe(TEXT("A classe **`ACharacter`** controla")), FString(TEXT("Text:A classe |Code:ACharacter|Text: controla")));
	});

	It("keeps the emphasis around code inside bold and italic", [this]()
	{
		TestEqual(TEXT("bold with code in the middle"), Describe(TEXT("**Use `BeginPlay` aqui**")), FString(TEXT("Bold:Use |Code:BeginPlay|Bold: aqui")));
		TestEqual(TEXT("italic with code"), Describe(TEXT("*veja `Tick`*")), FString(TEXT("Italic:veja |Code:Tick")));
		TestEqual(TEXT("bold italic with code"), Describe(TEXT("***`UPROPERTY` obrigatório***")), FString(TEXT("Code:UPROPERTY|BoldItalic: obrigatório")));
		TestEqual(TEXT("two code spans"), Describe(TEXT("**`A` e `B`**")), FString(TEXT("Code:A|Bold: e |Code:B")));
	});

	It("leaves the other inline cases as before", [this]()
	{
		TestEqual(TEXT("plain bold"), Describe(TEXT("**forte**")), FString(TEXT("Bold:forte")));
		TestEqual(TEXT("plain bold italic"), Describe(TEXT("***muito forte*** fim")), FString(TEXT("BoldItalic:muito forte|Text: fim")));
		TestEqual(TEXT("plain code"), Describe(TEXT("`**não é negrito**`")), FString(TEXT("Code:**não é negrito**")));
		TestEqual(TEXT("unpaired backtick stays in the bold text"), Describe(TEXT("**custa 5` a mais**")), FString(TEXT("Bold:custa 5` a mais")));
		TestEqual(TEXT("identifier with underscores"), Describe(TEXT("GE_GCS_Hit_V2")), FString(TEXT("Text:GE_GCS_Hit_V2")));
	});
}

#endif
