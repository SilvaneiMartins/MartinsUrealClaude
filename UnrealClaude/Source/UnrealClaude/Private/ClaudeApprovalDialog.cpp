// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeApprovalDialog.h"
#include "ClaudeLanguage.h"
#include "UnrealClaudeModule.h"
#include "UnrealClaudeSettings.h"
#include "ClaudeTheme.h"
#include "Misc/Paths.h"

#include "Widgets/SWindow.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#define LOCTEXT_NAMESPACE "UnrealClaude"

TSet<FString> FClaudeApprovalDialog::SessionApprovals;

namespace
{
	enum class EApprovalChoice : uint8
	{
		Deny,
		Allow,
		AllowForSession
	};

	constexpr int32 MaxPreviewLength = 4000;

	/** Rows built for the diff view; a new 10k-line file would make the modal sluggish */
	constexpr int32 MaxDiffRows = 1500;

	TSharedRef<SWidget> MakeDiffView(const FClaudeFileDiff::FPreview& Diff)
	{
		using ELineType = FClaudeFileDiff::ELineType;
		const FSlateFontInfo Mono = FCoreStyle::GetDefaultFontStyle("Mono", 9);
		const FLinearColor AddedTint = FLinearColor::FromSRGBColor(FColor(46, 160, 67, 60));
		const FLinearColor RemovedTint = FLinearColor::FromSRGBColor(FColor(248, 81, 73, 60));
		const FSlateColor NumberColor(FClaudeTheme::TextFaint());

		TSharedRef<SScrollBox> Rows = SNew(SScrollBox).Orientation(Orient_Vertical);

		if (Diff.Lines.Num() == 0)
		{
			Rows->AddSlot()
			[
				SNew(STextBlock).Text(LOCTEXT("DiffNoChanges", "Nenhuma linha muda (o conteúdo fica igual)."))
			];
			return Rows;
		}

		const int32 Count = FMath::Min(Diff.Lines.Num(), MaxDiffRows);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FClaudeFileDiff::FLine& Line = Diff.Lines[Index];

			if (Line.Type == ELineType::Separator)
			{
				Rows->AddSlot()
				.Padding(0.0f, 2.0f)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("  ⋯"))).Font(Mono).ColorAndOpacity(NumberColor)
				];
				continue;
			}

			const TCHAR* Sign = Line.Type == ELineType::Added ? TEXT("+") : (Line.Type == ELineType::Removed ? TEXT("-") : TEXT(" "));
			const FLinearColor Tint = Line.Type == ELineType::Added ? AddedTint
				: (Line.Type == ELineType::Removed ? RemovedTint : FLinearColor::Transparent);

			Rows->AddSlot()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
				.BorderBackgroundColor(Tint)
				.Padding(FMargin(2.0f, 0.0f))
				[
					SNew(SHorizontalBox)

					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SBox)
						.WidthOverride(40.0f)
						[
							SNew(STextBlock)
							.Text(Line.OldNumber > 0 ? FText::AsNumber(Line.OldNumber, &FNumberFormattingOptions::DefaultNoGrouping()) : FText::GetEmpty())
							.Font(Mono)
							.ColorAndOpacity(NumberColor)
							.Justification(ETextJustify::Right)
						]
					]

					+ SHorizontalBox::Slot()
					.AutoWidth()
					.Padding(6.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SBox)
						.WidthOverride(40.0f)
						[
							SNew(STextBlock)
							.Text(Line.NewNumber > 0 ? FText::AsNumber(Line.NewNumber, &FNumberFormattingOptions::DefaultNoGrouping()) : FText::GetEmpty())
							.Font(Mono)
							.ColorAndOpacity(NumberColor)
							.Justification(ETextJustify::Right)
						]
					]

					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(8.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString(Sign) + TEXT(" ") + Line.Text.Replace(TEXT("\t"), TEXT("    "))))
						.Font(Mono)
					]
				]
			];
		}

		if (Diff.Lines.Num() > Count)
		{
			Rows->AddSlot()
			.Padding(0.0f, 4.0f)
			[
				SNew(STextBlock)
				.Text(FText::Format(LOCTEXT("DiffMoreRows", "... mais {0} linhas não exibidas"), FText::AsNumber(Diff.Lines.Num() - Count)))
				.ColorAndOpacity(NumberColor)
			];
		}

		return SNew(SScrollBox)
			.Orientation(Orient_Horizontal)
			+ SScrollBox::Slot()
			[
				Rows
			];
	}

	TSharedRef<SWidget> MakeChoiceButton(const FText& Label, const FText& Tooltip, TSharedPtr<EApprovalChoice> Choice,
		EApprovalChoice Value, TWeakPtr<SWindow> Window, bool bPrimary)
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), bPrimary ? "PrimaryButton" : "Button")
			.ContentPadding(FMargin(12.0f, 4.0f))
			.ToolTipText(Tooltip)
			.OnClicked_Lambda([Choice, Value, Window]()
			{
				*Choice = Value;
				if (TSharedPtr<SWindow> Pinned = Window.Pin())
				{
					Pinned->RequestDestroyWindow();
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(Label)
			];
	}

	FString ParamsToJson(const TSharedRef<FJsonObject>& Params)
	{
		FString Json;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
		FJsonSerializer::Serialize(Params, Writer);
		return Json;
	}

	FString GetString(const TSharedRef<FJsonObject>& Params, const TCHAR* Field)
	{
		FString Value;
		Params->TryGetStringField(Field, Value);
		return Value;
	}

	/** What a gated tool call is about to do; Key empty means the call needs no approval */
	struct FToolGate
	{
		FString Key;
		FText Headline;
		FString Details;
		FText Scope;
	};

	FString NotUndoableNote()
	{
		return CLAUDE_TEXT("NoteNotUndoable", "\n\nAtenção: esta ação altera arquivos no disco e não pode ser desfeita com Ctrl+Z.");
	}

	FString UndoableNote()
	{
		return CLAUDE_TEXT("NoteUndoable", "\n\nVocê pode desfazer com Ctrl+Z depois que o Claude terminar a resposta.");
	}

	FToolGate DescribeToolCall(const FString& ToolName, const TSharedRef<FJsonObject>& Params)
	{
		FToolGate Gate;

		if (ToolName == TEXT("delete_actors"))
		{
			TArray<FString> Names;
			const FString Single = GetString(Params, TEXT("actor_name"));
			if (!Single.IsEmpty())
			{
				Names.Add(Single);
			}
			const TArray<TSharedPtr<FJsonValue>>* NameArray = nullptr;
			if (Params->TryGetArrayField(TEXT("actor_names"), NameArray))
			{
				for (const TSharedPtr<FJsonValue>& Value : *NameArray)
				{
					Names.Add(Value->AsString());
				}
			}
			const FString ClassFilter = GetString(Params, TEXT("class_filter"));

			Gate.Key = ToolName;
			Gate.Headline = LOCTEXT("ApproveDeleteActors", "O Claude quer excluir atores do nível.");
			Gate.Scope = LOCTEXT("ScopeDeleteActors", "exclusão de atores");
			if (Names.Num() > 0)
			{
				Gate.Details = CLAUDE_TEXT("DetailActors", "Atores: {0}", FString::Join(Names, TEXT(", ")));
			}
			if (!ClassFilter.IsEmpty())
			{
				Gate.Details += (Gate.Details.IsEmpty() ? FString() : FString(TEXT("\n")))
					+ CLAUDE_TEXT("DetailActorClass", "Todos os atores da classe: {0}", ClassFilter);
			}
			Gate.Details += UndoableNote();
		}
		else if (ToolName == TEXT("asset"))
		{
			const FString Operation = GetString(Params, TEXT("operation"));
			const FString AssetPath = GetString(Params, TEXT("asset_path"));

			if (Operation == TEXT("delete"))
			{
				Gate.Headline = LOCTEXT("ApproveAssetDelete", "O Claude quer excluir um asset do projeto.");
				Gate.Details = FString::Printf(TEXT("Asset: %s%s"), *AssetPath, *NotUndoableNote());
			}
			else if (Operation == TEXT("rename"))
			{
				Gate.Headline = LOCTEXT("ApproveAssetRename", "O Claude quer renomear um asset.");
				Gate.Details = CLAUDE_TEXT("DetailRename", "Asset: {0}\nNovo nome: {1}", AssetPath, GetString(Params, TEXT("new_name"))) + NotUndoableNote();
			}
			else if (Operation == TEXT("move"))
			{
				Gate.Headline = LOCTEXT("ApproveAssetMove", "O Claude quer mover um asset.");
				FString Destination = GetString(Params, TEXT("destination_directory"));
				if (Destination.IsEmpty())
				{
					Destination = GetString(Params, TEXT("destination_path"));
				}
				Gate.Details = CLAUDE_TEXT("DetailMove", "Asset: {0}\nDestino: {1}", AssetPath, Destination) + NotUndoableNote();
			}
			else if (Operation == TEXT("reimport"))
			{
				Gate.Headline = LOCTEXT("ApproveAssetReimport", "O Claude quer reimportar um asset do arquivo de origem.");
				Gate.Details = FString::Printf(TEXT("Asset: %s%s"), *AssetPath, *NotUndoableNote());
			}
			else if (Operation == TEXT("set_asset_property"))
			{
				Gate.Headline = LOCTEXT("ApproveAssetProperty", "O Claude quer alterar uma propriedade de um asset.");
				Gate.Details = CLAUDE_TEXT("DetailProperty", "Asset: {0}\nPropriedade: {1}", AssetPath, GetString(Params, TEXT("property")));
				bool bSave = true;
				Params->TryGetBoolField(TEXT("save"), bSave);
				Gate.Details += bSave
					? CLAUDE_TEXT("NoteAssetSaved", "\n\nO asset será salvo no disco em seguida.")
					: UndoableNote();
			}

			if (!Gate.Details.IsEmpty())
			{
				Gate.Key = TEXT("asset.") + Operation;
				Gate.Scope = FText::Format(LOCTEXT("ScopeAssetOp", "operação \"{0}\" em assets"), FText::FromString(Operation));
			}
		}
		else if (ToolName == TEXT("material"))
		{
			const FString Operation = GetString(Params, TEXT("operation"));
			if (Operation == TEXT("set_material_parameters"))
			{
				Gate.Headline = LOCTEXT("ApproveMaterialParams", "O Claude quer alterar parâmetros de um Material Instance.");
				Gate.Details = CLAUDE_TEXT("DetailMaterialParams", "Asset: {0}\nA alteração vale para todos os atores que usam este material.",
					GetString(Params, TEXT("material_instance_path"))) + UndoableNote();
			}
			else if (Operation == TEXT("set_skeletal_mesh_material"))
			{
				Gate.Headline = LOCTEXT("ApproveSkeletalMaterial", "O Claude quer trocar um material de um Skeletal Mesh.");
				Gate.Details = CLAUDE_TEXT("DetailMeshMaterial", "Skeletal Mesh: {0}\nNovo material: {1}\nA alteração vale para todos os atores que usam este mesh.",
					GetString(Params, TEXT("skeletal_mesh_path")), GetString(Params, TEXT("material_path"))) + UndoableNote();
			}

			if (!Gate.Details.IsEmpty())
			{
				Gate.Key = TEXT("material.") + Operation;
				Gate.Scope = FText::Format(LOCTEXT("ScopeMaterialOp", "operação \"{0}\" em materiais"), FText::FromString(Operation));
			}
		}

		return Gate;
	}
}

