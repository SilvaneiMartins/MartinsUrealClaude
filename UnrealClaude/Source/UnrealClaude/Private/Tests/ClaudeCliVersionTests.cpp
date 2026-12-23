// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Unit tests for FClaudeCliVersion's pure helpers: parsing `claude --version` output and
 * comparing dotted versions (decides whether the "update available" notification shows).
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeCliVersion.h"

#if WITH_DEV_AUTOMATION_TESTS

BEGIN_DEFINE_SPEC(
	FClaudeCliVersionSpec,
	"UnrealClaude.CliVersion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
END_DEFINE_SPEC(FClaudeCliVersionSpec)

void FClaudeCliVersionSpec::Define()
{
	Describe(TEXT("ParseVersionOutput"), [this]()
	{
		It("extracts the version from the CLI output", [this]()
		{
			TestEqual(TEXT("standard output"), FClaudeCliVersion::ParseVersionOutput(TEXT("2.1.312 (Claude Code)\n")), FString(TEXT("2.1.312")));
		});

		It("returns empty when there is no version", [this]()
		{
			TestTrue(TEXT("error text"), FClaudeCliVersion::ParseVersionOutput(TEXT("'claude' is not recognized")).IsEmpty());
			TestTrue(TEXT("empty"), FClaudeCliVersion::ParseVersionOutput(FString()).IsEmpty());
		});
	});

	Describe(TEXT("CompareVersions"), [this]()
	{
		It("compares each part numerically, not as text", [this]()
		{
			TestEqual(TEXT("312 < 357"), FClaudeCliVersion::CompareVersions(TEXT("2.1.312"), TEXT("2.1.357")), -1);
			TestEqual(TEXT("2.1.99 < 2.1.100"), FClaudeCliVersion::CompareVersions(TEXT("2.1.99"), TEXT("2.1.100")), -1);
			TestEqual(TEXT("2.2.0 > 2.1.999"), FClaudeCliVersion::CompareVersions(TEXT("2.2.0"), TEXT("2.1.999")), 1);
		});

		It("treats equal versions and missing parts as equal", [this]()
		{
			TestEqual(TEXT("same"), FClaudeCliVersion::CompareVersions(TEXT("2.1.357"), TEXT("2.1.357")), 0);
			TestEqual(TEXT("2.1 == 2.1.0"), FClaudeCliVersion::CompareVersions(TEXT("2.1"), TEXT("2.1.0")), 0);
		});

		It("ignores pre-release suffixes", [this]()
		{
			TestEqual(TEXT("2.1.0-beta == 2.1.0"), FClaudeCliVersion::CompareVersions(TEXT("2.1.0-beta"), TEXT("2.1.0")), 0);
		});
	});
}

#endif // WITH_DEV_AUTOMATION_TESTS
