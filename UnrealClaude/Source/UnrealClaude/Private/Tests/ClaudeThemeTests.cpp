// Copyright Silvanei Martins. Todos os direitos reservados.

/**
 * Tests for the chat palette: telling light from dark theme backgrounds, keeping the original dark
 * colors, and readable contrast for every text color on its background in both variants.
 */

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "ClaudeTheme.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ClaudeThemeTest
{
	/** WCAG contrast ratio between two linear colors */
	float Contrast(const FLinearColor& A, const FLinearColor& B)
	{
		auto Luminance = [](const FLinearColor& C) { return 0.2126f * C.R + 0.7152f * C.G + 0.0722f * C.B; };
		const float La = Luminance(A);
		const float Lb = Luminance(B);
		return (FMath::Max(La, Lb) + 0.05f) / (FMath::Min(La, Lb) + 0.05f);
	}

	/** Panel background of the editor's default dark theme (#151515) and of a typical light theme */
	const FLinearColor DarkPanel = FLinearColor::FromSRGBColor(FColor(21, 21, 21));
	const FLinearColor LightPanel = FLinearColor::FromSRGBColor(FColor(243, 243, 243));
}

BEGIN_DEFINE_SPEC(
	FClaudeThemeSpec,
	"UnrealClaude.Theme",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
	void CheckReadable(bool bLight);
END_DEFINE_SPEC(FClaudeThemeSpec)

void FClaudeThemeSpec::CheckReadable(bool bLight)
{
	using namespace ClaudeThemeTest;
	FClaudeTheme::SetOverrideForTests(bLight);
	const FLinearColor Panel = bLight ? LightPanel : DarkPanel;
	const TCHAR* Mode = bLight ? TEXT("light") : TEXT("dark");

	struct FPair { const TCHAR* Name; FLinearColor Text; FLinearColor Background; float MinContrast; };
	const FPair Pairs[] = {
		{ TEXT("text"), FClaudeTheme::TextPrimary(), Panel, 7.0f },
		{ TEXT("text on bubble"), FClaudeTheme::TextPrimary(), FClaudeTheme::UserBubble(), 7.0f },
		{ TEXT("secondary"), FClaudeTheme::TextSecondary(), Panel, 4.5f },
		{ TEXT("muted"), FClaudeTheme::TextMuted(), Panel, 3.0f },
		{ TEXT("faint"), FClaudeTheme::TextFaint(), Panel, 2.0f },
		{ TEXT("heading"), FClaudeTheme::Heading(), Panel, 7.0f },
		{ TEXT("link"), FClaudeTheme::Link(), Panel, 3.0f },
		{ TEXT("code"), FClaudeTheme::CodeText(), FClaudeTheme::CodeBg(), 4.5f },
		{ TEXT("code in block"), FClaudeTheme::CodeText(), FClaudeTheme::Surface(), 4.5f },
		{ TEXT("code label"), FClaudeTheme::CodeLabel(), FClaudeTheme::Surface(), 3.0f },
		{ TEXT("user label"), FClaudeTheme::UserAccent(), Panel, 3.0f },
		{ TEXT("Claude label"), FClaudeTheme::AssistantAccent(), Panel, 3.0f },
		{ TEXT("success"), FClaudeTheme::Success(), Panel, 3.0f },
		{ TEXT("warning"), FClaudeTheme::Warning(), Panel, 3.0f },
		{ TEXT("caution"), FClaudeTheme::Caution(), Panel, 3.0f },
		{ TEXT("error"), FClaudeTheme::Error(), Panel, 3.0f },
		// The original dark banners sit around 4:1 and 3.7:1, so banners get the 3:1 accent minimum
		{ TEXT("warning banner"), FClaudeTheme::WarningBannerText(), FClaudeTheme::WarningBannerBg(), 3.0f },
		{ TEXT("error banner"), FClaudeTheme::ErrorBannerText(), FClaudeTheme::ErrorBannerBg(), 3.0f },
		{ TEXT("composer text"), FClaudeTheme::TextPrimary(), FClaudeTheme::InputFill(), 7.0f },
		{ TEXT("tag"), FClaudeTheme::TagBlue(), FClaudeTheme::InputFill(), 3.0f },
		{ TEXT("tag warning"), FClaudeTheme::TagWarning(), FClaudeTheme::InputFill(), 3.0f },
	};
	for (const FPair& Pair : Pairs)
	{
		const float Ratio = Contrast(Pair.Text, Pair.Background);
		TestTrue(FString::Printf(TEXT("%s: %s contrast %.2f >= %.1f"), Mode, Pair.Name, Ratio, Pair.MinContrast), Ratio >= Pair.MinContrast);
	}
	FClaudeTheme::SetOverrideForTests(TOptional<bool>());
}

void FClaudeThemeSpec::Define()
{
	It("tells light theme backgrounds from dark ones", [this]()
	{
		TestFalse(TEXT("default dark theme"), FClaudeTheme::IsLightBackground(ClaudeThemeTest::DarkPanel));
		TestTrue(TEXT("light theme"), FClaudeTheme::IsLightBackground(ClaudeThemeTest::LightPanel));
		TestFalse(TEXT("mid gray counts as dark"), FClaudeTheme::IsLightBackground(FLinearColor::FromSRGBColor(FColor(110, 110, 110))));
	});

	It("keeps the original colors in the dark variant", [this]()
	{
		FClaudeTheme::SetOverrideForTests(false);
		TestEqual(TEXT("text"), FClaudeTheme::TextPrimary(), FLinearColor::White);
		TestEqual(TEXT("composer"), FClaudeTheme::InputFill(), FLinearColor::FromSRGBColor(FColor(30, 30, 34)));
		TestEqual(TEXT("Claude label"), FClaudeTheme::AssistantAccent(), FLinearColor(0.9f, 0.6f, 0.3f));
		FClaudeTheme::SetOverrideForTests(true);
		TestNotEqual(TEXT("light text differs"), FClaudeTheme::TextPrimary(), FLinearColor::White);
		TestEqual(TEXT("brand accent is the same"), FClaudeTheme::BrandAccent(), FLinearColor::FromSRGBColor(FColor(217, 119, 87)));
		FClaudeTheme::SetOverrideForTests(TOptional<bool>());
	});

	It("has readable text in the dark variant", [this]() { CheckReadable(false); });
	It("has readable text in the light variant", [this]() { CheckReadable(true); });
}

#endif
