// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/**
 * Offers "Pedir ajuda ao Claude" when something goes wrong: a failed Live Coding compile, or a
 * Play In Editor session that logged errors (Blueprint runtime errors, "Accessed None", ...).
 * Clicking the notification opens the chat with the errors attached; nothing is sent automatically.
 */
class FClaudeErrorWatcher
{
public:
	static FClaudeErrorWatcher& Get();

	void Start();
	void Stop();

private:
	void HandleBeginPIE(bool bIsSimulating);
	void HandleEndPIE(bool bIsSimulating);
	void HandleLiveCodingFailed();

	/** Look at what PIE logged (called shortly after PIE ends so trailing lines are in) */
	void ReportPIEProblems();

	static void ShowHelpNotification(const FText& Message, const FString& ContextKey, const FString& Label,
		const FString& PromptContext, const FString& SuggestedPrompt);

	/** First captured log line of the current/last PIE session */
	uint64 PIEStartSeq = 0;

	FDelegateHandle BeginPIEHandle;
	FDelegateHandle EndPIEHandle;
	FDelegateHandle LiveCodingFailedHandle;
};
