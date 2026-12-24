// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for FClaudeFileDiff: replaying Claude Code's Edit / MultiEdit / Write on the current file
 * and the line diff shown in the approval dialog ("Aplicar / Descartar").
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "ClaudeFileDiff.h"
#include "Dom/JsonObject.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ClaudeFileDiffTest
{
	using ELineType = FClaudeFileDiff::ELineType;

	FString Types(const TArray<FClaudeFileDiff::FLine>& Lines)
	{
		FString Result;
		for (const FClaudeFileDiff::FLine& Line : Lines)
		{
			Result += Line.Type == ELineType::Added ? TEXT("+") : Line.Type == ELineType::Removed ? TEXT("-")
				: Line.Type == ELineType::Separator ? TEXT(".") : TEXT("=");
		}
		return Result;
	}

	FString NumberedLines(int32 Count)
	{
		FString Text;
		for (int32 Index = 1; Index <= Count; ++Index)
		{
			Text += FString::Printf(TEXT("linha %d\n"), Index);
		}
		return Text;
	}
}

BEGIN_DEFINE_SPEC(
	FClaudeFileDiffSpec,
	"UnrealClaude.FileDiff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FClaudeFileDiffSpec)

void FClaudeFileDiffSpec::Define()
{
	using namespace ClaudeFileDiffTest;

	Describe("ApplyEdits", [this]()
	{
		It("replaces a unique snippet", [this]()
		{
			FString Result, Error;
			TestTrue(TEXT("ok"), FClaudeFileDiff::ApplyEdits(TEXT("a\nb\nc\n"), { { TEXT("b"), TEXT("B") } }, Result, Error));
			TestEqual(TEXT("result"), Result, TEXT("a\nB\nc\n"));
		});

		It("refuses a missing or repeated snippet unless replace_all", [this]()
		{
			FString Result, Error;
			TestFalse(TEXT("missing"), FClaudeFileDiff::ApplyEdits(TEXT("a\n"), { { TEXT("x"), TEXT("y") } }, Result, Error));
			TestTrue(TEXT("missing message"), Error.Contains(TEXT("não existe")));

			TestFalse(TEXT("repeated"), FClaudeFileDiff::ApplyEdits(TEXT("x x"), { { TEXT("x"), TEXT("y") } }, Result, Error));
			TestTrue(TEXT("repeated message"), Error.Contains(TEXT("2 vezes")));

			FClaudeFileDiff::FEdit All{ TEXT("x"), TEXT("y"), true };
			TestTrue(TEXT("replace_all"), FClaudeFileDiff::ApplyEdits(TEXT("x x"), { All }, Result, Error));
			TestEqual(TEXT("replace_all result"), Result, TEXT("y y"));
		});

		It("applies edits in order and matches across CRLF files", [this]()
		{
			FString Result, Error;
			TestTrue(TEXT("ok"), FClaudeFileDiff::ApplyEdits(TEXT("int A;\r\nint B;\r\n"),
				{ { TEXT("int A;\nint B;"), TEXT("int A2;\nint B;") }, { TEXT("A2"), TEXT("A3") } }, Result, Error));
			TestEqual(TEXT("result"), Result, TEXT("int A3;\nint B;\n"));
		});
	});

	Describe("ComputeLineDiff", [this]()
	{
		It("shows a changed line with context and line numbers", [this]()
		{
			const TArray<FClaudeFileDiff::FLine> Lines = FClaudeFileDiff::ComputeLineDiff(TEXT("a\nb\nc\n"), TEXT("a\nB\nc\n"));
			TestEqual(TEXT("types"), Types(Lines), TEXT("=-+="));
			if (Lines.Num() == 4)
			{
				TestEqual(TEXT("removed old number"), Lines[1].OldNumber, 2);
				TestEqual(TEXT("removed has no new number"), Lines[1].NewNumber, 0);
				TestEqual(TEXT("added new number"), Lines[2].NewNumber, 2);
				TestEqual(TEXT("added text"), Lines[2].Text, TEXT("B"));
			}
		});

		It("is empty when nothing changes, keeps empty lines and sees case changes", [this]()
		{
			TestEqual(TEXT("same"), FClaudeFileDiff::ComputeLineDiff(TEXT("a\n\nb"), TEXT("a\n\nb")).Num(), 0);
			TestEqual(TEXT("blank line added"), Types(FClaudeFileDiff::ComputeLineDiff(TEXT("a\nb"), TEXT("a\n\nb"))), TEXT("=+="));
			TestEqual(TEXT("case only"), Types(FClaudeFileDiff::ComputeLineDiff(TEXT("int x;"), TEXT("int X;"))), TEXT("-+"));
		});

		It("splits distant changes into hunks", [this]()
		{
			const FString Before = NumberedLines(30);
			const FString After = Before.Replace(TEXT("linha 2\n"), TEXT("linha dois\n")).Replace(TEXT("linha 28\n"), TEXT("linha vinte e oito\n"));
			const FString Diff = Types(FClaudeFileDiff::ComputeLineDiff(Before, After));
			TestEqual(TEXT("two hunks"), Diff, TEXT("=-+===.===-+=="));
		});

		It("finds lines inserted in the middle of a changed block", [this]()
		{
			TestEqual(TEXT("insert"), Types(FClaudeFileDiff::ComputeLineDiff(TEXT("a\nb\nc\nd"), TEXT("a\nX\nb\nc\nY\nd"))), TEXT("=+==+="));
		});
	});

	It("builds the preview of an Edit against the file on disk", [this]()
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("UnrealClaude"), TEXT("diff-test.h")));
		FFileHelper::SaveStringToFile(TEXT("class A\n{\n\tint X = 1;\n};\n"), *Path);

		TSharedPtr<FJsonObject> Input = MakeShared<FJsonObject>();
		Input->SetStringField(TEXT("file_path"), Path);
		Input->SetStringField(TEXT("old_string"), TEXT("int X = 1;"));
		Input->SetStringField(TEXT("new_string"), TEXT("int X = 2;\n\tint Y = 3;"));

		FClaudeFileDiff::FPreview Preview;
		FString Error;
		TestTrue(TEXT("edit preview"), FClaudeFileDiff::BuildPreview(TEXT("Edit"), Input, Preview, Error));
		TestFalse(TEXT("existing file"), Preview.bNewFile);
		TestEqual(TEXT("added"), Preview.AddedCount, 2);
		TestEqual(TEXT("removed"), Preview.RemovedCount, 1);

		Input->SetStringField(TEXT("old_string"), TEXT("int Z"));
		TestFalse(TEXT("stale edit"), FClaudeFileDiff::BuildPreview(TEXT("Edit"), Input, Preview, Error));

		IFileManager::Get().Delete(*Path);

		TSharedPtr<FJsonObject> WriteInput = MakeShared<FJsonObject>();
		WriteInput->SetStringField(TEXT("file_path"), Path);
		WriteInput->SetStringField(TEXT("content"), TEXT("um\ndois\n"));
		TestTrue(TEXT("write preview"), FClaudeFileDiff::BuildPreview(TEXT("Write"), WriteInput, Preview, Error));
		TestTrue(TEXT("new file"), Preview.bNewFile);
		TestEqual(TEXT("all added"), Preview.AddedCount, 2);

		TestFalse(TEXT("not a file edit"), FClaudeFileDiff::BuildPreview(TEXT("Bash"), WriteInput, Preview, Error));
	});
}

#endif
