#pragma once

// Shader-source helpers shared by the Windows ReShade add-on and the Linux LD_PRELOAD library.
// Header-only and standard-library-only so both builds can include it.

#include <charconv>
#include <optional>
#include <string>
#include <string_view>

#define OMW_HDR_VERSION "1.6.0"

namespace omwhdr
{
    // String in the final pass of true_hdr.omwfx; everything OpenMW draws after that pass is MyGUI.
    inline constexpr std::string_view kTrueHdrMarker = "OPENMW_TRUE_HDR_OUTPUT_PASS";

    // true_hdr.omwfx settings the add-on needs on the CPU. OpenMW compiles a non-dynamic .omwfx uniform as
    // "const <type> <name>=<value>;", so they are read from the pass source. A field is empty when the uniform
    // was compiled as a real uniform instead (OpenMW's debug shader mode).
    struct TrueHdrStatics
    {
        std::optional<bool> emissiveBoost;   // uHdrEmissiveBoost
        std::optional<float> paperWhiteNits; // uPaperWhiteNits
    };

    namespace detail
    {
        // Returns the text after "const <type> <name> =" up to the terminating ';', or an empty view.
        inline std::string_view StaticInitializer(std::string_view src, std::string_view type, std::string_view name)
        {
            std::string prefix = "const ";
            prefix.append(type).append(" ").append(name);
            size_t pos = 0;
            while ((pos = src.find(prefix, pos)) != std::string_view::npos)
            {
                size_t cur = pos + prefix.size();
                pos = cur;
                while (cur < src.size() && (src[cur] == ' ' || src[cur] == '\t'))
                    ++cur;
                // Anything but '=' here means a longer identifier that merely starts with `name`.
                if (cur >= src.size() || src[cur] != '=')
                    continue;
                ++cur;
                while (cur < src.size() && (src[cur] == ' ' || src[cur] == '\t'))
                    ++cur;
                const size_t end = src.find(';', cur);
                if (end == std::string_view::npos || end - cur > 32)
                    return {};
                std::string_view value = src.substr(cur, end - cur);
                while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
                    value.remove_suffix(1);
                return value;
            }
            return {};
        }
    }

    inline TrueHdrStatics ParseTrueHdrStatics(std::string_view src)
    {
        TrueHdrStatics out;

        const std::string_view boost = detail::StaticInitializer(src, "bool", "uHdrEmissiveBoost");
        if (boost == "true")
            out.emissiveBoost = true;
        else if (boost == "false")
            out.emissiveBoost = false;

        const std::string_view paper = detail::StaticInitializer(src, "float", "uPaperWhiteNits");
        if (!paper.empty())
        {
            float nits = 0.0f;
            const auto res = std::from_chars(paper.data(), paper.data() + paper.size(), nits);
            if (res.ec == std::errc() && nits >= 1.0f && nits <= 10000.0f)
                out.paperWhiteNits = nits;
        }
        return out;
    }

    // Rewrites an OpenMW object shader so its emission term is multiplied by the uniform omwHdrEmissiveBoost
    // wherever the material's emission color is at least 0.85 in some channel. Returns false, leaving
    // outPatched unspecified, when the source has no emission term this recognizes or is already patched.
    inline bool PatchEmissiveShaderSource(std::string_view src, std::string& outPatched)
    {
        if (src.find("omwHdrEmissiveBoost") != std::string_view::npos)
            return false;

        // OpenMW 0.49 - 0.51: uniform float emissiveMult.
        {
            constexpr std::string_view kDecl = "uniform float emissiveMult;";
            constexpr std::string_view kTarget = "getEmissionColor().xyz * emissiveMult";
            const size_t declPos = src.find(kDecl);
            const size_t targetPos = src.find(kTarget);
            if (declPos != std::string_view::npos && targetPos != std::string_view::npos && declPos < targetPos)
            {
                constexpr std::string_view kDeclRepl =
                    "uniform float emissiveMult;\nuniform float omwHdrEmissiveBoost;";
                constexpr std::string_view kTargetRepl =
                    "(getEmissionColor().xyz * emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(getEmissionColor().r, max(getEmissionColor().g, getEmissionColor().b)))))";

                outPatched.clear();
                outPatched.reserve(src.size() + 220);
                outPatched.append(src.substr(0, declPos));
                outPatched.append(kDeclRepl);
                outPatched.append(src.substr(declPos + kDecl.size(), targetPos - (declPos + kDecl.size())));
                outPatched.append(kTargetRepl);
                outPatched.append(src.substr(targetPos + kTarget.size()));
                return true;
            }
        }

        // OpenMW 0.52+: Material struct (objects.frag, bs/default.frag, objects.vert).
        constexpr std::string_view kFrag052 = "getEmissionColor(material, passColor).xyz * material.emissiveMult";
        constexpr std::string_view kVert052 = "emissionColor * material.emissiveMult";
        const bool hasFrag052 = src.find(kFrag052) != std::string_view::npos;
        const bool hasVert052 = src.find(kVert052) != std::string_view::npos;
        if (!hasFrag052 && !hasVert052)
            return false;

        const size_t mainPos = src.find("void main(");
        if (mainPos == std::string_view::npos)
            return false;

        outPatched.clear();
        outPatched.reserve(src.size() + 512);
        outPatched.append(src.substr(0, mainPos));
        outPatched.append("uniform float omwHdrEmissiveBoost;\n");

        const std::string_view target = hasFrag052 ? kFrag052 : kVert052;
        const std::string_view repl = hasFrag052
            ? std::string_view("(getEmissionColor(material, passColor).xyz * material.emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(getEmissionColor(material, passColor).r, max(getEmissionColor(material, passColor).g, getEmissionColor(material, passColor).b)))))")
            : std::string_view("(emissionColor * material.emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(emissionColor.r, max(emissionColor.g, emissionColor.b)))))");

        size_t cursor = mainPos;
        bool replacedAny = false;
        while (true)
        {
            const size_t hit = src.find(target, cursor);
            if (hit == std::string_view::npos)
                break;
            outPatched.append(src.substr(cursor, hit - cursor));
            outPatched.append(repl);
            cursor = hit + target.size();
            replacedAny = true;
        }
        if (!replacedAny)
            return false;
        outPatched.append(src.substr(cursor));
        return true;
    }
}
