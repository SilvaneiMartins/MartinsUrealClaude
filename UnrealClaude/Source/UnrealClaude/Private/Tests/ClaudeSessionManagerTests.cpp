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

	Describe(TEXT("Usage"), [this]()
	{
		It("adds up the requests and survives saving and loading", [this]()
		{
			FClaudeUsage First;
			First.InputTokens = 100;
			First.OutputTokens = 50;
			First.CostUsd = 0.02;
			FClaudeUsage Second;
			Second.CacheReadTokens = 12000;
			Second.CacheWriteTokens = 200;
			Second.CostUsd = 0.03;

			FClaudeSessionManager Session;
			Session.AddExchange(TEXT("teste de uso"), TEXT("ok"));
			Session.AddUsage(First);
			Session.AddUsage(Second);
			TestTrue(TEXT("saved"), Session.SaveSession());

			FClaudeSessionManager Loaded;
			TestTrue(TEXT("loaded"), Loaded.LoadConversation(Session.GetCurrentConversationId()));
			TestEqual(TEXT("title"), Loaded.GetCurrentTitle(), FString(TEXT("teste de uso")));
			TestEqual(TEXT("total"), Loaded.GetUsage().GetTotalTokens(), static_cast<int64>(12350));
			TestEqual(TEXT("cost"), Loaded.GetUsage().CostUsd, 0.05, 0.0001);

			Session.DeleteSessionFile();
			TestFalse(TEXT("file removed"), FClaudeSessionManager::ConversationExists(Session.GetCurrentConversationId()));
			Loaded.ClearHistory();
			TestTrue(TEXT("a new conversation starts from zero"), Loaded.GetUsage().IsEmpty());
		});

		It("is shown short, with decimal commas", [this]()
		{
			FClaudeUsage Usage;
			Usage.InputTokens = 950;
			TestEqual(TEXT("small, no cost"), Usage.ToShortString(), FString(TEXT("950 tokens")));
			Usage.CacheReadTokens = 11450;
			Usage.CostUsd = 0.05;
			TestEqual(TEXT("thousands"), Usage.ToShortString(), FString(TEXT("12,4 mil tokens · US$ 0,05")));
			Usage.CacheReadTokens = 2500000;
			Usage.CostUsd = 0.001;
			TestEqual(TEXT("millions, tiny cost"), Usage.ToShortString(), FString(TEXT("2,5 mi tokens · < US$ 0,01")));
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
