// Copyright Silvanei Martins. Todos os direitos reservados.

#include "UnrealClaudeModule.h"
#include "ClaudeLanguage.h"
#include "UnrealClaudeCommands.h"
#include "UnrealClaudeSettings.h"
#include "UnrealClaudeStyle.h"
#include "ClaudeEditorWidget.h"
#include "ClaudeCodeRunner.h"
#include "ClaudeSubsystem.h"
#include "ScriptExecutionManager.h"
#include "MCP/UnrealClaudeMCPServer.h"
#include "ProjectContext.h"
#include "ClaudeLogCapture.h"
#include "ClaudeCliVersion.h"
#include "ClaudePluginVersion.h"
#include "ClaudeErrorWatcher.h"

#include "Framework/Docking/TabManager.h"
#include "Framework/Docking/LayoutExtender.h"
#include "Framework/Notifications/NotificationManager.h"
#include "LevelEditor.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Framework/Application/SlateApplication.h"
#include "HttpServerModule.h"
#include "Misc/ConfigCacheIni.h"

DEFINE_LOG_CATEGORY(LogUnrealClaude);

#define LOCTEXT_NAMESPACE "UnrealClaude"

static const FName ClaudeTabName("ClaudeAssistant");

void FUnrealClaudeModule::StartupModule()
{
	UE_LOG(LogUnrealClaude, Warning, TEXT("=== UnrealClaude BUILD 20260107-1450 THREAD_TESTS_DISABLED ==="));

	// Before anything that shows or stores a text
	FClaudeLanguage::Startup();

	// Capture errors from the start so "Anexar log" also sees what happened while the editor loaded
	FClaudeLogCapture::Get().Start();
	FClaudeErrorWatcher::Get().Start();
	FClaudeCliVersion::Get().Start();
	FClaudePluginVersion::Get().Start();

	FUnrealClaudeStyle::Register();
	FUnrealClaudeCommands::Register();

	PluginCommands = MakeShared<FUICommandList>();

	PluginCommands->MapAction(
		FUnrealClaudeCommands::Get().OpenClaudePanel,
		FExecuteAction::CreateStatic(&FUnrealClaudeModule::OpenChatPanel),
		FCanExecuteAction()
	);

	PluginCommands->MapAction(
		FUnrealClaudeCommands::Get().QuickAsk,
		FExecuteAction::CreateLambda([]()
		{
			TSharedRef<SWindow> QuickAskWindow = SNew(SWindow)
				.Title(LOCTEXT("QuickAskTitle", "Quick Ask Claude"))
				.ClientSize(FVector2D(500, 100))
				.SupportsMinimize(false)
				.SupportsMaximize(false);

			TSharedPtr<SEditableTextBox> InputBox;

			QuickAskWindow->SetContent(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.Padding(10)
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(LOCTEXT("QuickAskLabel", "Faça uma pergunta rápida ao Claude:"))
				]
				+ SVerticalBox::Slot()
				.Padding(10, 0, 10, 10)
				.FillHeight(1.0f)
				[
					SAssignNew(InputBox, SEditableTextBox)
					.HintText(LOCTEXT("QuickAskHint", "Escreva a pergunta e pressione Enter..."))
					.OnTextCommitted_Lambda([QuickAskWindow](const FText& Text, ETextCommit::Type CommitType)
					{
						if (CommitType == ETextCommit::OnEnter && !Text.IsEmpty())
						{
							QuickAskWindow->RequestDestroyWindow();

							FString Prompt = Text.ToString();
							FClaudePromptOptions Options;
							Options.bIncludeEngineContext = true;
							Options.bIncludeProjectContext = true;
							// Same model / effort the user picked in the chat panel
							GConfig->GetString(TEXT("UnrealClaude.Chat"), TEXT("Model"), Options.Model, GEditorPerProjectIni);
							GConfig->GetString(TEXT("UnrealClaude.Chat"), TEXT("Effort"), Options.Effort, GEditorPerProjectIni);
							FClaudeCodeSubsystem::Get().SendPrompt(
								Prompt,
								FOnClaudeResponse::CreateLambda([](const FString& Response, bool bSuccess)
								{
									FNotificationInfo Info(FText::FromString(
										bSuccess
											? (Response.Len() > 300 ? Response.Left(300) + TEXT("...") : Response)
											: CLAUDE_TEXT("ErrorMessage", "Erro: {0}", Response)));
									Info.ExpireDuration = bSuccess ? 15.0f : 5.0f;
									Info.bUseLargeFont = false;
									Info.bUseSuccessFailIcons = true;
									FSlateNotificationManager::Get().AddNotification(Info);
								}),
								Options
							);
						}
					})
				]
			);

			FSlateApplication::Get().AddWindow(QuickAskWindow);

			if (InputBox.IsValid())
			{
				FSlateApplication::Get().SetKeyboardFocus(InputBox);
			}
		}),
		FCanExecuteAction::CreateLambda([]()
		{
			return FClaudeCodeRunner::IsClaudeAvailable();
		})
	);

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		ClaudeTabName,
		FOnSpawnTab::CreateLambda([](const FSpawnTabArgs& Args) -> TSharedRef<SDockTab>
		{
			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				.Label(LOCTEXT("ClaudeTabTitle", "Martins Unreal Claude"))
				[
					SNew(SClaudeEditorWidget)
				];
		}))
		.SetDisplayName(LOCTEXT("ClaudeTabTitle", "Martins Unreal Claude"))
		.SetTooltipText(LOCTEXT("ClaudeTabTooltip", "Abrir o Martins Unreal Claude: assistente de IA para desenvolvimento no Unreal Engine"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
		.SetIcon(FUnrealClaudeStyle::GetIcon());

	// Defer menu registration until UToolMenus is initialized post-engine-startup
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FUnrealClaudeModule::RegisterMenus));

	FLevelEditorModule& LevelEditorModule = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");
	LevelEditorModule.GetGlobalLevelEditorActions()->Append(PluginCommands.ToSharedRef());

	// Give the panel a home in the default layout: a closed tab in the Details stack,
	// so opening it docks it beside Details rather than in a floating window
	LevelEditorModule.OnRegisterLayoutExtensions().AddLambda([](FLayoutExtender& Extender)
	{
		Extender.ExtendLayout(
			LevelEditorTabIds::LevelEditorSelectionDetails,
			ELayoutExtensionPosition::After,
			FTabManager::FTab(ClaudeTabName, ETabState::ClosedTab));
	});

	if (FClaudeCodeRunner::IsClaudeAvailable())
	{
		UE_LOG(LogUnrealClaude, Log, TEXT("Claude CLI found at: %s"), *FClaudeCodeRunner::GetClaudePath());
	}
	else
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("Claude CLI not found. Please install with: npm install -g @anthropic-ai/claude-code"));
	}

	StartMCPServer();

	// Kick off project-context gather; first GetContext call after this will use the cached result
	FProjectContextManager::Get().RefreshContext();

	// First Get() call constructs the singleton, which lazily creates script directories
	FScriptExecutionManager::Get();
}

