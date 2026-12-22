// Copyright Silvanei Martins. Todos os direitos reservados.

#include "SClaudeToolbar.h"
#include "ClaudeAuthManager.h"
#include "ClaudeCodeRunner.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

const TArray<FClaudeToolbarChoice>& SClaudeToolbar::GetModelChoices()
{
	static const TArray<FClaudeToolbarChoice> Choices = {
		{ FString(), LOCTEXT("ModelDefault", "Padrão"), LOCTEXT("ModelDefaultTip", "Usa o modelo padrão configurado no Claude Code") },
		{ TEXT("opus"), LOCTEXT("ModelOpus", "Opus"), LOCTEXT("ModelOpusTip", "Mais capaz: tarefas complexas, refatorações e Blueprints grandes") },
		{ TEXT("sonnet"), LOCTEXT("ModelSonnet", "Sonnet"), LOCTEXT("ModelSonnetTip", "Equilíbrio entre qualidade e velocidade") },
		{ TEXT("haiku"), LOCTEXT("ModelHaiku", "Haiku"), LOCTEXT("ModelHaikuTip", "Mais rápido e econômico: perguntas simples") },
		{ TEXT("fable"), LOCTEXT("ModelFable", "Fable"), LOCTEXT("ModelFableTip", "Modelo Fable mais recente") },
	};
	return Choices;
}

const TArray<FClaudeToolbarChoice>& SClaudeToolbar::GetEffortChoices()
{
	static const TArray<FClaudeToolbarChoice> Choices = {
		{ FString(), LOCTEXT("EffortDefault", "Padrão"), LOCTEXT("EffortDefaultTip", "Usa o nível de esforço padrão do Claude Code") },
		{ TEXT("low"), LOCTEXT("EffortLow", "Baixo"), LOCTEXT("EffortLowTip", "Respostas mais rápidas, menos raciocínio") },
		{ TEXT("medium"), LOCTEXT("EffortMedium", "Médio"), FText::GetEmpty() },
		{ TEXT("high"), LOCTEXT("EffortHigh", "Alto"), FText::GetEmpty() },
		{ TEXT("xhigh"), LOCTEXT("EffortXHigh", "Muito alto"), FText::GetEmpty() },
		{ TEXT("max"), LOCTEXT("EffortMax", "Máximo"), LOCTEXT("EffortMaxTip", "Raciocínio máximo: mais lento e mais caro") },
	};
	return Choices;
}

FText SClaudeToolbar::GetChoiceLabel(const TArray<FClaudeToolbarChoice>& Choices, const FString& Value)
{
	for (const FClaudeToolbarChoice& Choice : Choices)
	{
		if (Choice.Value == Value)
		{
			return Choice.Label;
		}
	}
	return FText::FromString(Value);
}

void SClaudeToolbar::Construct(const FArguments& InArgs)
{
	bEngineContextEnabled = InArgs._bEngineContextEnabled;
	bProjectContextEnabled = InArgs._bProjectContextEnabled;
	bRestoreEnabled = InArgs._bRestoreEnabled;
	bSelectionMode = InArgs._bSelectionMode;
	bCompact = InArgs._bCompact;
	OnEngineContextChanged = InArgs._OnEngineContextChanged;
	OnProjectContextChanged = InArgs._OnProjectContextChanged;
	OnSelectionModeChanged = InArgs._OnSelectionModeChanged;
	OnRefreshContext = InArgs._OnRefreshContext;
	OnRestoreSession = InArgs._OnRestoreSession;
	OnNewSession = InArgs._OnNewSession;
	OnClear = InArgs._OnClear;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(10.0f, 6.0f))
		[
			SNew(SHorizontalBox)

			// Title takes the free space and ellipsizes, so the buttons never get pushed out
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					return bCompact.Get() ? LOCTEXT("TitleCompact", "Martins Claude") : LOCTEXT("Title", "Martins Unreal Claude");
				})
				.TextStyle(FAppStyle::Get(), "LargeText")
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]

			// Auth status badge
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 6.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text_Lambda([this]()
				{
					// Compact: just the colored dot; the full text moves to the tooltip
					return bCompact.Get() ? FText::FromString(TEXT("●")) : GetAuthBadgeText();
				})
				.ColorAndOpacity(this, &SClaudeToolbar::GetAuthBadgeColor)
				.ToolTipText_Lambda([this]()
				{
					const FClaudeAuthStatus& Status = FClaudeAuthManager::Get().GetStatus();
					if (!Status.Error.IsEmpty())
					{
						return FText::FromString(Status.Error);
					}
					return FText::Format(LOCTEXT("AuthBadgeTip", "{0}\nStatus de autenticação do Claude Code (claude auth status)"), GetAuthBadgeText());
				})
			]

			// Account menu (Entrar / Conta)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SClaudeToolbar::BuildAuthMenu)
				.ToolTipText(LOCTEXT("AuthMenuTip", "Entrar, trocar de conta ou sair do Claude Code"))
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text_Lambda([]()
					{
						return FClaudeAuthManager::Get().GetStatus().bLoggedIn
							? LOCTEXT("AccountButton", "Conta")
							: LOCTEXT("LoginButton", "Entrar");
					})
				]
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.Text_Lambda([this]() { return bCompact.Get() ? LOCTEXT("NewSessionCompact", "+ Nova") : LOCTEXT("NewSession", "Nova conversa"); })
				.OnClicked_Lambda([this]() { OnNewSession.ExecuteIfBound(); return FReply::Handled(); })
				.ToolTipText(LOCTEXT("NewSessionTip", "Começar uma nova conversa (limpa o histórico enviado ao Claude)"))
			]

			// Overflow menu: context, session and view options
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SClaudeToolbar::BuildOverflowMenu)
				.ToolTipText(LOCTEXT("MoreTip", "Contexto, sessão e opções de exibição"))
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("More", "Opções"))
				]
			]
		]
	];

	// Kick off the first status check as soon as the panel opens
	if (!FClaudeAuthManager::Get().GetStatus().bChecked)
	{
		FClaudeAuthManager::Get().RefreshStatus();
	}
}

