// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for code blocks in the chat's Markdown (SMarkdownWidget): the language tag and the exact
 * text the block's "Copiar" button copies, including a block cut off before its closing fence.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Widgets/SMarkdownWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FMarkdownCodeBlockSpec,
	"UnrealClaude.Markdown.CodeBlocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

	/** Language and code of the only code block in Markdown; false if there isn't exactly one */
	bool ParseSingleBlock(const FString& Markdown, FString& OutLanguage, FString& OutCode)
	{
		const TArray<FMarkdownElement> Blocks = SMarkdownWidget::ParseMarkdown(Markdown).FilterByPredicate(
			[](const FMarkdownElement& Element) { return Element.Type == EMarkdownElementType::CodeBlock; });
		if (Blocks.Num() != 1)
		{
			return false;
		}
		SMarkdownWidget::SplitCodeBlock(Blocks[0], OutLanguage, OutCode);
		return true;
	}

END_DEFINE_SPEC(FMarkdownCodeBlockSpec)

void FMarkdownCodeBlockSpec::Define()
{
	It("copies the code without fences and keeps the language apart", [this]()
	{
		FString Language, Code;
		if (TestTrue(TEXT("one block"), ParseSingleBlock(TEXT("Veja:\n```cpp\nint32 A = 1;\n  return A;\n```\nFim."), Language, Code)))
		{
			TestEqual(TEXT("language"), Language, FString(TEXT("cpp")));
			TestEqual(TEXT("code keeps indentation"), Code, FString(TEXT("int32 A = 1;\n  return A;")));
		}
	});

	It("handles a block without language", [this]()
	{
		FString Language, Code;
		if (TestTrue(TEXT("one block"), ParseSingleBlock(TEXT("```\nlinha 1\nlinha 2\n```"), Language, Code)))
		{
			TestTrue(TEXT("no language"), Language.IsEmpty());
			TestEqual(TEXT("code"), Code, FString(TEXT("linha 1\nlinha 2")));
		}
	});

	It("keeps the first line of a block cut off before the closing fence", [this]()
	{
		FString Language, Code;
		if (TestTrue(TEXT("one block"), ParseSingleBlock(TEXT("Código:\n```python\nimport unreal\nprint(1)"), Language, Code)))
		{
			TestEqual(TEXT("language"), Language, FString(TEXT("python")));
			TestEqual(TEXT("code"), Code, FString(TEXT("import unreal\nprint(1)")));
		}
	});
}

#endif
