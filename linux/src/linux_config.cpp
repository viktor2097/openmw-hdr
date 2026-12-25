#include "linux_config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>
#include <fstream>
#include <mutex>
#include <sys/time.h>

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

        bool PathExistsNoThrow(const std::filesystem::path& p)
        {
            std::error_code ec;
            return std::filesystem::exists(p, ec) && !ec;
        }

        std::filesystem::path GetLogPath()
        {
            if (const char* envLog = std::getenv("OPENMW_HDR_LOG"); envLog && envLog[0])
                return std::filesystem::path(envLog);
            return GetConfigDirectory() / "openmw_hdr.log";
        }

        void WriteLogLine(const char* level, const char* fmt, va_list args)
        {
            std::lock_guard<std::mutex> lock(g_logMutex);
            if (!g_logFile)
            {
                auto p = GetLogPath();
                std::error_code ec;
                if (p.has_parent_path())
                    std::filesystem::create_directories(p.parent_path(), ec);
                g_logFile = std::fopen(p.c_str(), "w");
            }
            if (!g_logFile)
                return;

            struct timeval tv{};
            gettimeofday(&tv, nullptr);
            struct tm tmBuf{};
            localtime_r(&tv.tv_sec, &tmBuf);
            std::fprintf(g_logFile, "[%02d:%02d:%02d.%03ld][%s] ",
                tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec, tv.tv_usec / 1000L, level);
            std::vfprintf(g_logFile, fmt, args);
            std::fputc('\n', g_logFile);
            std::fflush(g_logFile);
        }

        void WriteDefaultIni(const std::filesystem::path& path)
        {
            std::error_code ec;
            if (path.has_parent_path())
                std::filesystem::create_directories(path.parent_path(), ec);
            std::ofstream out(path, std::ios::binary);
            if (!out)
                return;
            out << "# OpenMW True HDR (Linux / Steam Deck OLED) configuration\n\n"
                << "[HDR]\n"
                << "Enabled = true\n"
                << "UpgradeSceneFBOs = true\n"
                << "# auto, hdr10 (10-bit PQ Rec.2020), or scrgb (16-bit float)\n"
                << "OutputMode = auto\n"
                << "# auto, ext_memory, or pbo\n"
                << "TransferMode = auto\n"
                << "# UI brightness in nits (40-600) when true_hdr is not running; F2 -> UI / HUD Brightness overrides it\n"
                << "UiPaperWhiteNits = 200.0\n"
                << "# Brightness in nits (80-500) of menus and loading screens when true_hdr is not running\n"
                << "FallbackSdrPaperWhiteNits = 200.0\n"
                << "# HDR10 metadata peak in nits (200-4000); set to the same value as F2 -> Peak Brightness\n"
                << "HdrMaxLuminanceNits = 1000.0\n"
                << "# Multiplier (1.0-3.0) for full-emissive surfaces when HDR Emissive Light Boost is on in F2; 1.0 disables it\n"
                << "EmissiveHdrBoost = 1.5\n"
                << "# Multiplier (1.0-4.0) for bright night-sky stars in HDR (dark sky, nebulae & moons untouched); 1.0 disables it\n"
                << "StarHdrBoost = 1.5\n"
                << "AllowTearing = false\n"
                << "AllowSoftwareVulkan = false\n"
                << "DebugLog = false\n";
        }
    }

    std::filesystem::path GetConfigDirectory()
    {
        if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && xdg[0])
            return std::filesystem::path(xdg) / "openmw";
        if (const char* home = std::getenv("HOME"); home && home[0])
            return std::filesystem::path(home) / ".config" / "openmw";
        Dl_info info{};
        if (dladdr(reinterpret_cast<const void*>(&GetConfigDirectory), &info) && info.dli_fname)
            return std::filesystem::path(info.dli_fname).parent_path();
        std::error_code ec;
        auto cwd = std::filesystem::current_path(ec);
        return ec ? std::filesystem::path("/tmp") : cwd;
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
        std::filesystem::path iniPath;
        if (const char* envIni = std::getenv("OPENMW_HDR_CONFIG"); envIni && envIni[0])
        {
            iniPath = envIni;
        }
        else
        {
            // Prefer user config in ~/.config/openmw/openmw_hdr.ini over shipped default beside .so.
            auto userIni = GetConfigDirectory() / "openmw_hdr.ini";
            if (PathExistsNoThrow(userIni))
            {
                iniPath = userIni;
            }
            else
            {
                Dl_info info{};
                if (dladdr(reinterpret_cast<const void*>(&LoadOrCreateConfig), &info) && info.dli_fname)
                {
                    auto besideSo = std::filesystem::path(info.dli_fname).parent_path() / "openmw_hdr.ini";
                    if (PathExistsNoThrow(besideSo))
                        iniPath = besideSo;
                }
                if (iniPath.empty())
                    iniPath = userIni;
            }
        }

        if (!PathExistsNoThrow(iniPath))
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
            else if (key == "allowtearing") cfg.allowTearing = ParseBool(val, cfg.allowTearing);
            else if (key == "allowsoftwarevulkan") cfg.allowSoftwareVulkan = ParseBool(val, cfg.allowSoftwareVulkan);
            else if (key == "debuglog") cfg.debugLog = ParseBool(val, cfg.debugLog);
            else if (key == "uipaperwhitenits")
            {
                try { cfg.uiPaperWhiteNits = std::clamp(std::stof(val), 40.0f, 600.0f); } catch (...) {}
            }
            else if (key == "fallbacksdrpaperwhitenits")
            {
                try { cfg.fallbackSdrPaperWhiteNits = std::clamp(std::stof(val), 80.0f, 500.0f); } catch (...) {}
            }
            else if (key == "hdrmaxluminancenits")
            {
                try { cfg.hdrMaxLuminanceNits = std::clamp(std::stof(val), 200.0f, 4000.0f); } catch (...) {}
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
                if (l == "hdr10" || l == "pq") cfg.outputMode = OutputMode::HDR10;
                else if (l == "scrgb") cfg.outputMode = OutputMode::ScRGB;
                else cfg.outputMode = OutputMode::Auto;
            }
            else if (key == "transfermode")
            {
                std::string l = ToLower(val);
                if (l == "ext_memory" || l == "ext" || l == "fd") cfg.transferMode = TransferMode::ExtMemoryFd;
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
