// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "IClaudeRunner.h"

/** Summary of a saved conversation, for the history menu */
struct UNREALCLAUDE_API FClaudeConversationInfo
{
	FString Id;
	FString Title;
	/** Model passed to --model when it was last used (empty = CLI default) */
	FString Model;
	/** Subject folder (empty = "Geral") */
	FString Topic;
	FDateTime LastUpdated;
	int32 ExchangeCount = 0;
};

/**
 * Manages Claude conversation persistence and history.
 * Each conversation is its own file in Saved/UnrealClaude/Conversations/<id>.json; the one in
 * memory is the "current" conversation, and clearing it starts a new one (the old file is kept).
 */
class UNREALCLAUDE_API FClaudeSessionManager
{
public:
	FClaudeSessionManager();

	/** Get conversation history (full prompts, as sent to Claude) */
	const TArray<TPair<FString, FString>>& GetHistory() const { return ConversationHistory; }

	/** Text shown in the chat for exchange Index (prompt without attached context); falls back to the prompt */
	FString GetDisplayPrompt(int32 Index) const;

	/** Add a new exchange to history; DisplayPrompt is what the chat bubble showed (empty = Prompt) */
	void AddExchange(const FString& Prompt, const FString& Response, const FString& DisplayPrompt = FString());

	/** Drop the most recent exchange; false when the history is empty */
	bool RemoveLastExchange();

	/** The current conversation as Markdown: title, details, then each message as the chat showed it */
	FString ExportToMarkdown(const FDateTime& ExportedAt) const;

	/**
	 * Write ExportToMarkdown to Saved/UnrealClaude/Exports/<date>-<title>.md.
	 * @param OutError - Message for the user when it fails (e.g. nothing to export)
	 */
	bool ExportToFile(FString& OutFilePath, FString& OutError) const;

	/** Folder holding the exported Markdown files */
	static FString GetExportsDirectory();

	/** Remember the model of the current conversation (saved with it) */
	void SetModel(const FString& InModel) { Model = InModel; }

	/** Tokens and cost of every request of the current conversation, including replies that were regenerated */
	const FClaudeUsage& GetUsage() const { return Usage; }
	void AddUsage(const FClaudeUsage& Added) { Usage += Added; }

	/** Title of the current conversation (empty until its first exchange) */
	const FString& GetCurrentTitle() const { return Title; }

	/** Whether a conversation has a file */
	static bool ConversationExists(const FString& Id);

	/** Clear the in-memory history and start a new conversation (saved files are kept) */
	void ClearHistory();

	/** Delete the current conversation's file from disk */
	void DeleteSessionFile();

	/** Save current conversation to disk */
	bool SaveSession();

	/** Load the most recently updated conversation */
	bool LoadSession();

	/** Check if any saved conversation exists */
	bool HasSavedSession() const;

	/** File of the current conversation */
	FString GetSessionFilePath() const;

	/** Saved conversations, most recent first */
	TArray<FClaudeConversationInfo> ListConversations() const;

	/** Make a saved conversation the current one */
	bool LoadConversation(const FString& Id);

	/** Delete a saved conversation; deleting the current one starts a new conversation */
	bool DeleteConversation(const FString& Id);

	/** Id of the current conversation */
	const FString& GetCurrentConversationId() const { return CurrentId; }

	/** Folder holding the conversation files */
	static FString GetConversationsDirectory();

	/** Subject folders: the ones created by the user plus any used by a conversation, sorted */
	TArray<FString> GetTopics() const;

	/** Create an (empty) subject folder */
	void AddTopic(const FString& Topic);

	/** Remove a subject; its conversations go back to "Geral" */
	void DeleteTopic(const FString& Topic);

	/** Move a conversation to a subject (empty = "Geral"); works for the current one before it is saved */
	bool SetConversationTopic(const FString& Id, const FString& Topic);

	/** Subject of the current conversation */
	const FString& GetCurrentTopic() const { return Topic; }

	/** Get max history size */
	int32 GetMaxHistorySize() const { return MaxHistorySize; }

	/** Set max history size */
	void SetMaxHistorySize(int32 NewMax) { MaxHistorySize = FMath::Max(1, NewMax); }

private:
	static FString MakeConversationId();
	static FString GetConversationFilePath(const FString& Id);

	/** Move the pre-history single session.json into the conversations folder (once) */
	static void MigrateLegacySession();

	/** Subjects created by the user (kept even while empty), one per line */
	static FString GetTopicsFilePath();
	static TArray<FString> LoadTopicList();
	static void SaveTopicList(const TArray<FString>& Topics);

	TArray<TPair<FString, FString>> ConversationHistory;
	/** Parallel to ConversationHistory */
	TArray<FString> DisplayPrompts;
	int32 MaxHistorySize;

	FString CurrentId;
	FString Title;
	FString Model;
	FString Topic;
	FDateTime CreatedAt;
	FClaudeUsage Usage;
};
