// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "MCP/MCPToolBase.h"

/** How a Live Coding compile ended (mirrors ELiveCodingCompileResult, plus "not available in this build") */
enum class ELiveCodingOutcome : uint8
{
	Success,
	NoChanges,
	Failure,
	Cancelled,
	StillCompiling,
	NotStarted,
	Unavailable
};

/**
 * MCP tool that runs a Live Coding compile (the same as Ctrl+Alt+F11) and reports the result,
 * so Claude can check its C++ edits without asking the user to compile.
 *
 * Operations:
 * - compile (default): compile and patch the running editor; on failure returns the compiler errors
 * - status: whether Live Coding is available, enabled and compiling
 */
class FMCPTool_LiveCoding : public FMCPToolBase
{
public:
	virtual FMCPToolInfo GetInfo() const override;
	virtual FMCPToolResult Execute(const TSharedRef<FJsonObject>& Params) override;

	/** Tool result for an outcome; Details are the compiler errors (Failure) or the reason Live Coding can't start */
	static FMCPToolResult MakeCompileResult(ELiveCodingOutcome Outcome, const FString& Details);

private:
	FMCPToolResult ExecuteCompile();
	FMCPToolResult ExecuteStatus();
};
