// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SClaudeInputArea.h"

struct FLastChatExchange;

/** A conversation open in the panel; what isn't in the conversation's file is kept here while another tab is shown */
struct FConversationTab
{
	/** Conversation id (its file only exists after the first reply) */
	FString Id;

	/** Empty until the first reply */
	FString Title;

	/** Unsent message */
	FString DraftText;
	TArray<FString> DraftImages;
	TArray<FComposerContextItem> DraftItems;

	/** For "Editar" / "Regenerar" */
	TSharedPtr<FLastChatExchange> LastExchange;
};

/** Conversations open in the chat panel, in order, and which one is shown. There is always at least one. */
class FConversationTabs
{
public:
	explicit FConversationTabs(const FString& FirstId) { Open(FirstId, FString()); }

	int32 Num() const { return Tabs.Num(); }
	int32 GetActiveIndex() const { return Active; }
	FConversationTab& GetActive() { return Tabs[Active]; }
	const FConversationTab& Get(int32 Index) const { return Tabs[Index]; }
	bool IsValidIndex(int32 Index) const { return Tabs.IsValidIndex(Index); }

	/** Tab showing a conversation, or INDEX_NONE */
	int32 Find(const FString& Id) const;

	/** Add a tab at the end and make it the active one */
	void Open(const FString& Id, const FString& Title);

	void Activate(int32 Index);

	/** Close a tab; closing the active one activates its right neighbor (or the last tab). The only tab can't be closed. */
	bool Close(int32 Index);

private:
	TArray<FConversationTab> Tabs;
	int32 Active = INDEX_NONE;
};
