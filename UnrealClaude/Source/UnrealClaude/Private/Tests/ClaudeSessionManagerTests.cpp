// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for FClaudeSessionManager's in-memory history: dropping the last exchange
 * ("Regenerar" / "Editar" in the chat). Nothing is saved to disk.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeSessionManager.h"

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
}

#endif
