// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Unit tests for FClaudeCodeRunner::BuildCommandLine: the flags passed to `claude -p`
 * (stream-json, permissions, --model / --effort with their injection guard, allowed tools and
 * the PreToolUse approval hook). Building the line also writes prompt files to Saved/UnrealClaude.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "ClaudeCodeRunner.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ClaudeRunnerCommandLineTest
{
	FString Build(const FClaudeRequestConfig& Config)
	{
		FClaudeCodeRunner Runner;
		return Runner.TestOnly_BuildCommandLine(Config);
	}

	FClaudeRequestConfig MakeConfig()
	{
		FClaudeRequestConfig Config;
		Config.Prompt = TEXT("teste");
		Config.bSkipPermissions = true;
		Config.bApproveFileEdits = false;
		Config.AllowedTools = { TEXT("Read"), TEXT("Edit") };
		return Config;
	}

	/** Path given to --settings "..." (empty if absent) */
	FString GetSettingsPath(const FString& CommandLine)
	{
		const FString Flag = TEXT("--settings \"");
		const int32 Start = CommandLine.Find(Flag);
		if (Start == INDEX_NONE)
		{
			return FString();
		}
		const int32 PathStart = Start + Flag.Len();
		const int32 End = CommandLine.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, PathStart);
		return End == INDEX_NONE ? FString() : CommandLine.Mid(PathStart, End - PathStart);
	}
}

BEGIN_DEFINE_SPEC(
	FClaudeCodeRunnerCommandLineSpec,
	"UnrealClaude.Runner.CommandLine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FClaudeCodeRunnerCommandLineSpec)

void FClaudeCodeRunnerCommandLineSpec::Define()
{
	using namespace ClaudeRunnerCommandLineTest;

	It("always uses print mode with stream-json in and out", [this]()
	{
		const FString Line = Build(MakeConfig());
		TestTrue(TEXT("-p"), Line.StartsWith(TEXT("-p ")));
		TestTrue(TEXT("--verbose"), Line.Contains(TEXT("--verbose ")));
		TestTrue(TEXT("output format"), Line.Contains(TEXT("--output-format stream-json ")));
		TestTrue(TEXT("input format"), Line.Contains(TEXT("--input-format stream-json ")));
	});

	It("does not put the prompt on the command line", [this]()
	{
		FClaudeRequestConfig Config = MakeConfig();
		Config.Prompt = TEXT("prompt-que-vai-pelo-stdin");
		TestFalse(TEXT("prompt absent"), Build(Config).Contains(Config.Prompt));
	});

	It("adds --dangerously-skip-permissions only when requested", [this]()
	{
		FClaudeRequestConfig Config = MakeConfig();
		TestTrue(TEXT("on"), Build(Config).Contains(TEXT("--dangerously-skip-permissions")));
		Config.bSkipPermissions = false;
		TestFalse(TEXT("off"), Build(Config).Contains(TEXT("--dangerously-skip-permissions")));
	});

	Describe(TEXT("--model and --effort"), [this]()
	{
		It("are omitted when empty (CLI default)", [this]()
		{
			const FString Line = Build(MakeConfig());
			TestFalse(TEXT("no --model"), Line.Contains(TEXT("--model")));
			TestFalse(TEXT("no --effort"), Line.Contains(TEXT("--effort")));
		});

		It("pass aliases, full ids and [1m] variants through", [this]()
		{
			FClaudeRequestConfig Config = MakeConfig();
			Config.Model = TEXT("opus");
			Config.Effort = TEXT("high");
			FString Line = Build(Config);
			TestTrue(TEXT("--model opus"), Line.Contains(TEXT("--model opus ")));
			TestTrue(TEXT("--effort high"), Line.Contains(TEXT("--effort high ")));

			Config.Model = TEXT("claude-opus-5-5");
			TestTrue(TEXT("full id"), Build(Config).Contains(TEXT("--model claude-opus-5-5 ")));

			Config.Model = TEXT("opus[1m]");
			TestTrue(TEXT("[1m]"), Build(Config).Contains(TEXT("--model opus[1m] ")));
		});

		It("drop values that could inject extra arguments", [this]()
		{
			FClaudeRequestConfig Config = MakeConfig();
			Config.Model = TEXT("opus --dangerously-skip-permissions");
			Config.Effort = TEXT("high\" && calc");
			Config.bSkipPermissions = false;

			AddExpectedError(TEXT("Ignoring invalid model name"), EAutomationExpectedErrorFlags::Contains, 1);
			AddExpectedError(TEXT("Ignoring invalid effort level"), EAutomationExpectedErrorFlags::Contains, 1);

			const FString Line = Build(Config);
			TestFalse(TEXT("no --model"), Line.Contains(TEXT("--model")));
			TestFalse(TEXT("no --effort"), Line.Contains(TEXT("--effort")));
			TestFalse(TEXT("nothing injected"), Line.Contains(TEXT("--dangerously-skip-permissions")) || Line.Contains(TEXT("calc")));
		});
	});

	It("allows the configured tools plus the editor's MCP tools", [this]()
	{
		TestTrue(TEXT("--allowedTools"), Build(MakeConfig()).Contains(TEXT("--allowedTools \"Read,Edit,mcp__unrealclaude__*\"")));
	});

	Describe(TEXT("approval hook"), [this]()
	{
		It("is not added when edits are auto-approved", [this]()
		{
			TestFalse(TEXT("no --settings"), Build(MakeConfig()).Contains(TEXT("--settings")));
		});

		It("points --settings at a PreToolUse hook that asks the editor", [this]()
		{
			FClaudeRequestConfig Config = MakeConfig();
			Config.bApproveFileEdits = true;
			const FString SettingsPath = GetSettingsPath(Build(Config));
			if (!TestFalse(TEXT("--settings present"), SettingsPath.IsEmpty()))
			{
				return;
			}

			FString Json;
			if (!TestTrue(TEXT("settings file written"), FFileHelper::LoadFileToString(Json, *SettingsPath)))
			{
				return;
			}
			TestTrue(TEXT("PreToolUse"), Json.Contains(TEXT("\"PreToolUse\"")));
			TestTrue(TEXT("matches file and shell tools"), Json.Contains(TEXT("Write|Edit|MultiEdit|NotebookEdit|Bash")));
			TestTrue(TEXT("calls the editor"), Json.Contains(TEXT("/claude/permission")));
			TestTrue(TEXT("blocks when the editor does not answer"), Json.Contains(TEXT("exit 2")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
