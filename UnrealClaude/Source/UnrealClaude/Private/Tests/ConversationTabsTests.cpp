// Copyright Silvanei Martins. Todos os direitos reservados.

/** Tests for FConversationTabs: which conversation is shown after opening, switching and closing tabs. */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ConversationTabs.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FConversationTabsSpec,
	"UnrealClaude.ConversationTabs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FConversationTabsSpec)

void FConversationTabsSpec::Define()
{
	It("opens at the end, activates and finds by conversation", [this]()
	{
		FConversationTabs Tabs(TEXT("a"));
		Tabs.Open(TEXT("b"), TEXT("Segunda"));
		TestEqual(TEXT("two"), Tabs.Num(), 2);
		TestEqual(TEXT("new one active"), Tabs.GetActive().Id, FString(TEXT("b")));
		TestEqual(TEXT("found"), Tabs.Find(TEXT("a")), 0);
		TestEqual(TEXT("not found"), Tabs.Find(TEXT("z")), static_cast<int32>(INDEX_NONE));

		Tabs.GetActive().DraftText = TEXT("rascunho");
		Tabs.Activate(0);
		TestTrue(TEXT("drafts are per tab"), Tabs.GetActive().DraftText.IsEmpty());
		Tabs.Activate(7);
		TestEqual(TEXT("invalid index ignored"), Tabs.GetActiveIndex(), 0);
	});

	It("keeps the shown conversation when another tab closes", [this]()
	{
		FConversationTabs Tabs(TEXT("a"));
		Tabs.Open(TEXT("b"), FString());
		Tabs.Open(TEXT("c"), FString());
		Tabs.Activate(1);
		TestTrue(TEXT("close left"), Tabs.Close(0));
		TestEqual(TEXT("still b"), Tabs.GetActive().Id, FString(TEXT("b")));
		TestTrue(TEXT("close right"), Tabs.Close(1));
		TestEqual(TEXT("still b"), Tabs.GetActive().Id, FString(TEXT("b")));
		TestFalse(TEXT("the only tab stays"), Tabs.Close(0));
		TestFalse(TEXT("invalid"), Tabs.Close(INDEX_NONE));
	});

	It("shows the right neighbor, or the last tab, when the shown one closes", [this]()
	{
		FConversationTabs Tabs(TEXT("a"));
		Tabs.Open(TEXT("b"), FString());
		Tabs.Open(TEXT("c"), FString());
		Tabs.Activate(1);
		Tabs.Close(1);
		TestEqual(TEXT("right neighbor"), Tabs.GetActive().Id, FString(TEXT("c")));
		Tabs.Close(1);
		TestEqual(TEXT("last"), Tabs.GetActive().Id, FString(TEXT("a")));
	});
}

#endif
