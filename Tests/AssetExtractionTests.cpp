#include "assetextract.h"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

static void Check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

static void Write(const fs::path& path, const std::string& bytes)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path.c_str(), std::ios::binary);
    file << bytes;
    Check(file.good(), "fixture write failed");
}

static std::string Read(const fs::path& path)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// SDL 3 on Android opens a relative path from internal storage (which is also
// SDL_GetPrefPath) before it looks in the APK. Model that lookup order.
static PackagedAssetReader AndroidReader(const fs::path& internal, const fs::path& apk)
{
    return [internal, apk](const char* relativePath) {
        for (const fs::path& base : {internal, apk})
        {
            const fs::path candidate = base / relativePath;
            if (fs::is_regular_file(candidate))
                return Read(candidate);
        }
        throw std::runtime_error(std::string("Couldn't read asset: ") + relativePath);
    };
}

// Extract version 1 of the APK's assets, then install version 2 (new bytes and a new
// content ID) and extract again, as an app update does. Returns the asset's bytes after.
static std::string UpdateThroughAndroidLookup(const fs::path& scratch, bool useExtractionRoot)
{
    const fs::path internal = scratch / "internal";
    const fs::path apk = scratch / "apk";
    const fs::path root = useExtractionRoot ? AndroidAssetExtractionRoot(internal) : internal;
    const PackagedAssetReader reader = AndroidReader(internal, apk);
    Write(apk / "Data/System/gamecontrollerdb.txt", "controllers");
    Write(apk / "Data/files.txt", "Data/System/gamecontrollerdb.txt\nData/asset.bin\n");
    Write(apk / "Data/asset.bin", "v1 bytes");
    Write(apk / "Data/content.sha256", std::string(64, 'd'));
    ExtractAndroidAssets(root, reader);
    Check(Read(root / "Data/asset.bin") == "v1 bytes", "Android model: initial extraction failed");

    Write(apk / "Data/asset.bin", "v2 bytes");
    Write(apk / "Data/content.sha256", std::string(64, 'e'));
    ExtractAndroidAssets(root, reader);
    Check(Read(root / "Data/.asset-content") == std::string(64, 'e'), "Android model: update not marked current");
    return Read(root / "Data/asset.bin");
}

int main(int argc, char** argv)
{
    try
    {
        Check(argc == 2, "scratch directory required");
        fs::current_path(argv[1]);
        const auto destination = fs::current_path() / "installed";
        Write("Data/System/gamecontrollerdb.txt", "controllers");
        Write("Data/asset.bin", "old bytes");
        Write("Data/files.txt", "Data/System/gamecontrollerdb.txt\nData/asset.bin\n");
        Write("Data/content.sha256", std::string(64, 'a'));
        ExtractAndroidAssets(destination);
        Check(Read(destination / "Data/asset.bin") == "old bytes", "initial extraction failed");
        Write(destination / "Data/retained", "same content ID");
        ExtractAndroidAssets(destination);
        Check(fs::exists(destination / "Data/retained"), "same-content launch unnecessarily extracted");

        // A damaged installed marker must be repaired even without an APK update.
        fs::remove(destination / "Data/.asset-content");
        fs::create_directory(destination / "Data/.asset-content");
        Write(destination / "Data/asset.bin", "damaged bytes");
        ExtractAndroidAssets(destination);
        Check(Read(destination / "Data/asset.bin") == "old bytes", "unreadable marker prevented repair");
        Check(Read(destination / "Data/.asset-content") == std::string(64, 'a'), "marker was not repaired");

        // Marketing version never changes: only the packaged bytes/content ID do.
        Write("Data/asset.bin", "new bytes");
        Write("Data/content.sha256", std::string(64, 'b'));
        fs::remove("Data/System/gamecontrollerdb.txt");
        bool failed = false;
        try { ExtractAndroidAssets(destination); } catch (const std::exception&) { failed = true; }
        Check(failed, "incomplete extraction unexpectedly succeeded");
        Check(Read(destination / "Data/asset.bin") == "old bytes", "failure lost old installation");
        Check(Read(destination / "Data/.asset-content") == std::string(64, 'a'), "failure marked new assets current");
        Write("Data/System/gamecontrollerdb.txt", "controllers");
        ExtractAndroidAssets(destination);
        Check(Read(destination / "Data/asset.bin") == "new bytes", "same-version update left stale bytes");
        Check(!fs::exists(destination / "Data/retained"), "update retained deleted assets");

        fs::rename(destination / "Data", destination / "Data.old");
        ExtractAndroidAssets(destination);
        Check(Read(destination / "Data/asset.bin") == "new bytes", "interrupted swap not recovered");

        Write(destination / "Data.old/asset.bin", "stale backup");
        Write(destination / "Data.new/asset.bin", "abandoned staging");
        ExtractAndroidAssets(destination);
        Check(!fs::exists(destination / "Data.old"), "completed swap retained old backup");
        Check(!fs::exists(destination / "Data.new"), "current assets retained abandoned staging");

        Write("Data/content.sha256", std::string(64, 'c'));
        Write("Data/files.txt", "Data/../../outside\n");
        std::string refusal;
        try { ExtractAndroidAssets(destination); } catch (const std::exception& error) { refusal = error.what(); }
        // A missing-file error doesn't count: path validation must refuse it before any read.
        Check(refusal.rfind("Unsafe asset path in manifest:", 0) == 0, "unsafe manifest not refused by path validation");
        Check(Read(destination / "Data/asset.bin") == "new bytes", "unsafe manifest lost installed data");

        // An app update must replace the unpacked assets with the APK's new bytes.
        const fs::path android = fs::current_path() / "android";
        Check(UpdateThroughAndroidLookup(android / "fixed", true) == "v2 bytes",
              "app update kept the previously extracted assets");
        Check(!fs::exists(android / "fixed/internal/Data"), "assets were unpacked where they shadow the APK");
        // Control: unpacking straight into internal storage reproduces the stale copy,
        // which shows the lookup model above is the one that matters.
        Check(UpdateThroughAndroidLookup(android / "control", false) == "v1 bytes",
              "Android lookup model no longer reproduces APK shadowing");

        std::cout << "Asset extraction tests passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
