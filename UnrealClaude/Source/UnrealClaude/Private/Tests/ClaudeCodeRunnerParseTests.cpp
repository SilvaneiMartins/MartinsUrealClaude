// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Unit tests for FClaudeCodeRunner's handling of the CLI's stream-json (NDJSON) output:
 * ParseAndEmitNdjsonLine (live events for the chat) and ParseStreamJsonOutput (final text).
 * Lines mirror what `claude -p --output-format stream-json --verbose` prints.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Async/TaskGraphInterfaces.h"
#include "ClaudeCodeRunner.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ClaudeRunnerParseTest
{
	/** Parse lines with a fresh runner and return the events it emitted */
	TArray<FClaudeStreamEvent> Parse(FClaudeCodeRunner& Runner, const TArray<FString>& Lines)
	{
		TSharedRef<TArray<FClaudeStreamEvent>> Events = MakeShared<TArray<FClaudeStreamEvent>>();
		const FOnClaudeStreamEvent OnEvent = FOnClaudeStreamEvent::CreateLambda([Events](const FClaudeStreamEvent& Event)
		{
			Events->Add(Event);
		});

		for (const FString& Line : Lines)
		{
			Runner.TestOnly_ParseNdjsonLine(Line, OnEvent);
		}

		// Events are delivered with AsyncTask(GameThread); tests run on the game thread
		FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
		return *Events;
	}

	TArray<FClaudeStreamEvent> Parse(const FString& Line)
	{
		FClaudeCodeRunner Runner;
		return Parse(Runner, { Line });
	}
}

