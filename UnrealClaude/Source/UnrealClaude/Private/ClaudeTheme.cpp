// Copyright Silvanei Martins. Todos os direitos reservados.

#include "ClaudeTheme.h"
#include "Styling/StyleColors.h"

namespace
{
	TOptional<bool> GLightOverride;
}

bool FClaudeTheme::IsLight()
{
	if (GLightOverride.IsSet())
	{
		return GLightOverride.GetValue();
	}
	return IsLightBackground(USlateThemeManager::Get().GetColor(EStyleColor::Background));
}

bool FClaudeTheme::IsLightBackground(const FLinearColor& Background)
{
	// Theme colors are linear; compare the perceived (sRGB) brightness
	const FColor SRGB = Background.ToFColor(true);
	const float Luma = (0.299f * SRGB.R + 0.587f * SRGB.G + 0.114f * SRGB.B) / 255.0f;
	return Luma > 0.5f;
}

void FClaudeTheme::SetOverrideForTests(TOptional<bool> bLight)
{
	GLightOverride = bLight;
}

// Dark values are the panel's original colors (linear FLinearColor literals or sRGB FColor);
// light values are authored in sRGB.

FLinearColor FClaudeTheme::TextPrimary()      { return Pick(FLinearColor::White, SRGB(28, 28, 32)); }
FLinearColor FClaudeTheme::TextSecondary()    { return Pick(FLinearColor(0.75f, 0.75f, 0.8f), SRGB(64, 64, 72)); }
FLinearColor FClaudeTheme::TextMuted()        { return Pick(FLinearColor(0.55f, 0.55f, 0.6f), SRGB(100, 100, 110)); }
FLinearColor FClaudeTheme::TextFaint()        { return Pick(FLinearColor(0.4f, 0.4f, 0.45f), SRGB(135, 135, 145)); }
FLinearColor FClaudeTheme::Heading()          { return Pick(FLinearColor(0.85f, 0.85f, 0.9f), SRGB(20, 20, 26)); }
FLinearColor FClaudeTheme::Link()             { return Pick(FLinearColor(0.4f, 0.7f, 1.0f), SRGB(0, 95, 200)); }
FLinearColor FClaudeTheme::CodeText()         { return Pick(FLinearColor(0.8f, 0.85f, 0.75f), SRGB(40, 70, 30)); }
FLinearColor FClaudeTheme::CodeLabel()        { return Pick(FLinearColor(0.5f, 0.6f, 0.7f), SRGB(70, 95, 125)); }

FLinearColor FClaudeTheme::UserAccent()       { return Pick(FLinearColor(0.4f, 0.6f, 1.0f), SRGB(30, 90, 200)); }
FLinearColor FClaudeTheme::AssistantAccent()  { return Pick(FLinearColor(0.9f, 0.6f, 0.3f), SRGB(175, 85, 20)); }
FLinearColor FClaudeTheme::BrandAccent()      { return SRGB(217, 119, 87); }

FLinearColor FClaudeTheme::Success()          { return Pick(FLinearColor(0.3f, 0.85f, 0.3f), SRGB(20, 125, 45)); }
FLinearColor FClaudeTheme::Warning()          { return Pick(FLinearColor(1.0f, 0.5f, 0.0f), SRGB(190, 90, 0)); }
FLinearColor FClaudeTheme::Caution()          { return Pick(FLinearColor(1.0f, 0.8f, 0.0f), SRGB(150, 110, 0)); }
FLinearColor FClaudeTheme::Error()            { return Pick(FLinearColor(1.0f, 0.3f, 0.3f), SRGB(195, 30, 30)); }
FLinearColor FClaudeTheme::WarningBannerBg()  { return Pick(FLinearColor(0.28f, 0.16f, 0.04f, 1.0f), SRGB(253, 240, 214)); }
FLinearColor FClaudeTheme::WarningBannerText(){ return Pick(FLinearColor(1.0f, 0.85f, 0.6f), SRGB(110, 65, 0)); }
FLinearColor FClaudeTheme::ErrorBannerBg()    { return Pick(FLinearColor(0.3f, 0.08f, 0.08f, 1.0f), SRGB(253, 226, 226)); }
FLinearColor FClaudeTheme::ErrorBannerText()  { return Pick(FLinearColor(1.0f, 0.5f, 0.5f), SRGB(150, 20, 20)); }

