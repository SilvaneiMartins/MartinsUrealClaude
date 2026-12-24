// Copyright Silvanei Martins. Todos os direitos reservados.

#include "MCPTool_CaptureViewport.h"
#include "UnrealClaudeModule.h"
#include "Editor.h"
#include "LevelEditor.h"
#include "SLevelViewport.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/Base64.h"
#include "UnrealClient.h"
#include "Slate/SceneViewport.h"
#include "ClipboardImageUtils.h"

namespace
{
	constexpr int32 TargetWidth = 1024;
	constexpr int32 TargetHeight = 576;
	constexpr int32 JPEGQuality = 70;
}

FMCPToolResult FMCPTool_CaptureViewport::Execute(const TSharedRef<FJsonObject>& Params)
{
	if (!GEditor)
	{
		return FMCPToolResult::Error(TEXT("Editor is not available."));
	}

	// Prefer PIE viewport when active; falls back to the editor viewport
	FViewport* Viewport = GEditor->GetPIEViewport();
	FString ViewportType = TEXT("PIE");

	if (!Viewport)
	{
		Viewport = GEditor->GetActiveViewport();
		ViewportType = TEXT("Editor");
	}

	if (!Viewport)
	{
		return FMCPToolResult::Error(TEXT("No viewport available. Open a level or start PIE."));
	}

	const FIntPoint ViewportSize = Viewport->GetSizeXY();
	if (ViewportSize.X <= 0 || ViewportSize.Y <= 0)
	{
		return FMCPToolResult::Error(TEXT("Viewport has invalid size."));
	}

	TArray<FColor> Pixels;
	if (!Viewport->ReadPixels(Pixels))
	{
		return FMCPToolResult::Error(TEXT("Failed to read viewport pixels."));
	}

	const int32 ExpectedPixels = ViewportSize.X * ViewportSize.Y;
	if (Pixels.Num() != ExpectedPixels)
	{
		return FMCPToolResult::Error(TEXT("Pixel array size mismatch."));
	}

	TArray<FColor> ResizedPixels;
	FClipboardImageUtils::ResizePixels(Pixels, ViewportSize.X, ViewportSize.Y, ResizedPixels, TargetWidth, TargetHeight);

	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>("ImageWrapper");
	TSharedPtr<IImageWrapper> ImageWrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::JPEG);

	if (!ImageWrapper.IsValid())
	{
		return FMCPToolResult::Error(TEXT("Failed to create image wrapper."));
	}

	// FColor is BGRA on little-endian platforms — declare BGRA so JPEG encoder doesn't swap channels
	if (!ImageWrapper->SetRaw(ResizedPixels.GetData(), ResizedPixels.Num() * sizeof(FColor),
		TargetWidth, TargetHeight, ERGBFormat::BGRA, 8))
	{
		return FMCPToolResult::Error(TEXT("Failed to set image data."));
	}

	// UE 5.x ImageWrapper returns TArray64 directly (not via out-param like 5.6 and earlier)
	TArray64<uint8> CompressedData = ImageWrapper->GetCompressed(JPEGQuality);
	if (CompressedData.Num() == 0)
	{
		return FMCPToolResult::Error(TEXT("Failed to compress image to JPEG."));
	}

	const FString Base64Image = FBase64::Encode(CompressedData.GetData(), CompressedData.Num());

	// Sidecar metadata. image_base64 is no longer set here — BuildToolResultJson
	// emits it as a backward-compat shim alongside the canonical `base64` field.
	TSharedPtr<FJsonObject> ResultData = MakeShared<FJsonObject>();
	ResultData->SetNumberField(TEXT("width"), TargetWidth);
	ResultData->SetNumberField(TEXT("height"), TargetHeight);
	ResultData->SetStringField(TEXT("format"), TEXT("jpeg"));
	ResultData->SetNumberField(TEXT("quality"), JPEGQuality);
	ResultData->SetStringField(TEXT("viewport_type"), ViewportType);
	ResultData->SetNumberField(TEXT("original_width"), ViewportSize.X);
	ResultData->SetNumberField(TEXT("original_height"), ViewportSize.Y);

	UE_LOG(LogUnrealClaude, Log, TEXT("Captured %s viewport: %dx%d -> %dx%d JPEG (%d bytes base64)"),
		*ViewportType, ViewportSize.X, ViewportSize.Y, TargetWidth, TargetHeight, Base64Image.Len());

	return FMCPToolResult::Image(
		Base64Image,
		TEXT("image/jpeg"),
		FString::Printf(TEXT("Captured %s viewport: %dx%d JPEG"), *ViewportType, TargetWidth, TargetHeight),
		ResultData
	);
}
