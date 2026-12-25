// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeErrorWatcher.h"
#include "ClaudeLanguage.h"
#include "ClaudeLogCapture.h"
#include "ClaudeEditorWidget.h"
#include "UnrealClaudeSettings.h"
#include "UnrealClaudeModule.h"
#include "Editor.h"
#include "Containers/Ticker.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

FClaudeErrorWatcher& FClaudeErrorWatcher::Get()
{
	static FClaudeErrorWatcher Instance;
	return Instance;
}

void FClaudeErrorWatcher::Start()
{
	BeginPIEHandle = FEditorDelegates::BeginPIE.AddRaw(this, &FClaudeErrorWatcher::HandleBeginPIE);
	EndPIEHandle = FEditorDelegates::EndPIE.AddRaw(this, &FClaudeErrorWatcher::HandleEndPIE);
	LiveCodingFailedHandle = FClaudeLogCapture::Get().OnLiveCodingFailed.AddRaw(this, &FClaudeErrorWatcher::HandleLiveCodingFailed);
}

void FClaudeErrorWatcher::Stop()
{
	FEditorDelegates::BeginPIE.Remove(BeginPIEHandle);
	FEditorDelegates::EndPIE.Remove(EndPIEHandle);
	FClaudeLogCapture::Get().OnLiveCodingFailed.Remove(LiveCodingFailedHandle);
}

void FClaudeErrorWatcher::HandleBeginPIE(bool bIsSimulating)
{
	PIEStartSeq = FClaudeLogCapture::Get().GetNextSeq();
}

void FClaudeErrorWatcher::HandleEndPIE(bool bIsSimulating)
{
	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	if (Settings && !Settings->bOfferHelpOnPIEErrors)
	{
		return;
	}

	// EndPIE fires before the play world is torn down; errors logged during teardown come right after
	FTSTicker::GetCoreTicker().AddTicker(TEXT("UnrealClaude_ReportPIE"), 0.5f, [this](float)
	{
		ReportPIEProblems();
		return false;
	});
}

void FClaudeErrorWatcher::ReportPIEProblems()
{
	// Only Blueprint/script warnings count here: engine warnings during PIE are mostly noise
	const FLogErrorContext Context = FClaudeLogCapture::Get().BuildContext(PIEStartSeq, CLAUDE_TEXT("PIEOrigin", "ao testar o jogo no editor (PIE)"), true);
	if (Context.IsEmpty())
	{
		return;
	}

	UE_LOG(LogUnrealClaude, Log, TEXT("PIE ended with problems: %s"), *Context.Summary);
	ShowHelpNotification(
		FText::Format(LOCTEXT("PIEProblems", "O teste do jogo terminou com {0}."), FText::FromString(Context.Summary)),
		TEXT("pie"),
		CLAUDE_TEXT("PIEErrorsChip", "Erros do PIE: {0}", Context.Summary),
		Context.PromptContext,
		CLAUDE_TEXT("PIEPrompt", "Esses erros aconteceram enquanto eu testava o jogo. Qual é a causa e como corrijo?"));
}

void FClaudeErrorWatcher::HandleLiveCodingFailed()
{
	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	if ((Settings && !Settings->bOfferHelpOnLiveCodingErrors) || FClaudeLogCapture::Get().IsToolCompile())
	{
		return;
	}

	const FLogErrorContext Context = FClaudeLogCapture::Get().BuildLiveCodingContext();
	ShowHelpNotification(
		LOCTEXT("LiveCodingFailed", "A compilação do Live Coding falhou."),
		TEXT("livecoding"),
		Context.Summary,
		Context.PromptContext,
		CLAUDE_TEXT("LiveCodingPrompt", "A compilação do Live Coding falhou. Qual é a causa e como corrijo o código?"));
}

void FClaudeErrorWatcher::ShowHelpNotification(const FText& Message, const FString& ContextKey, const FString& Label,
	const FString& PromptContext, const FString& SuggestedPrompt)
{
	FNotificationInfo Info(Message);
	Info.SubText = LOCTEXT("HelpNotificationSub", "O Claude pode analisar os erros e encontrar a causa.");
	Info.ExpireDuration = 15.0f;
	Info.bFireAndForget = true;
	Info.bUseSuccessFailIcons = false;

	// The button needs the item to dismiss it, but the item only exists after AddNotification
	TSharedPtr<TWeakPtr<SNotificationItem>> ItemRef = MakeShared<TWeakPtr<SNotificationItem>>();
	Info.ButtonDetails.Add(FNotificationButtonInfo(
		LOCTEXT("AskClaude", "Pedir ajuda ao Claude"),
		LOCTEXT("AskClaudeTip", "Abre o chat com os erros anexados. Você revisa a pergunta antes de enviar."),
		FSimpleDelegate::CreateLambda([ItemRef, ContextKey, Label, PromptContext, SuggestedPrompt]()
		{
			if (TSharedPtr<SNotificationItem> Item = ItemRef->Pin())
			{
				Item->ExpireAndFadeout();
			}
			SClaudeEditorWidget::AskForHelp(ContextKey, Label, PromptContext, SuggestedPrompt);
		}),
		SNotificationItem::CS_None));

	*ItemRef = FSlateNotificationManager::Get().AddNotification(Info);
}

#undef LOCTEXT_NAMESPACE
