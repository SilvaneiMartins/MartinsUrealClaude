// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ConversationTabs.h"

int32 FConversationTabs::Find(const FString& Id) const
{
	return Tabs.IndexOfByPredicate([&Id](const FConversationTab& Tab) { return Tab.Id == Id; });
}

void FConversationTabs::Open(const FString& Id, const FString& Title)
{
	FConversationTab& Tab = Tabs.AddDefaulted_GetRef();
	Tab.Id = Id;
	Tab.Title = Title;
	Active = Tabs.Num() - 1;
}

void FConversationTabs::Activate(int32 Index)
{
	if (Tabs.IsValidIndex(Index))
	{
		Active = Index;
	}
}

bool FConversationTabs::Close(int32 Index)
{
	if (!Tabs.IsValidIndex(Index) || Tabs.Num() == 1)
	{
		return false;
	}
	Tabs.RemoveAt(Index);
	if (Index < Active)
	{
		--Active;
	}
	Active = FMath::Min(Active, Tabs.Num() - 1);
	return true;
}
