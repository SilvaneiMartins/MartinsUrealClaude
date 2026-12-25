// Copyright Silvanei Martins. Todos os direitos reservados.

#include "SClaudeToolbar.h"
#include "SClaudeHelp.h"
#include "ClaudeLanguage.h"
#include "ClaudeAuthManager.h"
#include "ClaudeCodeRunner.h"
#include "ClaudeSubsystem.h"
#include "ClaudeSessionManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/MessageDialog.h"
#include "ClaudeCliVersion.h"
#include "ClaudeTheme.h"
#include "ClaudePluginVersion.h"
#include "ClaudeReadOnlyMode.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

const TArray<FClaudeToolbarChoice>& SClaudeToolbar::GetModelChoices()
{
	static const TArray<FClaudeToolbarChoice> Choices = {
		{ FString(), LOCTEXT("ModelDefault", "Padrão"), LOCTEXT("ModelDefaultTip", "Usa o modelo padrão do projeto (Project Settings → Unreal Claude) ou, sem ele, o do Claude Code") },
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
		{ FString(), LOCTEXT("EffortDefault", "Padrão"), LOCTEXT("EffortDefaultTip", "Usa o esforço padrão do projeto (Project Settings → Unreal Claude) ou, sem ele, o do Claude Code") },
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
	OnFontSmaller = InArgs._OnFontSmaller;
	OnFontLarger = InArgs._OnFontLarger;
	bFontButtonsEnabled = InArgs._bFontButtonsEnabled;
	OnOpenConversation = InArgs._OnOpenConversation;
	OnDeleteConversation = InArgs._OnDeleteConversation;
	OnClear = InArgs._OnClear;
	OnExport = InArgs._OnExport;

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

			// Size of Claude's text
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("FontSmaller", "A−"))
				.ContentPadding(this, &SClaudeToolbar::GetButtonPadding)
				.IsEnabled_Lambda([this]() { return bFontButtonsEnabled.Get(); })
				.ToolTipText(LOCTEXT("FontSmallerTip", "Diminuir o texto das respostas do Claude"))
				.OnClicked_Lambda([this]() { OnFontSmaller.ExecuteIfBound(); return FReply::Handled(); })
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(2.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("FontLarger", "A+"))
				.ContentPadding(this, &SClaudeToolbar::GetButtonPadding)
				.IsEnabled_Lambda([this]() { return bFontButtonsEnabled.Get(); })
				.ToolTipText(LOCTEXT("FontLargerTip", "Aumentar o texto das respostas do Claude"))
				.OnClicked_Lambda([this]() { OnFontLarger.ExecuteIfBound(); return FReply::Handled(); })
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(6.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton)
				.Text_Lambda([this]() { return bCompact.Get() ? LOCTEXT("NewSessionCompact", "+") : LOCTEXT("NewSession", "Nova conversa"); })
				.ContentPadding(this, &SClaudeToolbar::GetButtonPadding)
				.OnClicked_Lambda([this]() { OnNewSession.ExecuteIfBound(); return FReply::Handled(); })
				.ToolTipText(LOCTEXT("NewSessionTip", "Começar uma nova conversa em outra aba"))
			]

			// Saved conversations
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SComboButton)
				.OnGetMenuContent(this, &SClaudeToolbar::BuildHistoryMenu)
				.ToolTipText(LOCTEXT("HistoryTip", "Abrir uma conversa anterior"))
				.ButtonContent()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("History", "Histórico"))
				]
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

			// Questions and answers about every feature
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SButton)
				.Text_Lambda([this]() { return bCompact.Get() ? LOCTEXT("HelpCompact", "?") : LOCTEXT("Help", "Ajuda"); })
				.ContentPadding(this, &SClaudeToolbar::GetButtonPadding)
				.ToolTipText(LOCTEXT("HelpTip", "Perguntas e respostas sobre todas as funções do painel"))
				.OnClicked_Lambda([]() { SClaudeHelp::OpenWindow(); return FReply::Handled(); })
			]
		]
	];

	// Kick off the first status check as soon as the panel opens
	if (!FClaudeAuthManager::Get().GetStatus().bChecked)
	{
		FClaudeAuthManager::Get().RefreshStatus();
	}
}

