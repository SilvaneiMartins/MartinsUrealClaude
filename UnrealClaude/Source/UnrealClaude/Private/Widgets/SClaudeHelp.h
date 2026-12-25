// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class SBox;
class SVerticalBox;
struct FClaudeHelpEntry;

/** "Ajuda": searchable accordion with the questions and answers of FClaudeHelp */
class SClaudeHelp : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SClaudeHelp)
	{}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Open the help window, or bring it to the front when it is already open */
	static void OpenWindow();

	/** List only the questions that match (empty = all) */
	void SetSearch(const FString& InSearch);

	/** Number of questions listed */
	int32 GetVisibleCount() const { return VisibleCount; }

private:
	void RebuildList();

	/** Question header plus its answer, which is built the first time it opens */
	TSharedRef<SWidget> MakeEntry(const FClaudeHelpEntry& Entry);

	TSharedPtr<SVerticalBox> List;
	FString Search;
	int32 VisibleCount = 0;

	/** The open question (one at a time); entries are static, so the pointer stays valid */
	const FClaudeHelpEntry* OpenEntry = nullptr;
};
