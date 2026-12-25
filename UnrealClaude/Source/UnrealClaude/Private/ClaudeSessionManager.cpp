// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeSessionManager.h"
#include "ClaudeLanguage.h"
#include "UnrealClaudeConstants.h"
#include "JsonUtils.h"
#include "UnrealClaudeModule.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"

namespace
{
	constexpr int32 MaxTitleLength = 60;

	FString MakeTitle(const FString& Prompt)
	{
		FString Line = Prompt.TrimStartAndEnd();
		int32 NewLine;
		if (Line.FindChar(TEXT('\n'), NewLine))
		{
			Line = Line.Left(NewLine).TrimEnd();
		}
		return Line.Len() > MaxTitleLength ? Line.Left(MaxTitleLength - 3) + TEXT("...") : Line;
	}

	TSharedPtr<FJsonObject> LoadJsonFile(const FString& Path)
	{
		FString JsonString;
		if (!FFileHelper::LoadFileToString(JsonString, *Path))
		{
			return nullptr;
		}
		return FJsonUtils::Parse(JsonString);
	}
}

FString FClaudeUsage::ToShortString() const
{
	const int64 Total = GetTotalTokens();
	FString Tokens;
	if (Total >= 1000000)
	{
		Tokens = CLAUDE_TEXT("TokensMillions", "{0} mi", FString::Printf(TEXT("%.1f"), Total / 1000000.0));
	}
	else if (Total >= 1000)
	{
		Tokens = CLAUDE_TEXT("TokensThousands", "{0} mil", FString::Printf(TEXT("%.1f"), Total / 1000.0));
	}
	else
	{
		Tokens = FString::Printf(TEXT("%lld"), Total);
	}
	FString Result = Tokens + TEXT(" tokens");
	if (CostUsd > 0.0)
	{
		Result += CostUsd < 0.01 ? FString(TEXT(" · < US$ 0.01")) : FString::Printf(TEXT(" · US$ %.2f"), CostUsd);
	}
	return FClaudeLanguage::IsEnglish() ? Result : Result.Replace(TEXT("."), TEXT(","));
}

FClaudeSessionManager::FClaudeSessionManager()
	: MaxHistorySize(UnrealClaudeConstants::Session::MaxHistorySize)
	, CurrentId(MakeConversationId())
	, CreatedAt(FDateTime::UtcNow())
{
}

FString FClaudeSessionManager::MakeConversationId()
{
	// Sortable by creation time; the GUID suffix keeps ids unique within the same second
	return FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S-")) + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8);
}

FString FClaudeSessionManager::GetConversationsDirectory()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UnrealClaude"), TEXT("Conversations"));
}

FString FClaudeSessionManager::GetConversationFilePath(const FString& Id)
{
	return FPaths::Combine(GetConversationsDirectory(), Id + TEXT(".json"));
}

bool FClaudeSessionManager::ConversationExists(const FString& Id)
{
	return FPaths::FileExists(GetConversationFilePath(Id));
}

FString FClaudeSessionManager::GetSessionFilePath() const
{
	return GetConversationFilePath(CurrentId);
}

void FClaudeSessionManager::MigrateLegacySession()
{
	const FString LegacyPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UnrealClaude"), TEXT("session.json"));
	if (!IFileManager::Get().FileExists(*LegacyPath))
	{
		return;
	}

	const FString Destination = GetConversationFilePath(
		IFileManager::Get().GetTimeStamp(*LegacyPath).ToString(TEXT("%Y%m%d-%H%M%S-")) + TEXT("anterior"));
	IFileManager::Get().MakeDirectory(*GetConversationsDirectory(), true);
	if (IFileManager::Get().Move(*Destination, *LegacyPath))
	{
		UE_LOG(LogUnrealClaude, Log, TEXT("Migrated legacy session to conversation history: %s"), *Destination);
	}
}

FString FClaudeSessionManager::GetDisplayPrompt(int32 Index) const
{
	if (DisplayPrompts.IsValidIndex(Index) && !DisplayPrompts[Index].IsEmpty())
	{
		return DisplayPrompts[Index];
	}
	return ConversationHistory.IsValidIndex(Index) ? ConversationHistory[Index].Key : FString();
}

