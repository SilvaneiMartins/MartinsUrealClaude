// Copyright Silvanei Martins. Todos os direitos reservados.

#pragma once

#include "CoreMinimal.h"

/**
 * Utility class for clipboard image operations.
 * Reads image data from the Windows clipboard and saves as PNG.
 */
class FClipboardImageUtils
{
public:
	/** Check if the clipboard currently contains image data */
	static bool ClipboardHasImage();

	/**
	 * Save the current clipboard image to a PNG file.
	 * @param OutFilePath - Receives the full path to the saved PNG
	 * @param SaveDirectory - Directory to save the file in
	 * @return true if image was successfully saved
	 */
	static bool SaveClipboardImageToFile(FString& OutFilePath, const FString& SaveDirectory);

	/**
	 * Save the PIE viewport (or the active level viewport) as a PNG, downscaled to at most 1568px.
	 * @param OutError - Message for the user when it fails
	 */
	static bool CaptureViewportToFile(FString& OutFilePath, const FString& SaveDirectory, FString& OutError);

	/** Nearest-neighbor resize of BGRA pixels */
	static void ResizePixels(const TArray<FColor>& InPixels, int32 InWidth, int32 InHeight,
		TArray<FColor>& OutPixels, int32 OutWidth, int32 OutHeight);

	/** Delete old clipboard_*.png and viewport_*.png files beyond the max age */
	static void CleanupOldScreenshots(const FString& Directory, double MaxAgeSeconds);

	/** Get the default screenshot save directory (Saved/UnrealClaude/screenshots/) */
	static FString GetScreenshotDirectory();
};