void FUnrealClaudeModule::ShutdownModule()
{
	UE_LOG(LogUnrealClaude, Log, TEXT("UnrealClaude module shutting down"));

	StopMCPServer();

	FClaudePluginVersion::Get().Stop();
	FClaudeCliVersion::Get().Stop();
	FClaudeErrorWatcher::Get().Stop();
	FClaudeLogCapture::Get().Stop();

	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);

	FUnrealClaudeCommands::Unregister();

	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(ClaudeTabName);
	FUnrealClaudeStyle::Unregister();
}

FUnrealClaudeModule& FUnrealClaudeModule::Get()
{
	return FModuleManager::LoadModuleChecked<FUnrealClaudeModule>("UnrealClaude");
}

void FUnrealClaudeModule::OpenChatPanel()
{
	// Invoke through the Level Editor's tab manager so the layout extension places
	// the tab next to Details instead of opening a floating window
	FLevelEditorModule& LevelEditor = FModuleManager::LoadModuleChecked<FLevelEditorModule>("LevelEditor");
	if (TSharedPtr<FTabManager> LevelEditorTabs = LevelEditor.GetLevelEditorTabManager())
	{
		LevelEditorTabs->TryInvokeTab(ClaudeTabName);
	}
	else
	{
		FGlobalTabmanager::Get()->TryInvokeTab(ClaudeTabName);
	}
}

bool FUnrealClaudeModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded("UnrealClaude");
}

void FUnrealClaudeModule::RegisterMenus()
{
	// Owner scope ensures our entries can be cleanly removed by UToolMenus::UnregisterOwner on shutdown
	FToolMenuOwnerScoped OwnerScoped(this);

	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		FToolMenuSection& Section = Menu->FindOrAddSection("UnrealClaude");

		Section.AddMenuEntryWithCommandList(
			FUnrealClaudeCommands::Get().OpenClaudePanel,
			PluginCommands,
			LOCTEXT("OpenClaudeMenuItem", "Martins Unreal Claude"),
			LOCTEXT("OpenClaudeMenuItemTooltip", "Abrir o painel de chat do Martins Unreal Claude"),
			FUnrealClaudeStyle::GetIcon()
		);

		Section.AddMenuEntryWithCommandList(
			FUnrealClaudeCommands::Get().QuickAsk,
			PluginCommands,
			LOCTEXT("QuickAskMenuItem", "Quick Ask Claude"),
			LOCTEXT("QuickAskMenuItemTooltip", "Fazer uma pergunta rápida ao Claude"),
			FUnrealClaudeStyle::GetIcon()
		);
	}

	{
		UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("UnrealClaude");
		
		Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			FUnrealClaudeCommands::Get().OpenClaudePanel,
			LOCTEXT("ClaudeToolbarButton", "Claude"),
			LOCTEXT("ClaudeToolbarTooltip", "Abrir o Martins Unreal Claude"),
			FUnrealClaudeStyle::GetIcon()
		));
	}
}

void FUnrealClaudeModule::UnregisterMenus()
{
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
}

uint32 FUnrealClaudeModule::GetMCPServerPort()
{
	return UUnrealClaudeUserSettings::GetMCPServerPort();
}

void FUnrealClaudeModule::StartMCPServer()
{
	if (MCPServer.IsValid())
	{
		UE_LOG(LogUnrealClaude, Warning, TEXT("MCP Server already exists"));
		return;
	}

	MCPServer = MakeShared<FUnrealClaudeMCPServer>();

	if (!MCPServer->Start(GetMCPServerPort()))
	{
		UE_LOG(LogUnrealClaude, Error, TEXT("Failed to start MCP Server on port %d"), GetMCPServerPort());
		MCPServer.Reset();
	}
}

void FUnrealClaudeModule::StopMCPServer()
{
	if (MCPServer.IsValid())
	{
		MCPServer->Stop();
		MCPServer.Reset();
	}
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FUnrealClaudeModule, UnrealClaude)
