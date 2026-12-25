// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeReadOnlyMode.h"
#include "ClaudeLanguage.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* ConfigSection = TEXT("UnrealClaude.Chat");
	const TCHAR* ConfigKey = TEXT("ReadOnlyMode");

	/** Read from the config on first use, so the MCP server honors it even before the chat panel opens */
	bool& EnabledFlag()
	{
		static bool bEnabled = []()
		{
			bool bValue = false;
			if (GConfig)
			{
				GConfig->GetBool(ConfigSection, ConfigKey, bValue, GEditorPerProjectIni);
			}
			return bValue;
		}();
		return bEnabled;
	}
}

bool FClaudeReadOnlyMode::IsEnabled()
{
	return EnabledFlag();
}

void FClaudeReadOnlyMode::SetEnabled(bool bEnabled)
{
	EnabledFlag() = bEnabled;
	if (GConfig)
	{
		GConfig->SetBool(ConfigSection, ConfigKey, bEnabled, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}
}

bool FClaudeReadOnlyMode::AllowsTool(bool bToolIsReadOnly)
{
	return bToolIsReadOnly || !IsEnabled();
}

FString FClaudeReadOnlyMode::MakeBlockedError(const FString& ToolName)
{
	return FString::Printf(TEXT("'%s' was blocked: read-only mode is on in the editor (Martins Unreal Claude > %s). Only query tools are available; tell the user what you would change instead of changing it."),
		*ToolName, *CLAUDE_TEXT("ReadOnlyMenuPath", "Opções > Somente leitura"));
}

const TArray<FString>& FClaudeReadOnlyMode::GetCliAllowedTools()
{
	static const TArray<FString> Tools = { TEXT("Read"), TEXT("Grep"), TEXT("Glob") };
	return Tools;
}

const TArray<FString>& FClaudeReadOnlyMode::GetCliBlockedTools()
{
	static const TArray<FString> Tools = { TEXT("Write"), TEXT("Edit"), TEXT("MultiEdit"), TEXT("NotebookEdit"), TEXT("Bash") };
	return Tools;
}

FString FClaudeReadOnlyMode::GetSystemPromptNote()
{
	return TEXT("\n\n=== READ-ONLY MODE ===\n")
		TEXT("The user turned on read-only mode. You can read files and query the editor (actors, Blueprints, assets, logs, viewport), ")
		TEXT("but you cannot write files, run commands or change the level or assets: those tools are disabled. ")
		TEXT("When a change is needed, explain exactly what to change and where, so the user can do it or turn read-only mode off.\n")
		TEXT("=== END READ-ONLY MODE ===\n");
}
