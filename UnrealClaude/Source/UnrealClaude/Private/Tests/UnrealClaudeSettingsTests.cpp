// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the project and local settings: the project's default model / effort behind the chat's
 * "Padrão", the MCP port fallback and the Claude Code CLI path override. Every test restores the
 * settings it changes (in memory only, nothing is saved).
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UnrealClaudeSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FUnrealClaudeSettingsSpec,
	"UnrealClaude.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FUnrealClaudeSettingsSpec)

void FUnrealClaudeSettingsSpec::Define()
{
	It("uses the project's default model and effort when the chat is on Padrão", [this]()
	{
		UUnrealClaudeSettings* Settings = GetMutableDefault<UUnrealClaudeSettings>();
		const FString OldModel = Settings->DefaultModel;
		const FString OldEffort = Settings->DefaultEffort;

		Settings->DefaultModel = TEXT("sonnet");
		Settings->DefaultEffort = TEXT("high");
		TestEqual(TEXT("Padrão -> project model"), UUnrealClaudeSettings::ResolveModel(FString()), FString(TEXT("sonnet")));
		TestEqual(TEXT("chosen model wins"), UUnrealClaudeSettings::ResolveModel(TEXT("opus")), FString(TEXT("opus")));
		TestEqual(TEXT("Padrão -> project effort"), UUnrealClaudeSettings::ResolveEffort(FString()), FString(TEXT("high")));
		TestEqual(TEXT("chosen effort wins"), UUnrealClaudeSettings::ResolveEffort(TEXT("low")), FString(TEXT("low")));

		Settings->DefaultModel.Empty();
		Settings->DefaultEffort.Empty();
		TestTrue(TEXT("no project default -> CLI default"), UUnrealClaudeSettings::ResolveModel(FString()).IsEmpty());
		TestTrue(TEXT("no project effort -> CLI default"), UUnrealClaudeSettings::ResolveEffort(FString()).IsEmpty());

		Settings->DefaultModel = OldModel;
		Settings->DefaultEffort = OldEffort;
	});

	It("offers the same choices as the chat pickers", [this]()
	{
		TestTrue(TEXT("models"), UUnrealClaudeSettings::GetModelOptions().Contains(TEXT("opus")));
		TestTrue(TEXT("models keep the empty default"), UUnrealClaudeSettings::GetModelOptions().Contains(FString()));
		TestTrue(TEXT("efforts"), UUnrealClaudeSettings::GetEffortOptions().Contains(TEXT("max")));
	});

	It("falls back to port 3000 when the setting is out of range", [this]()
	{
		UUnrealClaudeUserSettings* Settings = GetMutableDefault<UUnrealClaudeUserSettings>();
		const int32 OldPort = Settings->MCPServerPort;

		Settings->MCPServerPort = 3123;
		TestEqual(TEXT("custom port"), UUnrealClaudeUserSettings::GetMCPServerPort(), 3123u);
		Settings->MCPServerPort = 80;
		TestEqual(TEXT("privileged port refused"), UUnrealClaudeUserSettings::GetMCPServerPort(), 3000u);
		Settings->MCPServerPort = 70000;
		TestEqual(TEXT("too large refused"), UUnrealClaudeUserSettings::GetMCPServerPort(), 3000u);

		Settings->MCPServerPort = OldPort;
	});

	It("uses the CLI path from the setting only when the file exists", [this]()
	{
		UUnrealClaudeUserSettings* Settings = GetMutableDefault<UUnrealClaudeUserSettings>();
		const FString OldPath = Settings->ClaudeCliPath.FilePath;

		Settings->ClaudeCliPath.FilePath.Empty();
		TestTrue(TEXT("empty setting"), UUnrealClaudeUserSettings::GetClaudeCliOverride().IsEmpty());

		Settings->ClaudeCliPath.FilePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("NaoExiste"), TEXT("claude.exe"));
		TestTrue(TEXT("missing file"), UUnrealClaudeUserSettings::GetClaudeCliOverride().IsEmpty());

		const FString FakeCli = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UnrealClaudeTests"), TEXT("claude-fake.cmd")));
		FFileHelper::SaveStringToFile(TEXT("@echo 1.0.0"), *FakeCli);
		Settings->ClaudeCliPath.FilePath = TEXT("\"") + FakeCli + TEXT("\"");
		TestEqual(TEXT("existing file, quotes removed"), UUnrealClaudeUserSettings::GetClaudeCliOverride(), FakeCli);
		IFileManager::Get().Delete(*FakeCli);

		Settings->ClaudeCliPath.FilePath = OldPath;
	});
}

#endif
