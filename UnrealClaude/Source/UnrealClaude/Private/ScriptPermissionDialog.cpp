// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ScriptPermissionDialog.h"
#include "ClaudeLanguage.h"
#include "ClaudeApprovalDialog.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

bool FScriptPermissionDialog::Show(
	const FString& ScriptPreview,
	EScriptType Type,
	const FString& Description)
{
	const FString TypeStr = ScriptTypeToString(Type);

	FClaudeApprovalDialog::FRequest Request;
	Request.Title = FText::Format(LOCTEXT("ScriptApprovalTitle", "Executar script {0}?"), FText::FromString(TypeStr.ToUpper()));
	Request.Headline = Type == EScriptType::Console
		? LOCTEXT("ConsoleApprovalHeadline", "O Claude quer executar um comando de console. Revise antes de permitir:")
		: LOCTEXT("ScriptApprovalHeadline", "O Claude quer executar um script. Revise o código antes de permitir:");
	Request.Details = CLAUDE_TEXT("ScriptDescription", "Descrição: {0}", Description);
	Request.Preview = ScriptPreview;
	// Remembered per script type, so allowing Python for the session doesn't also allow C++
	Request.SessionKey = TEXT("script.") + TypeStr;
	Request.SessionScope = FText::Format(LOCTEXT("ScriptApprovalScope", "scripts {0}"), FText::FromString(TypeStr.ToUpper()));

	return FClaudeApprovalDialog::Request(Request);
}

#undef LOCTEXT_NAMESPACE
