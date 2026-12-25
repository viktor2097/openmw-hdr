#include "config.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <share.h>

extern HMODULE g_selfModule;

namespace omwhdr
{
    namespace
    {
        std::mutex g_logMutex;
        FILE* g_logFile = nullptr;
        bool g_verbose = false;

        std::mutex g_cfgMutex;
        Config g_config{};

        std::string Trim(std::string s)
        {
            auto isSpace = [](unsigned char c) { return std::isspace(c) != 0; };
            s.erase(s.begin(), std::find_if_not(s.begin(), s.end(), isSpace));
            s.erase(std::find_if_not(s.rbegin(), s.rend(), isSpace).base(), s.end());
            return s;
        }

        std::string ToLower(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return s;
        }

        bool ParseBool(const std::string& v, bool fallback)
        {
            std::string l = ToLower(v);
            if (l == "1" || l == "true" || l == "yes" || l == "on") return true;
            if (l == "0" || l == "false" || l == "no" || l == "off") return false;
            return fallback;
        }

        void WriteLogLine(const char* level, const char* fmt, va_list args)
        {
            std::lock_guard<std::mutex> lock(g_logMutex);
            if (!g_logFile)
            {
                auto path = GetPluginDirectory() / L"openmw_hdr.log";
                g_logFile = _wfsopen(path.c_str(), L"w", _SH_DENYWR);
            }
            if (!g_logFile)
                return;

            SYSTEMTIME st{};
            GetLocalTime(&st);
            std::fprintf(g_logFile, "[%02u:%02u:%02u.%03u][%s] ",
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, level);
            std::vfprintf(g_logFile, fmt, args);
            std::fputc('\n', g_logFile);
            std::fflush(g_logFile);
        }

        void WriteDefaultIni(const std::filesystem::path& path)
        {
            std::ofstream out(path, std::ios::binary);
            if (!out)
                return;
            out << "# OpenMW True HDR configuration\n"
                << "# Hotkeys: Ctrl+Alt+H toggle HDR, Ctrl+Alt+R reload config\n\n"
                << "[HDR]\n"
                << "Enabled = true\n"
                << "UpgradeSceneFBOs = true\n"
                << "# Keep HDR working in Fullscreen and Windowed Fullscreen: stops the OpenGL driver from taking a\n"
                << "# borderless full-screen window out of desktop composition, which switches the monitor to SDR\n"
                << "FullscreenHdrGuard = true\n"
                << "# scrgb (16-bit float) or hdr10 (10-bit PQ Rec.2020)\n"
                << "OutputMode = scrgb\n"
                << "# auto, wgl_interop, ext_memory, or pbo\n"
                << "TransferMode = auto\n"
                << "# UI brightness in nits (40-600) when true_hdr is not running; F2 -> UI / HUD Brightness overrides it\n"
                << "UiPaperWhiteNits = 200.0\n"
                << "# Brightness in nits (80-500) of menus and loading screens when true_hdr is not running\n"
                << "FallbackSdrPaperWhiteNits = 200.0\n"
                << "# Multiplier (1.0-3.0) for full-emissive surfaces when HDR Emissive Light Boost is on in F2; 1.0 disables it\n"
                << "EmissiveHdrBoost = 1.5\n"
                << "# Multiplier (1.0-4.0) for bright night-sky stars in HDR (dark sky, nebulae & moons untouched); 1.0 disables it\n"
                << "StarHdrBoost = 1.5\n"
                << "AllowTearing = true\n"
                << "DebugLog = false\n";
        }
    }

    std::filesystem::path GetPluginDirectory()
    {
        wchar_t buf[MAX_PATH * 2]{};
        DWORD len = GetModuleFileNameW(g_selfModule, buf, static_cast<DWORD>(std::size(buf)));
        if (len == 0)
            return std::filesystem::current_path();
        return std::filesystem::path(buf).parent_path();
    }

    void InitLogging(bool verbose)
    {
        std::lock_guard<std::mutex> lock(g_logMutex);
        g_verbose = verbose;
    }

    void LogInfo(const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        WriteLogLine("INFO", fmt, args);
        va_end(args);
    }

    void LogWarn(const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        WriteLogLine("WARN", fmt, args);
        va_end(args);
    }

    void LogError(const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        WriteLogLine("ERR ", fmt, args);
        va_end(args);
    }

    void LogDebug(const char* fmt, ...)
    {
        if (!g_verbose)
            return;
        va_list args;
        va_start(args, fmt);
        WriteLogLine("DBG ", fmt, args);
        va_end(args);
    }

    Config LoadOrCreateConfig()
    {
        Config cfg{};
        auto iniPath = GetPluginDirectory() / L"openmw_hdr.ini";
        if (!std::filesystem::exists(iniPath))
            WriteDefaultIni(iniPath);

        std::ifstream in(iniPath);
        std::string line;
        while (std::getline(in, line))
        {
            if (auto p = line.find('#'); p != std::string::npos) line.erase(p);
            if (auto p = line.find(';'); p != std::string::npos) line.erase(p);
            line = Trim(line);
            if (line.empty() || line[0] == '[')
                continue;
            auto eq = line.find('=');
            if (eq == std::string::npos)
                continue;

            std::string key = ToLower(Trim(line.substr(0, eq)));
            std::string val = Trim(line.substr(eq + 1));

            if (key == "enabled") cfg.enabled = ParseBool(val, cfg.enabled);
            else if (key == "upgradescenefbos") cfg.upgradeSceneFbos = ParseBool(val, cfg.upgradeSceneFbos);
            else if (key == "fullscreenhdrguard") cfg.fullscreenHdrGuard = ParseBool(val, cfg.fullscreenHdrGuard);
            else if (key == "allowtearing") cfg.allowTearing = ParseBool(val, cfg.allowTearing);
            else if (key == "debuglog") cfg.debugLog = ParseBool(val, cfg.debugLog);
            else if (key == "uipaperwhitenits")
            {
                try { cfg.uiPaperWhiteNits = std::clamp(std::stof(val), 40.0f, 600.0f); } catch (...) {}
            }
            else if (key == "fallbacksdrpaperwhitenits")
            {
                try { cfg.fallbackSdrPaperWhiteNits = std::clamp(std::stof(val), 80.0f, 500.0f); } catch (...) {}
            }
            else if (key == "emissivehdrboost")
            {
                try { cfg.emissiveHdrBoost = std::clamp(std::stof(val), 1.0f, 3.0f); } catch (...) {}
            }
            else if (key == "starhdrboost")
            {
                try { cfg.starHdrBoost = std::clamp(std::stof(val), 1.0f, 4.0f); } catch (...) {}
            }
            else if (key == "outputmode")
            {
                std::string l = ToLower(val);
                cfg.outputMode = (l == "hdr10" || l == "pq") ? OutputMode::HDR10 : OutputMode::ScRGB;
            }
            else if (key == "transfermode")
            {
                std::string l = ToLower(val);
                if (l == "wgl_interop" || l == "wgl") cfg.transferMode = TransferMode::WglInterop;
                else if (l == "ext_memory" || l == "ext") cfg.transferMode = TransferMode::ExtMemory;
                else if (l == "pbo") cfg.transferMode = TransferMode::Pbo;
                else cfg.transferMode = TransferMode::Auto;
            }
        }

        InitLogging(cfg.debugLog);
        SetConfig(cfg);
        return cfg;
    }

    Config GetConfig()
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        return g_config;
    }

    void SetConfig(const Config& cfg)
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_config = cfg;
    }
}
