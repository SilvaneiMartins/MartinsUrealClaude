// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "IClaudeRunner.h"

class FClaudeSessionManager;
struct FClaudeConversationInfo;
class FClaudeCodeRunner;

/**
 * Options for sending a prompt to Claude
 * Reduces parameter count in SendPrompt method
 */
struct UNREALCLAUDE_API FClaudePromptOptions
{
	/** Include UE engine context in system prompt */
	bool bIncludeEngineContext = true;

	/** Include project-specific context in system prompt */
	bool bIncludeProjectContext = true;

	/** Optional callback for streaming output progress */
	FOnClaudeProgress OnProgress;

	/** Optional callback for structured NDJSON stream events */
	FOnClaudeStreamEvent OnStreamEvent;

	/** Optional paths to attached clipboard images (PNG) */
	TArray<FString> AttachedImagePaths;

	/** Model alias or full name (empty = CLI default) */
	FString Model;

	/** Effort level (empty = CLI default) */
	FString Effort;

	/** What the chat bubble shows for this prompt (without attached context); saved for the history */
	FString DisplayPrompt;

	/** Default constructor with sensible defaults */
	FClaudePromptOptions() = default;

	/** Convenience constructor for common case */
	FClaudePromptOptions(bool bEngineContext, bool bProjectContext)
		: bIncludeEngineContext(bEngineContext)
		, bIncludeProjectContext(bProjectContext)
	{}
};

/**
 * Subsystem for managing Claude Code interactions
 * Orchestrates runner, session management, and prompt building
 */
class UNREALCLAUDE_API FClaudeCodeSubsystem
{
public:
	static FClaudeCodeSubsystem& Get();

	/** Destructor - must be defined in cpp where full types are available */
	~FClaudeCodeSubsystem();

	/**
	 * Send a prompt to Claude with optional context (new API with options struct).
	 * @return false if the request could not be started (OnComplete may not have been called)
	 */
	bool SendPrompt(
		const FString& Prompt,
		FOnClaudeResponse OnComplete,
		const FClaudePromptOptions& Options = FClaudePromptOptions()
	);

	/** Send a prompt to Claude with optional context (legacy API for backward compatibility) */
	void SendPrompt(
		const FString& Prompt,
		FOnClaudeResponse OnComplete,
		bool bIncludeEngineContext,
		FOnClaudeProgress OnProgress,
		bool bIncludeProjectContext = true
	);

	/** Get the default UE system prompt */
	FString GetEngineSystemPrompt() const;

	/** Get the project context prompt */
	FString GetProjectContextPrompt() const;

	/** Set custom system prompt additions */
	void SetCustomSystemPrompt(const FString& InCustomPrompt);

	/** Get conversation history (delegates to session manager) */
	const TArray<TPair<FString, FString>>& GetHistory() const;

	/** Clear conversation history */
	void ClearHistory();

	/** Drop the most recent exchange and save (regenerate / edit the last message) */
	void RemoveLastExchange();

	/** Save the current conversation as Markdown in Saved/UnrealClaude/Exports (see FClaudeSessionManager::ExportToFile) */
	bool ExportConversation(FString& OutFilePath, FString& OutError) const;

	/** Reset session completely (clear in-memory history and delete session file from disk) */
	void ResetSession();

	/** Cancel current request */
	void CancelCurrentRequest();

	/** Save current session to disk */
	bool SaveSession();

	/** Load previous session from disk */
	bool LoadSession();

	/** Check if a previous session exists */
	bool HasSavedSession() const;

	/** Get session file path */
	FString GetSessionFilePath() const;

	/** Saved conversations, most recent first */
	TArray<FClaudeConversationInfo> ListConversations() const;

	/** Make a saved conversation the current one (its history is sent with the next prompts) */
	bool LoadConversation(const FString& Id);

	/** Delete a saved conversation; deleting the current one starts a new conversation */
	bool DeleteConversation(const FString& Id);

	/** Id of the current conversation */
	FString GetCurrentConversationId() const;

	/** Title of the current conversation (empty until its first exchange) */
	FString GetCurrentConversationTitle() const;

	/** Tokens and cost of the current conversation so far */
	FClaudeUsage GetConversationUsage() const;

	/** Chat text of exchange Index in the current history (prompt without attached context) */
	FString GetDisplayPrompt(int32 Index) const;

	/** Subject folders for the "Histórico" menu (see FClaudeSessionManager) */
	TArray<FString> GetConversationTopics() const;
	void AddConversationTopic(const FString& Topic);
	void DeleteConversationTopic(const FString& Topic);
	bool SetConversationTopic(const FString& Id, const FString& Topic);
	FString GetCurrentConversationTopic() const;

	/** Get the runner interface (for testing/mocking) */
	IClaudeRunner* GetRunner() const;

private:
	FClaudeCodeSubsystem();

	/** Build prompt with conversation history context */
	FString BuildPromptWithHistory(const FString& NewPrompt) const;

	TUniquePtr<FClaudeCodeRunner> Runner;
	TUniquePtr<FClaudeSessionManager> SessionManager;
	FString CustomSystemPrompt;
};