void FClaudeSessionManager::AddExchange(const FString& Prompt, const FString& Response, const FString& DisplayPrompt)
{
	if (ConversationHistory.Num() == 0 && Title.IsEmpty())
	{
		Title = MakeTitle(DisplayPrompt.IsEmpty() ? Prompt : DisplayPrompt);
	}

	ConversationHistory.Add(TPair<FString, FString>(Prompt, Response));
	DisplayPrompts.Add(DisplayPrompt);

	while (ConversationHistory.Num() > MaxHistorySize)
	{
		ConversationHistory.RemoveAt(0);
		DisplayPrompts.RemoveAt(0);
	}
}

bool FClaudeSessionManager::RemoveLastExchange()
{
	if (ConversationHistory.Num() == 0)
	{
		return false;
	}
	ConversationHistory.Pop();
	if (DisplayPrompts.Num() > ConversationHistory.Num())
	{
		DisplayPrompts.SetNum(ConversationHistory.Num());
	}
	return true;
}

FString FClaudeSessionManager::GetExportsDirectory()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UnrealClaude"), TEXT("Exports"));
}

FString FClaudeSessionManager::ExportToMarkdown(const FDateTime& ExportedAt) const
{
	FString Markdown = FString::Printf(TEXT("# %s\n\n"), Title.IsEmpty() ? *CLAUDE_TEXT("ExportTitle", "Conversa com o Claude") : *Title);
	Markdown += CLAUDE_TEXT("ExportProject", "- **Projeto:** {0}\n", FApp::GetProjectName());
	const FString ModelName = Model.IsEmpty() ? CLAUDE_TEXT("ExportDefaultModel", "padrão do Claude Code") : Model;
	Markdown += CLAUDE_TEXT("ExportModel", "- **Modelo:** {0}\n", ModelName);
	if (!Topic.IsEmpty())
	{
		Markdown += CLAUDE_TEXT("ExportTopic", "- **Assunto:** {0}\n", Topic);
	}
	Markdown += CLAUDE_TEXT("ExportId", "- **Conversa:** {0}\n", CurrentId);
	Markdown += CLAUDE_TEXT("ExportDate", "- **Exportada em:** {0}\n",
		ExportedAt.ToString(FClaudeLanguage::IsEnglish() ? TEXT("%Y-%m-%d %H:%M") : TEXT("%d/%m/%Y %H:%M")));

	// The bubble text (attached context shows as "[Anexado: ...]"), not the full prompt sent to Claude
	for (int32 i = 0; i < ConversationHistory.Num(); ++i)
	{
		Markdown += TEXT("\n---\n\n## ") + CLAUDE_TEXT("RoleUser", "Você") + TEXT("\n\n") + GetDisplayPrompt(i).TrimStartAndEnd() + TEXT("\n");
		Markdown += TEXT("\n## Claude\n\n") + ConversationHistory[i].Value.TrimStartAndEnd() + TEXT("\n");
	}
	return Markdown;
}

bool FClaudeSessionManager::ExportToFile(FString& OutFilePath, FString& OutError) const
{
	if (ConversationHistory.Num() == 0)
	{
		OutError = CLAUDE_TEXT("ExportNothing", "Esta conversa ainda não tem mensagens para exportar.");
		return false;
	}

	// "20261224-154000-como-criar-um-ator.md": sorts by date, readable in Explorer
	FString Slug = FPaths::MakeValidFileName(Title.IsEmpty() ? CLAUDE_TEXT("ExportFileName", "conversa") : Title, TEXT('-')).ToLower();
	Slug.ReplaceInline(TEXT(" "), TEXT("-"));
	Slug.ReplaceInline(TEXT("."), TEXT(""));
	Slug = Slug.Left(50);
	while (Slug.EndsWith(TEXT("-")))
	{
		Slug.LeftChopInline(1);
	}

	const FDateTime Now = FDateTime::Now();
	OutFilePath = FPaths::Combine(GetExportsDirectory(), Now.ToString(TEXT("%Y%m%d-%H%M%S-")) + Slug + TEXT(".md"));
	if (!FFileHelper::SaveStringToFile(ExportToMarkdown(Now), *OutFilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = CLAUDE_TEXT("ExportNotSaved", "Não foi possível salvar {0}", OutFilePath);
		return false;
	}

	UE_LOG(LogUnrealClaude, Log, TEXT("Conversation exported to %s"), *OutFilePath);
	return true;
}

void FClaudeSessionManager::ClearHistory()
{
	ConversationHistory.Empty();
	DisplayPrompts.Empty();
	Title.Empty();
	Topic.Empty();
	Usage = FClaudeUsage();
	CurrentId = MakeConversationId();
	CreatedAt = FDateTime::UtcNow();
}

void FClaudeSessionManager::DeleteSessionFile()
{
	FString SessionPath = GetSessionFilePath();
	if (IFileManager::Get().FileExists(*SessionPath))
	{
		IFileManager::Get().Delete(*SessionPath);
		UE_LOG(LogUnrealClaude, Log, TEXT("Session file deleted: %s"), *SessionPath);
	}
}

bool FClaudeSessionManager::HasSavedSession() const
{
	MigrateLegacySession();
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetConversationsDirectory() / TEXT("*.json")), true, false);
	return Files.Num() > 0;
}

