// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * Line diff of a file edit Claude Code is about to make (Write / Edit / MultiEdit), shown in the
 * approval dialog. The edit is replayed on the current file content the same way the CLI applies it,
 * then compared line by line. Line endings are normalized to "\n".
 */
class FClaudeFileDiff
{
public:
	struct FEdit
	{
		FString OldString;
		FString NewString;
		bool bReplaceAll = false;
	};

	enum class ELineType : uint8
	{
		Context,
		Removed,
		Added,
		/** Gap between hunks ("...") */
		Separator
	};

	struct FLine
	{
		ELineType Type = ELineType::Context;
		/** 1-based line numbers; 0 where the line doesn't exist on that side */
		int32 OldNumber = 0;
		int32 NewNumber = 0;
		FString Text;
	};

	struct FPreview
	{
		/** Path as given by Claude */
		FString FilePath;
		bool bNewFile = false;
		TArray<FLine> Lines;
		int32 AddedCount = 0;
		int32 RemovedCount = 0;
	};

	/** Apply edits in order like Claude Code: OldString must exist, and be unique unless bReplaceAll */
	static bool ApplyEdits(const FString& Original, const TArray<FEdit>& Edits, FString& OutResult, FString& OutError);

	/** Changed lines with ContextLines of unchanged lines around each change */
	static TArray<FLine> ComputeLineDiff(const FString& Before, const FString& After, int32 ContextLines = 3);

	/**
	 * Preview for a Write / Edit / MultiEdit tool call. Returns false (with OutError) when the tool isn't
	 * a file edit or the edit doesn't apply to the file as it is now.
	 */
	static bool BuildPreview(const FString& ToolName, const TSharedPtr<FJsonObject>& ToolInput, FPreview& OutPreview, FString& OutError);
};
