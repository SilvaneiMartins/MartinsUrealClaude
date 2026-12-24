// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the "live_coding" MCP tool. A real compile would patch the editor running the tests,
 * so they cover the tool info, the status operation, how each compile outcome is reported and the
 * flag that hides the "ask Claude" notification during a tool compile.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "MCP/Tools/MCPTool_LiveCoding.h"
#include "ClaudeLogCapture.h"
#include "Dom/JsonObject.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FMCPLiveCodingToolSpec,
	"UnrealClaude.MCP.Tools.LiveCoding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	FMCPTool_LiveCoding Tool;
END_DEFINE_SPEC(FMCPLiveCodingToolSpec)

void FMCPLiveCodingToolSpec::Define()
{
	It("is a modifying tool named live_coding", [this]()
	{
		const FMCPToolInfo Info = Tool.GetInfo();
		TestEqual(TEXT("name"), Info.Name, FString(TEXT("live_coding")));
		TestFalse(TEXT("not read-only"), Info.Annotations.bReadOnlyHint);
	});

	It("reports the Live Coding status", [this]()
	{
		TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
		Params->SetStringField(TEXT("operation"), TEXT("status"));
		const FMCPToolResult Result = Tool.Execute(Params);
		if (Result.bSuccess)
		{
			TestTrue(TEXT("has availability"), Result.Data.IsValid() && Result.Data->HasField(TEXT("available")));
		}
		else
		{
			TestTrue(TEXT("unavailable explained: ") + Result.Message, Result.Message.Contains(TEXT("only available")));
		}
	});

	It("rejects an unknown operation", [this]()
	{
		TSharedRef<FJsonObject> Params = MakeShared<FJsonObject>();
		Params->SetStringField(TEXT("operation"), TEXT("rebuild"));
		const FMCPToolResult Result = Tool.Execute(Params);
		TestFalse(TEXT("error"), Result.bSuccess);
		TestTrue(TEXT("lists operations"), Result.Message.Contains(TEXT("compile, status")));
	});

	It("reports each compile outcome", [this]()
	{
		const FMCPToolResult Success = FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::Success, FString());
		TestTrue(TEXT("success"), Success.bSuccess);
		TestEqual(TEXT("success result"), Success.Data->GetStringField(TEXT("result")), FString(TEXT("success")));

		const FMCPToolResult NoChanges = FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::NoChanges, FString());
		TestTrue(TEXT("no changes is not an error"), NoChanges.bSuccess);
		TestTrue(TEXT("no changes hints at saving"), NoChanges.Message.Contains(TEXT("saved")));

		const FString Errors = TEXT("- Foo.cpp(12): error C2065: 'Bar': undeclared identifier");
		const FMCPToolResult Failure = FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::Failure, Errors);
		TestFalse(TEXT("failure"), Failure.bSuccess);
		TestTrue(TEXT("failure has the compiler errors"), Failure.Message.Contains(Errors));
		TestTrue(TEXT("failure data"), Failure.Data.IsValid() && Failure.Data->GetStringField(TEXT("result")) == TEXT("failure"));

		const FMCPToolResult NotStarted = FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::NotStarted, TEXT("Hot Reload is active"));
		TestFalse(TEXT("not started"), NotStarted.bSuccess);
		TestTrue(TEXT("not started reason"), NotStarted.Message.Contains(TEXT("Hot Reload is active")));

		TestFalse(TEXT("still compiling"), FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::StillCompiling, FString()).bSuccess);
		TestFalse(TEXT("cancelled"), FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::Cancelled, FString()).bSuccess);
		TestTrue(TEXT("unavailable"), FMCPTool_LiveCoding::MakeCompileResult(ELiveCodingOutcome::Unavailable, FString()).Message.Contains(TEXT("IDE")));
	});

	It("marks tool compiles so the help notification is skipped", [this]()
	{
		FClaudeLogCapture& LogCapture = FClaudeLogCapture::Get();
		LogCapture.SetToolCompileActive(true);
		TestTrue(TEXT("during the compile"), LogCapture.IsToolCompile());
		LogCapture.SetToolCompileActive(false);
		TestTrue(TEXT("right after (failure notice arrives a tick later)"), LogCapture.IsToolCompile());
	});
}

#endif
