// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for FClaudeSessionManager's in-memory history: dropping the last exchange
 * ("Regenerar" / "Editar" in the chat) and the Markdown export. Only the export test writes a file
 * (in Saved/UnrealClaude/Exports), and it deletes it.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeSessionManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FClaudeSessionManagerSpec,
	"UnrealClaude.Session",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FClaudeSessionManagerSpec)

void FClaudeSessionManagerSpec::Define()
{
	Describe(TEXT("RemoveLastExchange"), [this]()
	{
		It("drops only the most recent exchange and its display prompt", [this]()
		{
			FClaudeSessionManager Session;
			Session.AddExchange(TEXT("contexto\nprimeira"), TEXT("resposta 1"), TEXT("primeira"));
			Session.AddExchange(TEXT("contexto\nsegunda"), TEXT("resposta 2"), TEXT("segunda"));

			TestTrue(TEXT("removed"), Session.RemoveLastExchange());
			TestEqual(TEXT("one left"), Session.GetHistory().Num(), 1);
			TestEqual(TEXT("first prompt kept"), Session.GetHistory()[0].Key, FString(TEXT("contexto\nprimeira")));
			TestEqual(TEXT("first display kept"), Session.GetDisplayPrompt(0), FString(TEXT("primeira")));
			TestTrue(TEXT("no display for the removed one"), Session.GetDisplayPrompt(1).IsEmpty());

			// The next exchange takes the freed slot
			Session.AddExchange(TEXT("terceira"), TEXT("resposta 3"), TEXT("terceira (editada)"));
			TestEqual(TEXT("display of the new exchange"), Session.GetDisplayPrompt(1), FString(TEXT("terceira (editada)")));
		});

		It("returns false when the history is empty", [this]()
		{
			FClaudeSessionManager Session;
			TestFalse(TEXT("empty"), Session.RemoveLastExchange());
		});
	});

	Describe(TEXT("ExportToMarkdown"), [this]()
	{
		It("writes the title, details and the messages as the chat showed them, in order", [this]()
		{
			FClaudeSessionManager Session;
			Session.SetModel(TEXT("sonnet"));
			Session.AddExchange(TEXT("## Seleção\nAtor Porta\n\nComo abro a porta?"), TEXT("Use um Timeline."), TEXT("Como abro a porta?\n[Anexado: Seleção: 1 ator]"));
			Session.AddExchange(TEXT("E para fechar?"), TEXT("Inverta o Timeline."));

			const FString Markdown = Session.ExportToMarkdown(FDateTime(2026, 12, 24, 15, 40, 0));

			TestTrue(TEXT("title from the first message"), Markdown.StartsWith(TEXT("# Como abro a porta?\n")));
			TestTrue(TEXT("model"), Markdown.Contains(TEXT("- **Modelo:** sonnet")));
			TestTrue(TEXT("date"), Markdown.Contains(TEXT("- **Exportada em:** 24/12/2026 15:40")));
			TestTrue(TEXT("chip label kept"), Markdown.Contains(TEXT("[Anexado: Seleção: 1 ator]")));
			TestFalse(TEXT("attached context not dumped"), Markdown.Contains(TEXT("Ator Porta")));

			const int32 First = Markdown.Find(TEXT("Use um Timeline."));
			const int32 Second = Markdown.Find(TEXT("## Você\n\nE para fechar?"));
			const int32 SecondReply = Markdown.Find(TEXT("## Claude\n\nInverta o Timeline."));
			TestTrue(TEXT("in order"), First != INDEX_NONE && First < Second && Second < SecondReply);
		});

		It("saves a dated file named after the title in the exports folder", [this]()
		{
			FClaudeSessionManager Session;
			Session.AddExchange(TEXT("Como abro a porta?"), TEXT("Use um Timeline."));

			FString Path, Error;
			if (TestTrue(TEXT("exported"), Session.ExportToFile(Path, Error)))
			{
				TestEqual(TEXT("folder"), FPaths::GetPath(Path), FClaudeSessionManager::GetExportsDirectory());
				TestTrue(TEXT("name"), FPaths::GetCleanFilename(Path).EndsWith(TEXT("-como-abro-a-porta.md")));
				FString Saved;
				TestTrue(TEXT("readable"), FFileHelper::LoadFileToString(Saved, *Path) && Saved.Contains(TEXT("Use um Timeline.")));
				IFileManager::Get().Delete(*Path);
			}
		});

		It("refuses to export an empty conversation", [this]()
		{
			FClaudeSessionManager Session;
			FString Path, Error;
			TestFalse(TEXT("nothing to export"), Session.ExportToFile(Path, Error));
			TestFalse(TEXT("explains why"), Error.IsEmpty());
		});
	});
}

#endif