bool FClaudeApprovalDialog::Request(const FRequest& Request)
{
	if (!IsInGameThread())
	{
		UE_LOG(LogUnrealClaude, Error, TEXT("Approval dialog must be shown on the game thread"));
		return false;
	}

	if (!Request.SessionKey.IsEmpty() && SessionApprovals.Contains(Request.SessionKey))
	{
		UE_LOG(LogUnrealClaude, Log, TEXT("Approved for this session (%s): %s"), *Request.SessionKey, *Request.Details);
		return true;
	}

	FString Preview = Request.Preview;
	if (Preview.Len() > MaxPreviewLength)
	{
		Preview = Preview.Left(MaxPreviewLength) + CLAUDE_TEXT("PreviewCut", "\n\n... (cortado)");
	}

	// Closing the window with the X counts as "Negar"
	TSharedPtr<EApprovalChoice> Choice = MakeShared<EApprovalChoice>(EApprovalChoice::Deny);

	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(Request.Title)
		.ClientSize(Request.Diff.IsValid() ? FVector2D(860.0f, 620.0f) : (Preview.IsEmpty() ? FVector2D(560.0f, 260.0f) : FVector2D(700.0f, 520.0f)))
		.SupportsMaximize(false)
		.SupportsMinimize(false);

	TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			MakeChoiceButton(Request.DenyLabel.IsEmpty() ? LOCTEXT("ApprovalDeny", "Negar") : Request.DenyLabel,
				LOCTEXT("ApprovalDenyTip", "Não executar. O Claude é avisado de que você negou."),
				Choice, EApprovalChoice::Deny, Window, false)
		];

	if (!Request.SessionKey.IsEmpty())
	{
		Buttons->AddSlot()
		.AutoWidth()
		.Padding(8.0f, 0.0f, 0.0f, 0.0f)
		[
			MakeChoiceButton(Request.AllowLabel.IsEmpty()
					? LOCTEXT("ApprovalAllowSession", "Permitir sempre nesta sessão")
					: FText::Format(LOCTEXT("ApprovalAllowSessionLabel", "{0} sempre nesta sessão"), Request.AllowLabel),
				FText::Format(LOCTEXT("ApprovalAllowSessionTip", "Não perguntar de novo sobre {0} até fechar o editor."), Request.SessionScope),
				Choice, EApprovalChoice::AllowForSession, Window, false)
		];
	}

	Buttons->AddSlot()
	.AutoWidth()
	.Padding(8.0f, 0.0f, 0.0f, 0.0f)
	[
		MakeChoiceButton(Request.AllowLabel.IsEmpty() ? LOCTEXT("ApprovalAllow", "Permitir") : Request.AllowLabel,
			LOCTEXT("ApprovalAllowTip", "Executar só desta vez."),
			Choice, EApprovalChoice::Allow, Window, true)
	];

	TSharedRef<SVerticalBox> Content = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 14.0f, 14.0f, 6.0f)
		[
			SNew(STextBlock)
			.Text(Request.Headline)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(14.0f, 0.0f, 14.0f, 8.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Request.Details))
			.AutoWrapText(true)
		];

	if (Request.Diff.IsValid())
	{
		Content->AddSlot()
		.FillHeight(1.0f)
		.Padding(14.0f, 0.0f, 14.0f, 8.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(6.0f)
			[
				MakeDiffView(*Request.Diff)
			]
		];
	}
	else if (!Preview.IsEmpty())
	{
		Content->AddSlot()
		.FillHeight(1.0f)
		.Padding(14.0f, 0.0f, 14.0f, 8.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(6.0f)
			[
				SNew(SScrollBox)
				.Orientation(Orient_Vertical)
				+ SScrollBox::Slot()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Preview))
					.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
				]
			]
		];
	}
	else
	{
		Content->AddSlot().FillHeight(1.0f)[SNullWidget::NullWidget];
	}

	Content->AddSlot()
	.AutoHeight()
	.HAlign(HAlign_Right)
	.Padding(14.0f, 4.0f, 14.0f, 14.0f)
	[
		Buttons
	];

	Window->SetContent(Content);

	// Blocks until the user picks an option or closes the window
	FSlateApplication::Get().AddModalWindow(Window, nullptr);

	switch (*Choice)
	{
	case EApprovalChoice::AllowForSession:
		SessionApprovals.Add(Request.SessionKey);
		UE_LOG(LogUnrealClaude, Log, TEXT("User approved for this session (%s): %s"), *Request.SessionKey, *Request.Details);
		return true;
	case EApprovalChoice::Allow:
		UE_LOG(LogUnrealClaude, Log, TEXT("User approved (%s): %s"), *Request.SessionKey, *Request.Details);
		return true;
	default:
		UE_LOG(LogUnrealClaude, Log, TEXT("User denied (%s): %s"), *Request.SessionKey, *Request.Details);
		return false;
	}
}