TSharedRef<SWidget> SClaudeToolbar::MakeChoicePicker(const FText& Caption, const FText& Tooltip, const TArray<FClaudeToolbarChoice>& Choices, TAttribute<FString> Current,
	FOnToolbarChoiceChanged OnChanged, TAttribute<FString> ProjectDefault)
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
			.ColorAndOpacity(FSlateColor(FClaudeTheme::TextSecondary()))
			.Text_Lambda([Caption, ChoicesPtr, Current, ProjectDefault]()
			{
				const FString Value = Current.Get();
				const FString Default = ProjectDefault.Get();
				if (Value.IsEmpty() && !Default.IsEmpty())
				{
					return FText::Format(LOCTEXT("PickerCaptionProjectDefault", "{0}: Padrão do projeto ({1})"), Caption, GetChoiceLabel(*ChoicesPtr, Default));
				}
				return FText::Format(LOCTEXT("PickerCaption", "{0}: {1}"), Caption, GetChoiceLabel(*ChoicesPtr, Value));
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

	// Claude Code version / update
	{
		FClaudeCliVersion& Version = FClaudeCliVersion::Get();
		FText VersionLabel;
		if (Version.IsChecking())
		{
			VersionLabel = LOCTEXT("CliVersionChecking", "Claude Code: verificando versão...");
		}
		else if (Version.IsUpdateAvailable())
		{
			VersionLabel = FText::Format(LOCTEXT("CliVersionUpdate", "Atualizar Claude Code ({0} → {1})..."),
				FText::FromString(Version.GetInstalledVersion()), FText::FromString(Version.GetLatestVersion()));
		}
		else if (!Version.GetInstalledVersion().IsEmpty())
		{
			VersionLabel = FText::Format(Version.GetLatestVersion().IsEmpty()
				? LOCTEXT("CliVersionUnknownLatest", "Claude Code {0} (verificar atualização)")
				: LOCTEXT("CliVersionCurrent", "Claude Code {0} (atualizado)"),
				FText::FromString(Version.GetInstalledVersion()));
		}
		else
		{
			VersionLabel = LOCTEXT("CliVersionUnknown", "Verificar versão do Claude Code");
		}

		MenuBuilder.AddMenuEntry(
			VersionLabel,
			LOCTEXT("CliVersionTip", "Compara 'claude --version' com a última versão publicada; se houver atualização, abre um terminal com 'claude update'"),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([]()
				{
					FClaudeCliVersion& V = FClaudeCliVersion::Get();
					if (V.IsUpdateAvailable())
					{
						V.LaunchUpdate();
					}
					else
					{
						V.Refresh(true);
					}
				}),
				FCanExecuteAction::CreateLambda([bCliAvailable]() { return bCliAvailable && !FClaudeCliVersion::Get().IsChecking(); })));
	}

	// Plugin version / update
	{
		FClaudePluginVersion& Version = FClaudePluginVersion::Get();
		const FText Installed = FText::FromString(Version.GetInstalledVersion());
		FText VersionLabel;
		if (Version.IsChecking())
		{
			VersionLabel = LOCTEXT("PluginVersionChecking", "Martins Unreal Claude: verificando versão...");
		}
		else if (Version.IsUpdateAvailable())
		{
			VersionLabel = FText::Format(LOCTEXT("PluginVersionUpdate", "Nova versão do plugin ({0} → {1})..."),
				Installed, FText::FromString(Version.GetLatestVersion()));
		}
		else
		{
			VersionLabel = FText::Format(Version.GetLatestVersion().IsEmpty()
				? LOCTEXT("PluginVersionUnknownLatest", "Martins Unreal Claude {0} (verificar atualização)")
				: LOCTEXT("PluginVersionCurrent", "Martins Unreal Claude {0} (atualizado)"),
				Installed);
		}

		MenuBuilder.AddMenuEntry(
			VersionLabel,
			LOCTEXT("PluginVersionTip", "Compara a versão do plugin com a última release no GitHub; se houver uma nova, abre a página dela"),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([]()
				{
					FClaudePluginVersion& V = FClaudePluginVersion::Get();
					if (V.IsUpdateAvailable())
					{
						V.OpenReleasePage();
					}
					else
					{
						V.Refresh(true);
					}
				}),
				FCanExecuteAction::CreateLambda([]() { return !FClaudePluginVersion::Get().IsChecking(); })));
	}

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
		LOCTEXT("ReadOnlyMode", "Somente leitura"),
		LOCTEXT("ReadOnlyModeTip", "O Claude só consulta: lê arquivos, atores, Blueprints, assets e logs, mas não escreve arquivos, não roda comandos e não altera o nível (também: /somenteleitura)"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([]() { FClaudeReadOnlyMode::SetEnabled(!FClaudeReadOnlyMode::IsEnabled()); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([]() { return FClaudeReadOnlyMode::IsEnabled(); })),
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
		LOCTEXT("RestoreContext", "Restaurar última conversa"),
		LOCTEXT("RestoreContextTip", "Abre a conversa salva mais recente (as outras ficam em Histórico)"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([this]() { OnRestoreSession.ExecuteIfBound(); }),
			FCanExecuteAction::CreateLambda([this]() { return bRestoreEnabled.Get(); })));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("Clear", "Limpar chat"),
		LOCTEXT("ClearTip", "Limpa as mensagens exibidas e o histórico"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this]() { OnClear.ExecuteIfBound(); })));
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ExportConversation", "Exportar para Markdown"),
		LOCTEXT("ExportConversationTip", "Salva esta conversa como .md em Saved/UnrealClaude/Exports (também: /exportar)"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([this]() { OnExport.ExecuteIfBound(); })));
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
	MenuBuilder.AddSubMenu(
		LOCTEXT("PanelLanguage", "Idioma do painel (Language)"),
		LOCTEXT("PanelLanguageTip", "Idioma dos textos do plugin. Não muda o idioma do editor nem o das respostas: o Claude responde no idioma em que você escreve"),
		FNewMenuDelegate::CreateLambda([](FMenuBuilder& SubMenu)
		{
			auto AddLanguage = [&SubMenu](EClaudePanelLanguage Language, const FText& Name)
			{
				SubMenu.AddMenuEntry(Name, FText::GetEmpty(), FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateLambda([Language]() { FClaudeLanguage::Choose(Language); }),
						FCanExecuteAction(),
						FIsActionChecked::CreateLambda([Language]() { return FClaudeLanguage::Get() == Language; })),
					NAME_None,
					EUserInterfaceActionType::RadioButton);
			};
			// Always written in their own language
			AddLanguage(EClaudePanelLanguage::Portuguese, FText::FromString(TEXT("Português (Brasil)")));
			AddLanguage(EClaudePanelLanguage::English, FText::FromString(TEXT("English")));
		}));
	MenuBuilder.EndSection();

	return MenuBuilder.MakeWidget();
}