bool FClaudeSessionManager::SaveSession()
{
	if (ConversationHistory.Num() == 0)
	{
		return true; // Nothing to save
	}

	FString SessionPath = GetSessionFilePath();
	IFileManager::Get().MakeDirectory(*GetConversationsDirectory(), true);

	TSharedPtr<FJsonObject> RootObject = MakeShared<FJsonObject>();
	RootObject->SetStringField(TEXT("id"), CurrentId);
	RootObject->SetStringField(TEXT("title"), Title);
	RootObject->SetStringField(TEXT("model"), Model);
	RootObject->SetStringField(TEXT("topic"), Topic);
	RootObject->SetStringField(TEXT("created"), CreatedAt.ToIso8601());
	RootObject->SetStringField(TEXT("last_updated"), FDateTime::UtcNow().ToIso8601());

	if (!Usage.IsEmpty())
	{
		TSharedPtr<FJsonObject> UsageObject = MakeShared<FJsonObject>();
		UsageObject->SetNumberField(TEXT("input_tokens"), Usage.InputTokens);
		UsageObject->SetNumberField(TEXT("cache_read_tokens"), Usage.CacheReadTokens);
		UsageObject->SetNumberField(TEXT("cache_write_tokens"), Usage.CacheWriteTokens);
		UsageObject->SetNumberField(TEXT("output_tokens"), Usage.OutputTokens);
		UsageObject->SetNumberField(TEXT("cost_usd"), Usage.CostUsd);
		RootObject->SetObjectField(TEXT("usage"), UsageObject);
	}

	TArray<TSharedPtr<FJsonValue>> MessagesArray;
	for (int32 i = 0; i < ConversationHistory.Num(); ++i)
	{
		TSharedPtr<FJsonObject> MessageObject = MakeShared<FJsonObject>();
		MessageObject->SetStringField(TEXT("user"), ConversationHistory[i].Key);
		MessageObject->SetStringField(TEXT("assistant"), ConversationHistory[i].Value);
		if (DisplayPrompts.IsValidIndex(i) && !DisplayPrompts[i].IsEmpty())
		{
			MessageObject->SetStringField(TEXT("display"), DisplayPrompts[i]);
		}
		MessagesArray.Add(MakeShared<FJsonValueObject>(MessageObject));
	}
	RootObject->SetArrayField(TEXT("messages"), MessagesArray);

	FString JsonString = FJsonUtils::Stringify(RootObject, true);
	if (JsonString.IsEmpty())
	{
		UE_LOG(LogUnrealClaude, Error, TEXT("Failed to serialize session JSON"));
		return false;
	}

	if (!FFileHelper::SaveStringToFile(JsonString, *SessionPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogUnrealClaude, Error, TEXT("Failed to save session to: %s"), *SessionPath);
		return false;
	}

	UE_LOG(LogUnrealClaude, Log, TEXT("Session saved to: %s (%d messages)"), *SessionPath, ConversationHistory.Num());
	return true;
}

bool FClaudeSessionManager::LoadSession()
{
	const TArray<FClaudeConversationInfo> Conversations = ListConversations();
	if (Conversations.Num() == 0)
	{
		UE_LOG(LogUnrealClaude, Log, TEXT("No previous conversation found in: %s"), *GetConversationsDirectory());
		return false;
	}
	return LoadConversation(Conversations[0].Id);
}

