#pragma once

// Shader-source helpers shared by the Windows ReShade add-on and the Linux LD_PRELOAD library.
// Header-only and standard-library-only so both builds can include it.

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#define OMW_HDR_VERSION "1.6.2"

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

        // OpenMW 0.49 - 0.51 (and shader packs like Rafael's PBR using .rgb): uniform float emissiveMult.
        {
            constexpr std::string_view kDecl = "uniform float emissiveMult;";
            constexpr std::string_view kTargetXyz = "getEmissionColor().xyz * emissiveMult";
            constexpr std::string_view kTargetRgb = "getEmissionColor().rgb * emissiveMult";
            const size_t declPos = src.find(kDecl);
            if (declPos != std::string_view::npos)
            {
                const size_t afterDecl = declPos + kDecl.size();
                if (src.find(kTargetXyz, afterDecl) != std::string_view::npos ||
                    src.find(kTargetRgb, afterDecl) != std::string_view::npos)
                {
                    constexpr std::string_view kDeclRepl =
                        "uniform float emissiveMult;\nuniform float omwHdrEmissiveBoost;";
                    constexpr std::string_view kTargetRepl =
                        "(getEmissionColor().xyz * emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(getEmissionColor().r, max(getEmissionColor().g, getEmissionColor().b)))))";

                    outPatched.clear();
                    outPatched.reserve(src.size() + 320);
                    outPatched.append(src.substr(0, declPos));
                    outPatched.append(kDeclRepl);

                    size_t cursor = afterDecl;
                    while (true)
                    {
                        const size_t hitXyz = src.find(kTargetXyz, cursor);
                        const size_t hitRgb = src.find(kTargetRgb, cursor);
                        const size_t hit = (hitXyz < hitRgb) ? hitXyz : hitRgb;
                        if (hit == std::string_view::npos)
                            break;
                        const size_t hitLen = (hit == hitXyz) ? kTargetXyz.size() : kTargetRgb.size();
                        outPatched.append(src.substr(cursor, hit - cursor));
                        outPatched.append(kTargetRepl);
                        cursor = hit + hitLen;
                    }
                    outPatched.append(src.substr(cursor));
                    return true;
                }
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

    // Rewrites OpenMW's stock sky.frag paintAtmosphereNight so bright pinpoint star texels scale cleanly
    // into HDR via omwHdrStarGain, leaving dark night sky, nebulae, and moons untouched (1.0x).
    // Pinned by whitespace-stripped FNV-1a hash so custom sky shaders or changed versions are left alone.
    inline bool PatchNightSkyShaderSource(std::string_view src, std::string& outPatched)
    {
        if (src.find("omwHdrStarGain") != std::string_view::npos)
            return false;
        if (src.find("PASS_ATMOSPHERE_NIGHT") == std::string_view::npos)
            return false;

        constexpr std::string_view kSig = "void paintAtmosphereNight(inout vec4 color)";
        const size_t pos = src.find(kSig);
        if (pos == std::string_view::npos)
            return false;
        const size_t open = src.find_first_not_of(" \t\r\n", pos + kSig.size());
        if (open == std::string_view::npos || src[open] != '{')
            return false;

        int depth = 0;
        size_t end = std::string_view::npos;
        for (size_t i = open; i < src.size(); ++i)
        {
            if (src[i] == '{')
                ++depth;
            else if (src[i] == '}' && --depth == 0)
            {
                end = i + 1;
                break;
            }
        }
        if (end == std::string_view::npos)
            return false;

        uint64_t h = 0xcbf29ce484222325ull;
        for (const char c : src.substr(pos, end - pos))
        {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                continue;
            h ^= static_cast<unsigned char>(c);
            h *= 0x100000001b3ull;
        }
        if (h != 0x91bcb24d0b4555f0ull)
            return false;

        constexpr std::string_view kRepl =
            "uniform float omwHdrStarGain;\n\n"
            "void paintAtmosphereNight(inout vec4 color)\n"
            "{\n"
            "    color = texture2D(diffuseMap, diffuseMapUV);\n"
            "    color.a *= passColor.a * opacity;\n"
            "    float omwHdrStarPeak = max(color.r, max(color.g, color.b));\n"
            "    color.rgb *= 1.0 + max(omwHdrStarGain, 0.0) * smoothstep(0.55, 0.95, omwHdrStarPeak);\n"
            "}";

        outPatched.clear();
        outPatched.reserve(src.size() + 256);
        outPatched.append(src.substr(0, pos));
        outPatched.append(kRepl);
        outPatched.append(src.substr(end));
        return true;
    }

    // -------------------------------------------------------------------------
    // Third-party post-process shader compatibility (FP16 HDR safety)
    // Exact single-line fixes for popular packs authored for 8-bit SDR targets.
    // Every replacement is SDR-neutral on [0, 1] and gated by a shader-unique
    // marker so unrelated shaders are never touched.
    // -------------------------------------------------------------------------
    inline bool PatchThirdPartyPostShaderSource(
        std::string_view src, std::string& outPatched, const char** outTag = nullptr)
    {
        struct Rule
        {
            const char* tag;
            std::string_view marker;
            std::string_view find;
            std::string_view repl;
        };

        static constexpr Rule kRules[] = {
            // Rafael's Shader Pack (v2.3) - HBAO: clamp MultiBounce albedo, Blitz fade, and AoIntensity > 1
            { "Rafael HBAO", "visibilityMultiBounce",
              "2.0404 * scene.rgb - float3(0.3324)",
              "2.0404 * clamp(scene.rgb, float3(0.0), float3(1.0)) - float3(0.3324)" },
            { "Rafael HBAO", "visibilityMultiBounce",
              "-4.7951 * scene.rgb + float3(0.6417)",
              "-4.7951 * clamp(scene.rgb, float3(0.0), float3(1.0)) + float3(0.6417)" },
            { "Rafael HBAO", "visibilityMultiBounce",
              "2.7552 * scene.rgb + float3(0.6903)",
              "2.7552 * clamp(scene.rgb, float3(0.0), float3(1.0)) + float3(0.6903)" },
            { "Rafael HBAO", "visibilityMultiBounce",
              "float f = pow((1 - (min(1,max(0, lum - threshold + width))) / (2 * width)), sigma);",
              "float f = pow(clamp(1.0 - max(0.0, lum - threshold + width) / (2.0 * width), 0.0, 1.0), sigma);" },
            { "Rafael HBAO", "visibilityMultiBounce",
              "result.rgb = scene.rgb * (float3(1.0f) - final * invfogcov);",
              "result.rgb = scene.rgb * max(float3(0.0f), float3(1.0f) - final * invfogcov);" },

            // Rafael's Shader Pack (v2.3) - godrays: remove [0, 1] upper clamp on scene colour
            { "Rafael godrays", "sunrayocclude",
              "col.rgb = clamp(ray.rgb * ray.a + col.rgb, 0.0, 1.0);",
              "col.rgb = max(ray.rgb * ray.a + col.rgb, vec3(0.0));" },

            // Rafael's Shader Pack (v2.3) - SMAA: guard pow() against negative inputs and FP16 Inf overflow
            { "Rafael SMAA", "SMAA_MAX_SEARCH_STEPS",
              "return pow(c, float4(2.2f));",
              "return pow(clamp(c, float4(0.0f), float4(150.0f)), float4(2.2f));" },
            { "Rafael SMAA", "SMAA_MAX_SEARCH_STEPS",
              "return pow(c, float4(0.45454545454545f));",
              "return pow(max(c, float4(0.0f)), float4(0.45454545454545f));" },

            // Rafael's Shader Pack (v2.3) - VAIO: guard twilight sky fade and signed dither against negatives
            { "Rafael VAIO", "SkyAdjustmentEnabled",
              "outputColor.rgb = lerp(outputColor.rgb, skyColor, skyColFade * (1.0f - length(outputColor.rgb)));",
              "outputColor.rgb = lerp(outputColor.rgb, skyColor, skyColFade * max(0.0f, 1.0f - length(outputColor.rgb)));" },
            { "Rafael VAIO", "SkyAdjustmentEnabled",
              "outputColor.rgb += lightsColor + noise;",
              "outputColor.rgb = max(outputColor.rgb + lightsColor + noise, float3(0.0f));" },

            // Rafael's Shader Pack (v2.3) - DIVE: unclamp underwater HDR and guard sqrt/dither against negatives
            { "Rafael DIVE", "PhytoplanktonEnabled",
              "sqrt(dot(c.rgb, float3(0.2126f, 0.7152f, 0.0722f)) * sqrt(causticDepth)) * causticsRGB * clamp(sunFade * 0.8f + 0.2f, 0.0f, 1.0f);",
              "sqrt(max(0.0f, dot(c.rgb, float3(0.2126f, 0.7152f, 0.0722f))) * sqrt(causticDepth)) * causticsRGB * clamp(sunFade * 0.8f + 0.2f, 0.0f, 1.0f);" },
            { "Rafael DIVE", "PhytoplanktonEnabled",
              "c.rgb = saturate(mix(waterColor, c.rgb, exp(-sigma * d)));",
              "c.rgb = max(mix(waterColor, c.rgb, exp(-sigma * d)), float3(0.0f));" },
            { "Rafael DIVE", "PhytoplanktonEnabled",
              "c.rgb = saturate(c.rgb + float3(0.01, 0.04, 0.0) * 0.5f * phytoplankton * sunFade);",
              "c.rgb = max(c.rgb + float3(0.01, 0.04, 0.0) * 0.5f * phytoplankton * sunFade, float3(0.0f));" },
            { "Rafael DIVE", "PhytoplanktonEnabled",
              "omw_FragColor = float4(c.rgb + noise, c.a);",
              "omw_FragColor = float4(max(c.rgb + noise, float3(0.0f)), c.a);" },
        };

        bool modified = false;
        const char* matchedTag = nullptr;
        for (const Rule& r : kRules)
        {
            const std::string_view cur = modified ? std::string_view(outPatched) : src;
            if (cur.find(r.marker) == std::string_view::npos)
                continue;
            const size_t pos = cur.find(r.find);
            if (pos == std::string_view::npos)
                continue;
            if (!modified)
            {
                outPatched.assign(src);
                modified = true;
            }
            outPatched.replace(pos, r.find.size(), r.repl);
            matchedTag = r.tag;
        }
        if (modified && outTag)
            *outTag = matchedTag;
        return modified;
    }
}