FLinearColor FClaudeTheme::UserBubble()       { return Pick(SRGB(46, 46, 54), SRGB(228, 230, 238)); }
FLinearColor FClaudeTheme::InputFill()        { return Pick(SRGB(30, 30, 34), SRGB(255, 255, 255)); }
FLinearColor FClaudeTheme::InputFillHover()   { return Pick(SRGB(42, 42, 48), SRGB(246, 246, 249)); }
FLinearColor FClaudeTheme::InputFillPressed() { return Pick(SRGB(24, 24, 28), SRGB(232, 232, 238)); }
FLinearColor FClaudeTheme::Outline()          { return Pick(SRGB(64, 64, 72), SRGB(196, 196, 206)); }
FLinearColor FClaudeTheme::ChipFill()         { return Pick(SRGB(58, 52, 50), SRGB(250, 232, 224)); }
FLinearColor FClaudeTheme::ButtonSecondary()  { return Pick(SRGB(80, 80, 88), SRGB(120, 120, 132)); }
FLinearColor FClaudeTheme::ButtonDisabled()   { return Pick(SRGB(52, 52, 58), SRGB(200, 200, 208)); }
FLinearColor FClaudeTheme::Surface()          { return Pick(FLinearColor(0.10f, 0.10f, 0.13f, 1.0f), SRGB(240, 240, 244)); }
FLinearColor FClaudeTheme::CodeBg()           { return Pick(FLinearColor(0.04f, 0.04f, 0.06f, 1.0f), SRGB(244, 244, 247)); }
FLinearColor FClaudeTheme::CodeBorder()       { return Pick(FLinearColor(0.35f, 0.35f, 0.40f), SRGB(200, 200, 210)); }
FLinearColor FClaudeTheme::CodeAccent()       { return Pick(FLinearColor(0.15f, 0.22f, 0.30f), SRGB(150, 180, 220)); }
FLinearColor FClaudeTheme::QuoteBg()          { return Pick(FLinearColor(0.08f, 0.08f, 0.10f), SRGB(238, 238, 243)); }
FLinearColor FClaudeTheme::QuoteAccent()      { return Pick(FLinearColor(0.3f, 0.3f, 0.4f), SRGB(165, 165, 185)); }
FLinearColor FClaudeTheme::Rule()             { return Pick(FLinearColor(0.2f, 0.2f, 0.25f, 0.8f), SRGB(200, 200, 210, 204)); }
FLinearColor FClaudeTheme::TableBorder()      { return Pick(FLinearColor(0.25f, 0.25f, 0.30f), SRGB(205, 205, 215)); }
FLinearColor FClaudeTheme::TableHeaderBg()    { return Pick(FLinearColor(0.12f, 0.12f, 0.15f), SRGB(228, 228, 235)); }
FLinearColor FClaudeTheme::TableRowBg()       { return Pick(FLinearColor(0.06f, 0.06f, 0.08f), SRGB(250, 250, 252)); }
FLinearColor FClaudeTheme::TableRowAltBg()    { return Pick(FLinearColor(0.04f, 0.04f, 0.06f), SRGB(242, 242, 246)); }

FLinearColor FClaudeTheme::TagNeutral()       { return Pick(SRGB(150, 150, 160), SRGB(95, 95, 105)); }
FLinearColor FClaudeTheme::TagBlue()          { return Pick(SRGB(110, 170, 255), SRGB(25, 95, 200)); }
FLinearColor FClaudeTheme::TagGreen()         { return Pick(SRGB(120, 200, 140), SRGB(25, 120, 55)); }
FLinearColor FClaudeTheme::TagWarning()       { return Pick(SRGB(240, 190, 90), SRGB(150, 95, 0)); }
