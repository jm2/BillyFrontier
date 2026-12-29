#pragma once

#include "CompilerSupport/filesystem.h"

#include <functional>
#include <string>

// Returns the bytes of a packaged asset (a path such as "Data/files.txt"),
// or throws std::runtime_error if it can't be read.
using PackagedAssetReader = std::function<std::string(const char* relativePath)>;

// Where Android assets are unpacked: a folder of its own inside the pref path.
// On Android, SDL_IOFromFile resolves a relative path such as "Data/foo" against
// internal storage (which is also SDL_GetPrefPath) before the APK's assets. An
// extraction straight into <pref>/Data would therefore shadow the APK, and after
// an app update the new extraction would copy the old unpacked bytes.
fs::path AndroidAssetExtractionRoot(const fs::path& prefPath);

// Read APK assets through SDL and atomically replace the extracted Data directory
// when the generated content identity differs from the last successful extraction.
void ExtractAndroidAssets(const fs::path& destinationRoot);

// Same, reading the packaged files (content.sha256, files.txt and each asset)
// through readPackaged. Tests use this to model Android's lookup order.
void ExtractAndroidAssets(const fs::path& destinationRoot, const PackagedAssetReader& readPackaged);
