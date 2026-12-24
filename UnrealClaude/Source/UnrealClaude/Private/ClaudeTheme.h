// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/**
 * Colors of the chat panel, by role, in a dark and a light variant. The variant follows the editor's
 * theme (Editor Preferences -> Appearance -> Theme): light when the theme's background is light.
 *
 * Every getter reads the current theme, so brushes and styles fetched through attributes switch as
 * soon as the theme changes; colors baked into widgets that were already built switch on rebuild.
 * The dark variants are the panel's original colors.
 */
class FClaudeTheme
{
public:
	/** True when the editor theme has a light background */
	static bool IsLight();

	/** Whether a background color counts as light (perceived luminance above the middle) */
	static bool IsLightBackground(const FLinearColor& Background);

	/** Tests only: force a variant (unset = follow the editor theme) */
	static void SetOverrideForTests(TOptional<bool> bLight);

	// Text
	static FLinearColor TextPrimary();     // message text, bold/italic
	static FLinearColor TextSecondary();   // labels, chips
	static FLinearColor TextMuted();       // hints, timestamps
	static FLinearColor TextFaint();       // least important (line numbers, stats)
	static FLinearColor Heading();
	static FLinearColor Link();
	static FLinearColor CodeText();
	static FLinearColor CodeLabel();       // language tag above code blocks

	// Who is talking
	static FLinearColor UserAccent();
	static FLinearColor AssistantAccent();

	/** Claude orange: send button, focused composer outline (same in both themes) */
	static FLinearColor BrandAccent();

	// Status
	static FLinearColor Success();
	static FLinearColor Warning();
	static FLinearColor Caution();
	static FLinearColor Error();
	static FLinearColor WarningBannerBg();
	static FLinearColor WarningBannerText();
	static FLinearColor ErrorBannerBg();
	static FLinearColor ErrorBannerText();

	// Surfaces
	static FLinearColor UserBubble();
	static FLinearColor InputFill();
	static FLinearColor InputFillHover();
	static FLinearColor InputFillPressed();
	static FLinearColor Outline();
	static FLinearColor ChipFill();
	static FLinearColor ButtonSecondary();
	static FLinearColor ButtonDisabled();
	static FLinearColor Surface();         // tool cards, code blocks
	static FLinearColor CodeBg();          // inline code panels, script output
	static FLinearColor CodeBorder();
	static FLinearColor CodeAccent();      // bar at the left of code blocks
	static FLinearColor QuoteBg();
	static FLinearColor QuoteAccent();
	static FLinearColor Rule();            // horizontal rule
	static FLinearColor TableBorder();
	static FLinearColor TableHeaderBg();
	static FLinearColor TableRowBg();
	static FLinearColor TableRowAltBg();

	// Mention tags in the composer
	static FLinearColor TagNeutral();
	static FLinearColor TagBlue();
	static FLinearColor TagGreen();
	static FLinearColor TagWarning();

private:
	static FLinearColor Pick(const FLinearColor& Dark, const FLinearColor& Light) { return IsLight() ? Light : Dark; }
	static FLinearColor SRGB(uint8 R, uint8 G, uint8 B, uint8 A = 255) { return FLinearColor::FromSRGBColor(FColor(R, G, B, A)); }
};