bool FClaudeApprovalDialog::ApproveTool(const FString& ToolName, const TSharedRef<FJsonObject>& Params, FString& OutError)
{
	const FToolGate Gate = DescribeToolCall(ToolName, Params);
	if (Gate.Key.IsEmpty())
	{
		return true;
	}

	const UUnrealClaudeSettings* Settings = GetDefault<UUnrealClaudeSettings>();
	if (Settings && Settings->bAutoApproveDestructiveTools)
	{
		UE_LOG(LogUnrealClaude, Log, TEXT("Tool auto-approved (bAutoApproveDestructiveTools=true): %s %s"), *ToolName, *ParamsToJson(Params));
		return true;
	}

	FRequest ApprovalRequest;
	ApprovalRequest.Title = LOCTEXT("ApproveToolTitle", "Aprovar ação do Claude");
	ApprovalRequest.Headline = Gate.Headline;
	ApprovalRequest.Details = Gate.Details;
	ApprovalRequest.Preview = ParamsToJson(Params);
	ApprovalRequest.SessionKey = Gate.Key;
	ApprovalRequest.SessionScope = Gate.Scope;

	if (FClaudeApprovalDialog::Request(ApprovalRequest))
	{
		return true;
	}

	OutError = FString::Printf(TEXT("The user denied permission for '%s'. Do not retry the same action; ask the user how to proceed."), *ToolName);
	return false;
}