namespace
{
	/** "Hoje 14:05" / "Ontem 09:12" / "21/12 18:40" in local time */
	FText FormatConversationTime(const FDateTime& Utc)
	{
		const FDateTime Local = Utc + (FDateTime::Now() - FDateTime::UtcNow());
		const FDateTime Today = FDateTime::Now().GetDate();
		const FString Time = Local.ToString(TEXT("%H:%M"));
		if (Local.GetDate() == Today)
		{
			return FText::Format(LOCTEXT("ConversationToday", "Hoje {0}"), FText::FromString(Time));
		}
		if (Local.GetDate() == Today - FTimespan::FromDays(1))
		{
			return FText::Format(LOCTEXT("ConversationYesterday", "Ontem {0}"), FText::FromString(Time));
		}
		return FText::FromString(Local.ToString(FClaudeLanguage::IsEnglish() ? TEXT("%Y-%m-%d %H:%M") : TEXT("%d/%m %H:%M")));
	}

	constexpr int32 MaxConversationsInMenu = 30;
}

namespace
{
	const FText GeneralTopicLabel = LOCTEXT("GeneralTopic", "Geral");

	/** Small modal text prompt; returns an empty string when cancelled */
	FString PromptForText(const FText& Title, const FText& Hint)
	{
		TSharedPtr<FString> Result = MakeShared<FString>();
		TSharedPtr<SEditableTextBox> TextBox;
		TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(Title)
			.ClientSize(FVector2D(380.0f, 110.0f))
			.SupportsMaximize(false)
			.SupportsMinimize(false);
		TWeakPtr<SWindow> WeakWindow = Window;

		auto Accept = [Result, WeakWindow](const FText& Text)
		{
			*Result = Text.ToString().TrimStartAndEnd();
			if (TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
			{
				Pinned->RequestDestroyWindow();
			}
		};

		Window->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(12.0f, 12.0f, 12.0f, 8.0f)
			[
				SAssignNew(TextBox, SEditableTextBox)
				.HintText(Hint)
				.OnTextCommitted_Lambda([Accept](const FText& Text, ETextCommit::Type Commit)
				{
					if (Commit == ETextCommit::OnEnter)
					{
						Accept(Text);
					}
				})
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(12.0f, 0.0f, 12.0f, 12.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("PromptCancel", "Cancelar"))
					.OnClicked_Lambda([WeakWindow]()
					{
						if (TSharedPtr<SWindow> Pinned = WeakWindow.Pin())
						{
							Pinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(8.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
					.Text(LOCTEXT("PromptOk", "Criar"))
					.OnClicked_Lambda([Accept, &TextBox]()
					{
						Accept(TextBox->GetText());
						return FReply::Handled();
					})
				]
			]);

		Window->SetWidgetToFocusOnActivate(TextBox);
		FSlateApplication::Get().AddModalWindow(Window, nullptr);
		return *Result;
	}
}

TSharedRef<SWidget> SClaudeToolbar::MakeConversationRow(const FClaudeConversationInfo& Info, bool bIsCurrent) const
{
	const FString Id = Info.Id;
	const FText Title = Info.Title.IsEmpty() ? LOCTEXT("UntitledConversation", "(sem título)") : FText::FromString(Info.Title);
	const FText Details = FText::Format(LOCTEXT("ConversationDetails", "{0}  ·  {1}  ·  {2} {2}|plural(one=troca,other=trocas)"),
		FormatConversationTime(Info.LastUpdated), GetChoiceLabel(GetModelChoices(), Info.Model), Info.ExchangeCount);

	return SNew(SHorizontalBox)

		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(6.0f, 3.0f))
			.ToolTipText(bIsCurrent ? LOCTEXT("CurrentConversationTip", "Conversa atual") : LOCTEXT("OpenConversationTip", "Abrir esta conversa"))
			.OnClicked_Lambda([this, Id]()
			{
				FSlateApplication::Get().DismissAllMenus();
				OnOpenConversation.ExecuteIfBound(Id);
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(bIsCurrent ? FText::Format(LOCTEXT("CurrentConversationTitle", "● {0}"), Title) : Title)
					.Font(FCoreStyle::GetDefaultFontStyle(bIsCurrent ? "Bold" : "Regular", 9))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(Details)
					.TextStyle(FAppStyle::Get(), "SmallText")
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
			]
		]

		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(6.0f, 2.0f))
			.ToolTipText(LOCTEXT("DeleteConversationTip", "Excluir esta conversa"))
			.OnClicked_Lambda([this, Id]()
			{
				FSlateApplication::Get().DismissAllMenus();
				OnDeleteConversation.ExecuteIfBound(Id);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(LOCTEXT("DeleteConversation", "×"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]
		];
}

void SClaudeToolbar::AddTopicActions(FMenuBuilder& MenuBuilder, const TArray<FString>& Topics) const
{
	FClaudeCodeSubsystem& Subsystem = FClaudeCodeSubsystem::Get();
	const FString CurrentTopic = Subsystem.GetCurrentConversationTopic();

	MenuBuilder.BeginSection("Topics", LOCTEXT("TopicsSection", "Assunto"));

	MenuBuilder.AddSubMenu(
		FText::Format(LOCTEXT("CurrentTopicMenu", "Assunto desta conversa: {0}"),
			CurrentTopic.IsEmpty() ? GeneralTopicLabel : FText::FromString(CurrentTopic)),
		LOCTEXT("CurrentTopicMenuTip", "Mover a conversa atual para um assunto"),
		FNewMenuDelegate::CreateLambda([Topics, CurrentTopic](FMenuBuilder& SubMenu)
		{
			auto AddChoice = [&SubMenu, &CurrentTopic](const FString& Topic, const FText& Label)
			{
				SubMenu.AddMenuEntry(
					Label,
					FText::GetEmpty(),
					FSlateIcon(),
					FUIAction(
						FExecuteAction::CreateLambda([Topic]()
						{
							FClaudeCodeSubsystem& Sub = FClaudeCodeSubsystem::Get();
							Sub.SetConversationTopic(Sub.GetCurrentConversationId(), Topic);
						}),
						FCanExecuteAction(),
						FIsActionChecked::CreateLambda([Topic, CurrentTopic]() { return Topic == CurrentTopic; })),
					NAME_None,
					EUserInterfaceActionType::RadioButton);
			};

			AddChoice(FString(), LOCTEXT("GeneralTopicChoice", "Geral (sem assunto)"));
			for (const FString& Topic : Topics)
			{
				AddChoice(Topic, FText::FromString(Topic));
			}
		}));

	MenuBuilder.AddMenuEntry(
		LOCTEXT("NewTopic", "+ Novo assunto..."),
		LOCTEXT("NewTopicTip", "Criar um assunto e mover a conversa atual para ele"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([]()
		{
			const FString Topic = PromptForText(LOCTEXT("NewTopicTitle", "Novo assunto"), LOCTEXT("NewTopicHint", "Ex.: Animação, Personagem, UI"));
			if (!Topic.IsEmpty())
			{
				FClaudeCodeSubsystem& Sub = FClaudeCodeSubsystem::Get();
				Sub.SetConversationTopic(Sub.GetCurrentConversationId(), Topic);
			}
		})));

	if (Topics.Num() > 0)
	{
		MenuBuilder.AddSubMenu(
			LOCTEXT("DeleteTopicMenu", "Excluir assunto"),
			LOCTEXT("DeleteTopicMenuTip", "As conversas do assunto voltam para Geral; nenhuma conversa é apagada"),
			FNewMenuDelegate::CreateLambda([Topics](FMenuBuilder& SubMenu)
			{
				for (const FString& Topic : Topics)
				{
					SubMenu.AddMenuEntry(
						FText::FromString(Topic),
						FText::GetEmpty(),
						FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([Topic]()
						{
							const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNo,
								FText::Format(LOCTEXT("ConfirmDeleteTopic", "Excluir o assunto \"{0}\"? As conversas dele voltam para Geral."), FText::FromString(Topic)));
							if (Answer == EAppReturnType::Yes)
							{
								FClaudeCodeSubsystem::Get().DeleteConversationTopic(Topic);
							}
						})));
				}
			}));
	}

	MenuBuilder.EndSection();
}

TSharedRef<SWidget> SClaudeToolbar::BuildHistoryMenu() const
{
	FMenuBuilder MenuBuilder(true, nullptr);

	FClaudeCodeSubsystem& Subsystem = FClaudeCodeSubsystem::Get();
	const TArray<FClaudeConversationInfo> Conversations = Subsystem.ListConversations();
	const TArray<FString> Topics = Subsystem.GetConversationTopics();
	const FString CurrentId = Subsystem.GetCurrentConversationId();

	MenuBuilder.BeginSection("Conversations", LOCTEXT("ConversationsSection", "Conversas salvas"));
	if (Conversations.Num() == 0)
	{
		MenuBuilder.AddWidget(
			SNew(SBox)
			.Padding(FMargin(8.0f, 4.0f))
			[
				SNew(STextBlock)
				.Text(LOCTEXT("NoConversations", "Nenhuma conversa salva ainda."))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			],
			FText::GetEmpty());
	}
	else if (Topics.Num() == 0)
	{
		// No subjects yet: plain list, most recent first
		for (int32 i = 0; i < Conversations.Num() && i < MaxConversationsInMenu; ++i)
		{
			MenuBuilder.AddWidget(MakeConversationRow(Conversations[i], Conversations[i].Id == CurrentId), FText::GetEmpty(), true);
		}
		if (Conversations.Num() > MaxConversationsInMenu)
		{
			MenuBuilder.AddWidget(
				SNew(SBox)
				.Padding(FMargin(8.0f, 2.0f))
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("MoreConversations", "... e mais {0} na pasta de conversas"), Conversations.Num() - MaxConversationsInMenu))
					.TextStyle(FAppStyle::Get(), "SmallText")
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				],
				FText::GetEmpty());
		}
	}
	else
	{
		// One submenu per subject, then "Geral" for conversations without one
		TArray<FString> Groups = Topics;
		Groups.Add(FString());
		for (const FString& Group : Groups)
		{
			TArray<FClaudeConversationInfo> InGroup = Conversations.FilterByPredicate(
				[&Group](const FClaudeConversationInfo& Info) { return Info.Topic == Group; });
			if (Group.IsEmpty() && InGroup.Num() == 0)
			{
				continue;
			}

			const bool bHasCurrent = InGroup.ContainsByPredicate([&CurrentId](const FClaudeConversationInfo& Info) { return Info.Id == CurrentId; });
			const FText GroupName = Group.IsEmpty() ? GeneralTopicLabel : FText::FromString(Group);
			MenuBuilder.AddSubMenu(
				FText::Format(bHasCurrent ? LOCTEXT("TopicGroupCurrent", "● {0} ({1})") : LOCTEXT("TopicGroup", "{0} ({1})"), GroupName, InGroup.Num()),
				FText::GetEmpty(),
				FNewMenuDelegate::CreateLambda([this, InGroup, CurrentId](FMenuBuilder& SubMenu)
				{
					if (InGroup.Num() == 0)
					{
						SubMenu.AddWidget(
							SNew(SBox)
							.Padding(FMargin(8.0f, 4.0f))
							[
								SNew(STextBlock)
								.Text(LOCTEXT("EmptyTopic", "Nenhuma conversa neste assunto ainda."))
								.ColorAndOpacity(FSlateColor::UseSubduedForeground())
							],
							FText::GetEmpty());
					}
					for (int32 i = 0; i < InGroup.Num() && i < MaxConversationsInMenu; ++i)
					{
						SubMenu.AddWidget(MakeConversationRow(InGroup[i], InGroup[i].Id == CurrentId), FText::GetEmpty(), true);
					}
				}));
		}
	}
	MenuBuilder.EndSection();

	AddTopicActions(MenuBuilder, Topics);

	MenuBuilder.AddMenuSeparator();
	MenuBuilder.AddMenuEntry(
		LOCTEXT("OpenConversationsFolder", "Abrir pasta das conversas"),
		LOCTEXT("OpenConversationsFolderTip", "Saved/UnrealClaude/Conversations: um arquivo JSON por conversa"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateLambda([]()
		{
			const FString Folder = FPaths::ConvertRelativePathToFull(FClaudeSessionManager::GetConversationsDirectory());
			IFileManager::Get().MakeDirectory(*Folder, true);
			FPlatformProcess::ExploreFolder(*Folder);
		})));

	return MenuBuilder.MakeWidget();
}

FMargin SClaudeToolbar::GetButtonPadding() const
{
	return bCompact.Get() ? FMargin(0.0f, 2.0f) : FMargin(4.0f, 2.0f);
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
		return FSlateColor(FClaudeTheme::Error());
	}
	if (!Status.bChecked || (Auth.IsWaitingForLogin() && !Status.bLoggedIn))
	{
		return FSlateColor(FClaudeTheme::Caution());
	}
	return Status.bLoggedIn
		? FSlateColor(FClaudeTheme::Success())
		: FSlateColor(FClaudeTheme::Error());
}

#undef LOCTEXT_NAMESPACE