TArray<FClaudeConversationInfo> FClaudeSessionManager::ListConversations() const
{
	MigrateLegacySession();

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(GetConversationsDirectory() / TEXT("*.json")), true, false);

	TArray<FClaudeConversationInfo> Result;
	for (const FString& File : Files)
	{
		const FString Path = GetConversationsDirectory() / File;
		const TSharedPtr<FJsonObject> Root = LoadJsonFile(Path);
		if (!Root.IsValid())
		{
			continue;
		}

		FClaudeConversationInfo Info;
		Info.Id = FPaths::GetBaseFilename(File);
		FJsonUtils::GetStringField(Root, TEXT("title"), Info.Title);
		FJsonUtils::GetStringField(Root, TEXT("model"), Info.Model);
		FJsonUtils::GetStringField(Root, TEXT("topic"), Info.Topic);

		TArray<TSharedPtr<FJsonValue>> Messages;
		FJsonUtils::GetArrayField(Root, TEXT("messages"), Messages);
		Info.ExchangeCount = Messages.Num();

		// Files from before the history feature have no title: derive it from the first message
		if (Info.Title.IsEmpty() && Messages.Num() > 0)
		{
			const TSharedPtr<FJsonObject>* First;
			FString FirstPrompt;
			if (Messages[0]->TryGetObject(First) && FJsonUtils::GetStringField(*First, TEXT("user"), FirstPrompt))
			{
				Info.Title = MakeTitle(FirstPrompt);
			}
		}

		FString LastUpdated;
		if (!FJsonUtils::GetStringField(Root, TEXT("last_updated"), LastUpdated) || !FDateTime::ParseIso8601(*LastUpdated, Info.LastUpdated))
		{
			Info.LastUpdated = IFileManager::Get().GetTimeStamp(*Path);
		}

		Result.Add(MoveTemp(Info));
	}

	Result.Sort([](const FClaudeConversationInfo& A, const FClaudeConversationInfo& B) { return A.LastUpdated > B.LastUpdated; });
	return Result;
}

bool FClaudeSessionManager::LoadConversation(const FString& Id)
{
	const FString Path = GetConversationFilePath(Id);
	const TSharedPtr<FJsonObject> Root = LoadJsonFile(Path);
	if (!Root.IsValid())
	{
		UE_LOG(LogUnrealClaude, Error, TEXT("Failed to load conversation: %s"), *Path);
		return false;
	}

	ConversationHistory.Empty();
	DisplayPrompts.Empty();

	TArray<TSharedPtr<FJsonValue>> MessagesArray;
	if (FJsonUtils::GetArrayField(Root, TEXT("messages"), MessagesArray))
	{
		for (const TSharedPtr<FJsonValue>& MessageValue : MessagesArray)
		{
			const TSharedPtr<FJsonObject>* MessageObject;
			if (MessageValue->TryGetObject(MessageObject))
			{
				FString UserMessage, AssistantMessage, DisplayMessage;
				if (FJsonUtils::GetStringField(*MessageObject, TEXT("user"), UserMessage) &&
					FJsonUtils::GetStringField(*MessageObject, TEXT("assistant"), AssistantMessage))
				{
					FJsonUtils::GetStringField(*MessageObject, TEXT("display"), DisplayMessage);
					ConversationHistory.Add(TPair<FString, FString>(UserMessage, AssistantMessage));
					DisplayPrompts.Add(DisplayMessage);
				}
			}
		}
	}

	CurrentId = Id;
	Title.Empty();
	Model.Empty();
	Topic.Empty();
	FJsonUtils::GetStringField(Root, TEXT("title"), Title);
	FJsonUtils::GetStringField(Root, TEXT("model"), Model);
	FJsonUtils::GetStringField(Root, TEXT("topic"), Topic);
	if (Title.IsEmpty() && ConversationHistory.Num() > 0)
	{
		Title = MakeTitle(GetDisplayPrompt(0));
	}

	Usage = FClaudeUsage();
	const TSharedPtr<FJsonObject>* UsageObject = nullptr;
	if (Root->TryGetObjectField(TEXT("usage"), UsageObject))
	{
		(*UsageObject)->TryGetNumberField(TEXT("input_tokens"), Usage.InputTokens);
		(*UsageObject)->TryGetNumberField(TEXT("cache_read_tokens"), Usage.CacheReadTokens);
		(*UsageObject)->TryGetNumberField(TEXT("cache_write_tokens"), Usage.CacheWriteTokens);
		(*UsageObject)->TryGetNumberField(TEXT("output_tokens"), Usage.OutputTokens);
		(*UsageObject)->TryGetNumberField(TEXT("cost_usd"), Usage.CostUsd);
	}

	FString Created;
	if (!FJsonUtils::GetStringField(Root, TEXT("created"), Created) || !FDateTime::ParseIso8601(*Created, CreatedAt))
	{
		CreatedAt = FDateTime::UtcNow();
	}

	UE_LOG(LogUnrealClaude, Log, TEXT("Conversation loaded: %s (%d messages)"), *Path, ConversationHistory.Num());
	return true;
}