TSharedRef<SWidget> SClaudeToolbar::MakeChoicePicker(const FText& Caption, const FText& Tooltip, const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current, FOnToolbarChoiceChanged OnChanged)
{
	// Choices is a function-static array, so holding a pointer to it in the lambdas is safe
	const TArray<FClaudeToolbarChoice>* ChoicesPtr = &Choices;

	return SNew(SComboButton)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(6.0f, 2.0f))
		.HasDownArrow(true)
		.ToolTipText(Tooltip)
		.OnGetMenuContent_Lambda([ChoicesPtr, Current, OnChanged]() { return BuildChoiceMenu(*ChoicesPtr, Current, OnChanged); })
		.ButtonContent()
		[
			SNew(STextBlock)
			.TextStyle(FAppStyle::Get(), "SmallText")
			.ColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.7f, 0.75f)))
			.Text_Lambda([Caption, ChoicesPtr, Current]()
			{
				return FText::Format(LOCTEXT("PickerCaption", "{0}: {1}"), Caption, GetChoiceLabel(*ChoicesPtr, Current.Get()));
			})
		];
}

TSharedRef<SWidget> SClaudeToolbar::BuildChoiceMenu(const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current, FOnToolbarChoiceChanged OnChanged)
{
	FMenuBuilder MenuBuilder(true, nullptr);
	for (const FClaudeToolbarChoice& Choice : Choices)
	{
		const FString Value = Choice.Value;
		MenuBuilder.AddMenuEntry(
			Choice.Label,
			Choice.Tooltip,
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([OnChanged, Value]() { OnChanged.ExecuteIfBound(Value); }),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([Current, Value]() { return Current.Get() == Value; })),
			NAME_None,
			EUserInterfaceActionType::RadioButton);
	}
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> SClaudeToolbar::BuildAuthMenu() const
{
	FClaudeAuthManager& Auth = FClaudeAuthManager::Get();
	const FClaudeAuthStatus& Status = Auth.GetStatus();
	const bool bCliAvailable = FClaudeCodeRunner::IsClaudeAvailable();

	FMenuBuilder MenuBuilder(true, nullptr);

	if (Status.bLoggedIn)
	{
		MenuBuilder.BeginSection("Account", FText::FromString(Auth.GetAccountDescription()));
	}
	else
	{
		MenuBuilder.BeginSection("Account", LOCTEXT("LoginSection", "Entrar no Claude Code"));
	}

	MenuBuilder.AddMenuEntry(
		Status.bLoggedIn ? LOCTEXT("SwitchClaudeAccount", "Trocar para conta Claude (Pro/Max)...") : LOCTEXT("LoginClaude", "Entrar com conta Claude (Pro/Max)..."),
		LOCTEXT("LoginClaudeTip", "Abre um terminal com 'claude auth login' e o navegador para autenticar com sua assinatura"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([]() { FClaudeAuthManager::Get().LaunchLogin(false); }),
			FCanExecuteAction::CreateLambda([bCliAvailable]() { return bCliAvailable; })));

	MenuBuilder.AddMenuEntry(
		LOCTEXT("LoginConsole", "Entrar com Anthropic Console (API)..."),
		LOCTEXT("LoginConsoleTip", "Autentica com uma conta do Console (cobrança por uso de API)"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([]() { FClaudeAuthManager::Get().LaunchLogin(true); }),
			FCanExecuteAction::CreateLambda([bCliAvailable]() { return bCliAvailable; })));

	MenuBuilder.AddMenuEntry(
		LOCTEXT("RefreshAuth", "Verificar status novamente"),
		LOCTEXT("RefreshAuthTip", "Executa 'claude auth status' de novo"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([]() { FClaudeAuthManager::Get().RefreshStatus(); })));

	if (Status.bLoggedIn)
	{
		MenuBuilder.AddMenuSeparator();
		MenuBuilder.AddMenuEntry(
			LOCTEXT("Logout", "Sair"),
			LOCTEXT("LogoutTip", "Executa 'claude auth logout' (afeta o Claude Code em toda a máquina)"),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([]() { FClaudeAuthManager::Get().Logout(); })));
	}

	MenuBuilder.EndSection();
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> SClaudeToolbar::BuildOverflowMenu() const
{
	FMenuBuilder MenuBuilder(true, nullptr);

	MenuBuilder.BeginSection("Context", LOCTEXT("ContextSection", "Contexto"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("EngineContext", "Incluir contexto do Unreal Engine"),
		LOCTEXT("EngineContextTip", "Inclui o prompt de sistema com boas práticas do UE nas mensagens"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([this]() { OnEngineContextChanged.ExecuteIfBound(!bEngineContextEnabled.Get()); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([this]() { return bEngineContextEnabled.Get(); })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ProjectContext", "Incluir contexto do projeto"),
		LOCTEXT("ProjectContextTip", "Inclui resumo dos arquivos do projeto e atores do nível nas mensagens"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([this]() { OnProjectContextChanged.ExecuteIfBound(!bProjectContextEnabled.Get()); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([this]() { return bProjectContextEnabled.Get(); })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("RefreshContext", "Atualizar contexto do projeto"),
		LOCTEXT("RefreshContextTip", "Recoleta arquivos-fonte, classes e atores do nível"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this]() { OnRefreshContext.ExecuteIfBound(); })));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("Session", LOCTEXT("SessionSection", "Sessão"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("RestoreContext", "Restaurar sessão anterior"),
		LOCTEXT("RestoreContextTip", "Carrega do disco a conversa da sessão anterior"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([this]() { OnRestoreSession.ExecuteIfBound(); }),
			FCanExecuteAction::CreateLambda([this]() { return bRestoreEnabled.Get(); })));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("Clear", "Limpar chat"),
		LOCTEXT("ClearTip", "Limpa as mensagens exibidas e o histórico"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this]() { OnClear.ExecuteIfBound(); })));
	MenuBuilder.EndSection();

	MenuBuilder.BeginSection("View", LOCTEXT("ViewSection", "Exibição"));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("PlainText", "Texto simples (para selecionar e copiar)"),
		LOCTEXT("PlainTextTip", "Alterna entre markdown formatado e texto simples selecionável"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([this]() { OnSelectionModeChanged.ExecuteIfBound(!bSelectionMode.Get()); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([this]() { return bSelectionMode.Get(); })),
		NAME_None,
		EUserInterfaceActionType::ToggleButton);
	MenuBuilder.EndSection();

	return MenuBuilder.MakeWidget();
}

FText SClaudeToolbar::GetAuthBadgeText() const
{
	const FClaudeAuthManager& Auth = FClaudeAuthManager::Get();
	const FClaudeAuthStatus& Status = Auth.GetStatus();

	if (!FClaudeCodeRunner::IsClaudeAvailable())
	{
		return LOCTEXT("AuthNoCli", "● CLI não encontrada");
	}
	if (Auth.IsWaitingForLogin() && !Status.bLoggedIn)
	{
		return LOCTEXT("AuthWaiting", "● Aguardando login...");
	}
	if (!Status.bChecked)
	{
		return LOCTEXT("AuthChecking", "● Verificando...");
	}
	if (Status.bLoggedIn)
	{
		return FText::Format(LOCTEXT("AuthLoggedIn", "● {0}"), FText::FromString(Auth.GetAccountDescription()));
	}
	return LOCTEXT("AuthLoggedOut", "● Não autenticado");
}

FSlateColor SClaudeToolbar::GetAuthBadgeColor() const
{
	const FClaudeAuthManager& Auth = FClaudeAuthManager::Get();
	const FClaudeAuthStatus& Status = Auth.GetStatus();

	if (!FClaudeCodeRunner::IsClaudeAvailable())
	{
		return FSlateColor(FLinearColor(1.0f, 0.3f, 0.3f));
	}
	if (!Status.bChecked || (Auth.IsWaitingForLogin() && !Status.bLoggedIn))
	{
		return FSlateColor(FLinearColor(1.0f, 0.8f, 0.0f));
	}
	return Status.bLoggedIn
		? FSlateColor(FLinearColor(0.3f, 0.85f, 0.3f))
		: FSlateColor(FLinearColor(1.0f, 0.3f, 0.3f));
}

#undef LOCTEXT_NAMESPACE
