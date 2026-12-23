// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Misc/OutputDevice.h"
#include "HAL/CriticalSection.h"

/** One captured Output Log line */
struct FCapturedLogLine
{
	/** Increasing sequence number; use it to ask for "lines since X" */
	uint64 Seq = 0;
	FName Category;
	ELogVerbosity::Type Verbosity = ELogVerbosity::Log;
	FString Message;
};

/** Errors and warnings packaged as prompt context (see SClaudeInputArea context chips) */
struct FLogErrorContext
{
	/** Markdown block prepended to the next prompt */
	FString PromptContext;

	/** Chip label, e.g. "3 erros, 5 warnings" */
	FString Summary;

	int32 ErrorCount = 0;
	int32 WarningCount = 0;

	bool IsEmpty() const { return ErrorCount == 0 && WarningCount == 0; }
};

/**
 * Keeps the recent errors and warnings of the Output Log in memory (plus every Live Coding line),
 * so they can be attached to a chat message, and reports Live Coding failures as they happen.
 * Registered with GLog by the module; Serialize may run on any thread.
 */
class FClaudeLogCapture : public FOutputDevice
{
public:
	static FClaudeLogCapture& Get();

	void Start();
	void Stop();

	/** Sequence number of the next line (lines with Seq >= this are "newer") */
	uint64 GetNextSeq() const;

	/** Captured lines with Seq >= SinceSeq, oldest first */
	TArray<FCapturedLogLine> GetLinesSince(uint64 SinceSeq) const;

	/**
	 * Build the prompt context from errors/warnings with Seq >= SinceSeq.
	 * @param Origin  Where the problems came from, e.g. "ao testar o jogo (PIE)"
	 * @param bScriptWarningsOnly  Count only Blueprint/script warnings (PIE), not every warning
	 */
	FLogErrorContext BuildContext(uint64 SinceSeq, const FString& Origin, bool bScriptWarningsOnly = false) const;

	/** Same, for a failed Live Coding compile: Live Coding lines since the compile started plus compiler errors from the UBT log */
	FLogErrorContext BuildLiveCodingContext() const;

	/** Fired on the game thread when Live Coding reports a failed compile */
	DECLARE_MULTICAST_DELEGATE(FOnLiveCodingFailed);
	FOnLiveCodingFailed OnLiveCodingFailed;

	// FOutputDevice
	virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override;
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

private:
	mutable FCriticalSection Lock;
	TArray<FCapturedLogLine> Lines;
	uint64 NextSeq = 1;
	bool bStarted = false;

	/** Seq / time of the last "Starting Live Coding compile." line */
	uint64 LiveCodingStartSeq = 0;
	FDateTime LiveCodingStartTime;
};