bool FClaudeSessionManager::DeleteConversation(const FString& Id)
{
	const bool bDeleted = IFileManager::Get().Delete(*GetConversationFilePath(Id));
	if (Id == CurrentId)
	{
		ClearHistory();
	}
	UE_LOG(LogUnrealClaude, Log, TEXT("Conversation %s %s"), *Id, bDeleted ? TEXT("deleted") : TEXT("could not be deleted"));
	return bDeleted;
}

FString FClaudeSessionManager::GetTopicsFilePath()
{
	// .txt so ListConversations (which reads *.json) never mistakes it for a conversation
	return FPaths::Combine(GetConversationsDirectory(), TEXT("topics.txt"));
}

TArray<FString> FClaudeSessionManager::LoadTopicList()
{
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *GetTopicsFilePath());
	TArray<FString> Topics;
	for (const FString& Line : Lines)
	{
		const FString Trimmed = Line.TrimStartAndEnd();
		if (!Trimmed.IsEmpty())
		{
			Topics.AddUnique(Trimmed);
		}
	}
	return Topics;
}

void FClaudeSessionManager::SaveTopicList(const TArray<FString>& Topics)
{
	IFileManager::Get().MakeDirectory(*GetConversationsDirectory(), true);
	FFileHelper::SaveStringToFile(FString::Join(Topics, TEXT("\n")), *GetTopicsFilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

TArray<FString> FClaudeSessionManager::GetTopics() const
{
	TArray<FString> Topics = LoadTopicList();
	for (const FClaudeConversationInfo& Info : ListConversations())
	{
		if (!Info.Topic.IsEmpty())
		{
			Topics.AddUnique(Info.Topic);
		}
	}
	if (!Topic.IsEmpty())
	{
		Topics.AddUnique(Topic);
	}
	Topics.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::IgnoreCase) < 0; });
	return Topics;
}

void FClaudeSessionManager::AddTopic(const FString& NewTopic)
{
	const FString Trimmed = NewTopic.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return;
	}
	TArray<FString> Topics = LoadTopicList();
	if (!Topics.Contains(Trimmed))
	{
		Topics.Add(Trimmed);
		SaveTopicList(Topics);
	}
}

void FClaudeSessionManager::DeleteTopic(const FString& OldTopic)
{
	TArray<FString> Topics = LoadTopicList();
	Topics.Remove(OldTopic);
	SaveTopicList(Topics);

	for (const FClaudeConversationInfo& Info : ListConversations())
	{
		if (Info.Topic == OldTopic)
		{
			SetConversationTopic(Info.Id, FString());
		}
	}
	if (Topic == OldTopic)
	{
		Topic.Empty();
	}
}

bool FClaudeSessionManager::SetConversationTopic(const FString& Id, const FString& NewTopic)
{
	const FString Trimmed = NewTopic.TrimStartAndEnd();
	if (!Trimmed.IsEmpty())
	{
		AddTopic(Trimmed);
	}

	if (Id == CurrentId)
	{
		Topic = Trimmed;
		// A conversation with no messages has no file yet; the topic is written with the first exchange
		return ConversationHistory.Num() == 0 || SaveSession();
	}

	// Another conversation: rewrite just the topic field of its file
	const FString Path = GetConversationFilePath(Id);
	const TSharedPtr<FJsonObject> Root = LoadJsonFile(Path);
	if (!Root.IsValid())
	{
		return false;
	}
	Root->SetStringField(TEXT("topic"), Trimmed);
	return FFileHelper::SaveStringToFile(FJsonUtils::Stringify(Root, true), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