namespace
{
	/** Project-relative path for display (absolute when outside the project) */
	FString DisplayPath(const FString& Path)
	{
		FString Full = FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Full);
		FString Relative = Full;
		const FString ProjectDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		if (FPaths::IsUnderDirectory(Full, ProjectDir) && FPaths::MakePathRelativeTo(Relative, *ProjectDir))
		{
			return Relative;
		}
		return Full;
	}

	FString GetInputString(const TSharedPtr<FJsonObject>& Input, const TCHAR* Field)
	{
		FString Value;
		if (Input.IsValid())
		{
			Input->TryGetStringField(Field, Value);
		}
		return Value;
	}
}

bool FClaudeApprovalDialog::ApproveCliTool(const FString& ToolName, const TSharedPtr<FJsonObject>& ToolInput, FString& OutReason)
{
	FRequest ApprovalRequest;
	ApprovalRequest.Title = LOCTEXT("ApproveCliTitle", "Aprovar ação do Claude");

	if (ToolName == TEXT("Bash"))
	{
		const FString Description = GetInputString(ToolInput, TEXT("description"));
		ApprovalRequest.Headline = LOCTEXT("ApproveBashHeadline", "O Claude quer executar um comando no terminal.");
		ApprovalRequest.Details = Description.IsEmpty()
			? CLAUDE_TEXT("DetailBash", "O comando roda na pasta do projeto e pode alterar arquivos.")
			: Description;
		ApprovalRequest.Preview = GetInputString(ToolInput, TEXT("command"));
		ApprovalRequest.SessionKey = TEXT("cli.bash");
		ApprovalRequest.SessionScope = LOCTEXT("ApproveBashScope", "todos os comandos de terminal");
	}
	else
	{
		const bool bNotebook = ToolName == TEXT("NotebookEdit");
		const FString Path = DisplayPath(GetInputString(ToolInput, bNotebook ? TEXT("notebook_path") : TEXT("file_path")));
		const bool bExists = FPaths::FileExists(GetInputString(ToolInput, bNotebook ? TEXT("notebook_path") : TEXT("file_path")));

		ApprovalRequest.Headline = (ToolName == TEXT("Write") && !bExists)
			? LOCTEXT("ApproveCreateHeadline", "O Claude quer criar um arquivo.")
			: (ToolName == TEXT("Write")
				? LOCTEXT("ApproveOverwriteHeadline", "O Claude quer substituir o conteúdo de um arquivo.")
				: LOCTEXT("ApproveEditHeadline", "O Claude quer editar um arquivo."));
		ApprovalRequest.Details = Path;
		ApprovalRequest.SessionKey = TEXT("cli.files");
		ApprovalRequest.SessionScope = LOCTEXT("ApproveFilesScope", "todas as edições de arquivo");

		// Diff against the file as it is now; falls back to the raw old/new text when the edit doesn't apply
		TSharedPtr<FClaudeFileDiff::FPreview> Diff = MakeShared<FClaudeFileDiff::FPreview>();
		FString DiffError;
		if (!bNotebook && FClaudeFileDiff::BuildPreview(ToolName, ToolInput, *Diff, DiffError))
		{
			ApprovalRequest.Diff = Diff;
			ApprovalRequest.Details = CLAUDE_TEXT("DetailDiff", "{0}    +{1}  −{2} linhas", Path, Diff->AddedCount, Diff->RemovedCount);
			ApprovalRequest.AllowLabel = LOCTEXT("ApplyEdit", "Aplicar");
			ApprovalRequest.DenyLabel = LOCTEXT("DiscardEdit", "Descartar");
		}
		else if (!bNotebook)
		{
			ApprovalRequest.Details += CLAUDE_TEXT("DiffUnavailable", "\n\nPrévia de diff indisponível: {0}.", DiffError);
		}

		if (!ApprovalRequest.Diff.IsValid())
		{
			if (ToolName == TEXT("Write"))
			{
				ApprovalRequest.Preview = GetInputString(ToolInput, TEXT("content"));
			}
			else if (ToolName == TEXT("Edit"))
			{
				ApprovalRequest.Preview = CLAUDE_TEXT("RawEdit", "--- trocar:\n{0}\n\n+++ por:\n{1}",
					GetInputString(ToolInput, TEXT("old_string")), GetInputString(ToolInput, TEXT("new_string")));
			}
			else if (ToolName == TEXT("MultiEdit"))
			{
				const TArray<TSharedPtr<FJsonValue>>* Edits = nullptr;
				if (ToolInput.IsValid() && ToolInput->TryGetArrayField(TEXT("edits"), Edits))
				{
					for (const TSharedPtr<FJsonValue>& Edit : *Edits)
					{
						const TSharedPtr<FJsonObject> EditObj = Edit.IsValid() ? Edit->AsObject() : nullptr;
						ApprovalRequest.Preview += CLAUDE_TEXT("RawEdit", "--- trocar:\n{0}\n\n+++ por:\n{1}",
							GetInputString(EditObj, TEXT("old_string")), GetInputString(EditObj, TEXT("new_string"))) + TEXT("\n\n");
					}
				}
			}
			else if (bNotebook)
			{
				ApprovalRequest.Preview = GetInputString(ToolInput, TEXT("new_source"));
			}
		}
	}

	if (FClaudeApprovalDialog::Request(ApprovalRequest))
	{
		return true;
	}

	OutReason = FString::Printf(TEXT("The user denied permission for this %s call in the Unreal Editor. Do not retry the same action; ask the user how to proceed."), *ToolName);
	return false;
}

#undef LOCTEXT_NAMESPACE
