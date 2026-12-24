// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for read-only mode (FClaudeReadOnlyMode): MCP tools that change things are refused before
 * running, query tools still run, and the CLI line gets --disallowedTools. The previous setting is
 * restored after each test.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeReadOnlyMode.h"
#include "ClaudeCodeRunner.h"
#include "MCP/MCPToolRegistry.h"
#include "Dom/JsonObject.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FClaudeReadOnlyModeSpec,
	"UnrealClaude.ReadOnlyMode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	bool bWasEnabled = false;
END_DEFINE_SPEC(FClaudeReadOnlyModeSpec)

void FClaudeReadOnlyModeSpec::Define()
{
	BeforeEach([this]()
	{
		bWasEnabled = FClaudeReadOnlyMode::IsEnabled();
	});

	AfterEach([this]()
	{
		FClaudeReadOnlyMode::SetEnabled(bWasEnabled);
	});

	It("only lets read-only tools through while enabled", [this]()
	{
		FClaudeReadOnlyMode::SetEnabled(false);
		TestTrue(TEXT("off: modifying allowed"), FClaudeReadOnlyMode::AllowsTool(false));

		FClaudeReadOnlyMode::SetEnabled(true);
		TestTrue(TEXT("on: read-only allowed"), FClaudeReadOnlyMode::AllowsTool(true));
		TestFalse(TEXT("on: modifying blocked"), FClaudeReadOnlyMode::AllowsTool(false));
	});

	It("refuses a modifying MCP tool before it runs and keeps query tools working", [this]()
	{
		FMCPToolRegistry Registry;
		FClaudeReadOnlyMode::SetEnabled(true);

		const FMCPToolResult Blocked = Registry.ExecuteTool(TEXT("move_actor"), MakeShared<FJsonObject>());
		TestFalse(TEXT("move_actor fails"), Blocked.bSuccess);
		TestTrue(TEXT("says why"), Blocked.Message.Contains(TEXT("read-only mode")));

		const FMCPToolResult Query = Registry.ExecuteTool(TEXT("get_output_log"), MakeShared<FJsonObject>());
		TestFalse(TEXT("get_output_log not blocked"), Query.Message.Contains(TEXT("read-only mode")));
	});

	It("passes the blocked Claude Code tools as --disallowedTools", [this]()
	{
		FClaudeRequestConfig Config;
		Config.Prompt = TEXT("teste");
		Config.AllowedTools = FClaudeReadOnlyMode::GetCliAllowedTools();
		Config.DisallowedTools = FClaudeReadOnlyMode::GetCliBlockedTools();

		FClaudeCodeRunner Runner;
		const FString CommandLine = Runner.TestOnly_BuildCommandLine(Config);
		TestTrue(TEXT("disallowed"), CommandLine.Contains(TEXT("--disallowedTools \"Write,Edit,MultiEdit,NotebookEdit,Bash\"")));
		TestTrue(TEXT("allowed"), CommandLine.Contains(TEXT("--allowedTools \"Read,Grep,Glob,mcp__unrealclaude__*\"")));
	});

	It("tells Claude about the mode in the system prompt", [this]()
	{
		TestTrue(TEXT("note"), FClaudeReadOnlyMode::GetSystemPromptNote().Contains(TEXT("READ-ONLY MODE")));
	});
}

#endif