BEGIN_DEFINE_SPEC(
	FClaudeCodeRunnerParseSpec,
	"UnrealClaude.Runner.StreamJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FClaudeCodeRunnerParseSpec)

void FClaudeCodeRunnerParseSpec::Define()
{
	using namespace ClaudeRunnerParseTest;

	Describe(TEXT("ParseAndEmitNdjsonLine"), [this]()
	{
		It("emits SessionInit with the session id and model", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"abc-123\",\"model\":\"claude-opus-5-5\"}"));
			if (TestEqual(TEXT("one event"), Events.Num(), 1))
			{
				TestTrue(TEXT("SessionInit"), Events[0].Type == EClaudeStreamEventType::SessionInit);
				TestEqual(TEXT("session id"), Events[0].SessionId, FString(TEXT("abc-123")));
				TestEqual(TEXT("model"), Events[0].Model, FString(TEXT("claude-opus-5-5")));
			}
		});

		It("emits TextContent and accumulates assistant text across lines", [this]()
		{
			FClaudeCodeRunner Runner;
			const TArray<FClaudeStreamEvent> Events = Parse(Runner, {
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Olá, \"}]}}"),
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"mundo\"}]}}")
			});
			if (TestEqual(TEXT("two events"), Events.Num(), 2))
			{
				TestTrue(TEXT("TextContent"), Events[0].Type == EClaudeStreamEventType::TextContent);
				TestEqual(TEXT("first text"), Events[0].Text, FString(TEXT("Olá, ")));
			}
			TestEqual(TEXT("accumulated"), Runner.TestOnly_GetAccumulatedText(), FString(TEXT("Olá, mundo")));
		});

		It("emits ToolUse with name, id and the input as JSON", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"toolu_1\",\"name\":\"mcp__unrealclaude__unreal_spawn_actor\",\"input\":{\"class\":\"PointLight\"}}]}}"));
			if (TestEqual(TEXT("one event"), Events.Num(), 1))
			{
				TestTrue(TEXT("ToolUse"), Events[0].Type == EClaudeStreamEventType::ToolUse);
				TestEqual(TEXT("name"), Events[0].ToolName, FString(TEXT("mcp__unrealclaude__unreal_spawn_actor")));
				TestEqual(TEXT("id"), Events[0].ToolCallId, FString(TEXT("toolu_1")));
				TestTrue(TEXT("input JSON"), Events[0].ToolInput.Contains(TEXT("\"class\":\"PointLight\"")));
			}
		});

		It("emits one event per block of a mixed text + tool_use message", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Vou criar.\"},{\"type\":\"tool_use\",\"id\":\"t2\",\"name\":\"Write\",\"input\":{}}]}}"));
			if (TestEqual(TEXT("two events"), Events.Num(), 2))
			{
				TestTrue(TEXT("text first"), Events[0].Type == EClaudeStreamEventType::TextContent);
				TestTrue(TEXT("tool second"), Events[1].Type == EClaudeStreamEventType::ToolUse);
			}
		});

		It("emits ToolResult for string content", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"toolu_1\",\"content\":\"ok\"}]}}"));
			if (TestEqual(TEXT("one event"), Events.Num(), 1))
			{
				TestTrue(TEXT("ToolResult"), Events[0].Type == EClaudeStreamEventType::ToolResult);
				TestEqual(TEXT("tool id"), Events[0].ToolCallId, FString(TEXT("toolu_1")));
				TestEqual(TEXT("content"), Events[0].ToolResultContent, FString(TEXT("ok")));
			}
		});

		It("joins the text blocks of array content with newlines", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"t\",\"content\":[{\"type\":\"text\",\"text\":\"linha 1\"},{\"type\":\"image\"},{\"type\":\"text\",\"text\":\"linha 2\"}]}]}}"));
			if (TestEqual(TEXT("one event"), Events.Num(), 1))
			{
				TestEqual(TEXT("joined"), Events[0].ToolResultContent, FString(TEXT("linha 1\nlinha 2")));
			}
		});

		It("emits Result with duration, turns, cost and text", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"duration_ms\":1234,\"num_turns\":3,\"total_cost_usd\":0.05,\"result\":\"Pronto\"}"));
			if (TestEqual(TEXT("one event"), Events.Num(), 1))
			{
				TestTrue(TEXT("Result"), Events[0].Type == EClaudeStreamEventType::Result);
				TestEqual(TEXT("duration"), Events[0].DurationMs, 1234);
				TestEqual(TEXT("turns"), Events[0].NumTurns, 3);
				TestEqual(TEXT("cost"), Events[0].TotalCostUsd, 0.05f, 0.0001f);
				TestEqual(TEXT("text"), Events[0].ResultText, FString(TEXT("Pronto")));
				TestFalse(TEXT("not an error"), Events[0].bIsError);
			}
		});

		It("reads the token usage of the result", [this]()
		{
			const TArray<FClaudeStreamEvent> Events = Parse(
				TEXT("{\"type\":\"result\",\"total_cost_usd\":0.05,\"usage\":{\"input_tokens\":10,\"cache_creation_input_tokens\":200,\"cache_read_input_tokens\":3000,\"output_tokens\":40},\"result\":\"Pronto\"}"));
			if (TestEqual(TEXT("one event"), Events.Num(), 1))
			{
				const FClaudeUsage& Usage = Events[0].Usage;
				TestEqual(TEXT("input"), Usage.InputTokens, static_cast<int64>(10));
				TestEqual(TEXT("cache write"), Usage.CacheWriteTokens, static_cast<int64>(200));
				TestEqual(TEXT("cache read"), Usage.CacheReadTokens, static_cast<int64>(3000));
				TestEqual(TEXT("output"), Usage.OutputTokens, static_cast<int64>(40));
				TestEqual(TEXT("cost"), Usage.CostUsd, 0.05, 0.0001);
			}
		});

		It("turns stop_reason=refusal into a Refusal event and drops the text", [this]()
		{
			FClaudeCodeRunner Runner;
			AddExpectedError(TEXT("Streaming refusal detected"), EAutomationExpectedErrorFlags::Contains, 1);
			const TArray<FClaudeStreamEvent> Events = Parse(Runner, {
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"parcial\"}]}}"),
				TEXT("{\"type\":\"assistant\",\"message\":{\"stop_reason\":\"refusal\",\"content\":[{\"type\":\"text\",\"text\":\"não deve aparecer\"}]}}")
			});
			if (TestEqual(TEXT("text + refusal"), Events.Num(), 2))
			{
				TestTrue(TEXT("Refusal"), Events[1].Type == EClaudeStreamEventType::Refusal);
				TestTrue(TEXT("is error"), Events[1].bIsError);
			}
			TestTrue(TEXT("WasRefused"), Runner.WasRefused());
			TestTrue(TEXT("accumulated text cleared"), Runner.TestOnly_GetAccumulatedText().IsEmpty());
		});

		It("ignores non-JSON lines, lines without type and empty lines", [this]()
		{
			FClaudeCodeRunner Runner;
			const TArray<FClaudeStreamEvent> Events = Parse(Runner, {
				TEXT("Warning: something printed to stdout"),
				TEXT("{\"no_type\":true}"),
				TEXT("")
			});
			TestEqual(TEXT("no events"), Events.Num(), 0);
		});
	});

	Describe(TEXT("ParseStreamJsonOutput"), [this]()
	{
		It("returns the text of the result message", [this]()
		{
			FClaudeCodeRunner Runner;
			const FString Output = Runner.ParseStreamJsonOutput(
				TEXT("{\"type\":\"system\",\"subtype\":\"init\"}\n")
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"rascunho\"}]}}\n")
				TEXT("{\"type\":\"result\",\"result\":\"Resposta final\"}\n"));
			TestEqual(TEXT("result text"), Output, FString(TEXT("Resposta final")));
		});

		It("falls back to the assistant text blocks without a result message", [this]()
		{
			FClaudeCodeRunner Runner;
			const FString Output = Runner.ParseStreamJsonOutput(
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"A\"}]}}\n")
				TEXT("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"B\"}]}}\n"));
			TestEqual(TEXT("accumulated"), Output, FString(TEXT("AB")));
		});

		It("reports a refusal even when a result text exists", [this]()
		{
			FClaudeCodeRunner Runner;
			AddExpectedError(TEXT("Detected refusal in result event"), EAutomationExpectedErrorFlags::Contains, 1);
			const FString Output = Runner.ParseStreamJsonOutput(
				TEXT("{\"type\":\"result\",\"stop_reason\":\"refusal\",\"result\":\"texto\"}\n"));
			TestTrue(TEXT("refusal message"), Output.Contains(TEXT("recusada")));
		});

		It("returns an error message instead of raw output when nothing parses", [this]()
		{
			FClaudeCodeRunner Runner;
			AddExpectedError(TEXT("Failed to parse stream-json output"), EAutomationExpectedErrorFlags::Contains, 1);
			AddExpectedError(TEXT("not json at all"), EAutomationExpectedErrorFlags::Contains, 1);
			const FString Output = Runner.ParseStreamJsonOutput(TEXT("not json at all"));
			TestTrue(TEXT("error message"), Output.StartsWith(TEXT("Erro:")));
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
