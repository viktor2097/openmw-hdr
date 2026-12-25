#pragma once

#include <filesystem>
#include <string>

namespace omwhdr
{
    enum class OutputMode
    {
        Auto,
        ScRGB,
        HDR10
    };

    enum class TransferMode
    {
        Auto,
        ExtMemoryFd,
        Pbo
    };

    struct Config
    {
        bool enabled = true;
        bool upgradeSceneFbos = true;
        bool allowTearing = false;
        bool allowSoftwareVulkan = false;
        bool debugLog = false;
        float uiPaperWhiteNits = 200.0f;
        float fallbackSdrPaperWhiteNits = 200.0f;
        float hdrMaxLuminanceNits = 1000.0f;
        float emissiveHdrBoost = 1.5f;
        float starHdrBoost = 1.5f;
        OutputMode outputMode = OutputMode::Auto;
        TransferMode transferMode = TransferMode::Auto;
    };

    std::filesystem::path GetConfigDirectory();
    void InitLogging(bool verbose);
    void LogInfo(const char* fmt, ...);
    void LogWarn(const char* fmt, ...);
    void LogError(const char* fmt, ...);
    void LogDebug(const char* fmt, ...);

    Config LoadOrCreateConfig();
    Config GetConfig();
    void SetConfig(const Config& cfg);
}
