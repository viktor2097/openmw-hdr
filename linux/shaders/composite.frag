#version 450

layout(set = 0, binding = 0) uniform sampler2D uSceneTex;
layout(set = 0, binding = 1) uniform sampler2D uUiTex;

layout(push_constant) uniform PushConstants {
    float fallbackUiNits;
    float fallbackSdrNits;
    uint  sceneIsLinearHdr;
    uint  hasUiOverlay;
    uint  outMode; // 0 = scRGB FP16, 1 = HDR10 PQ BT.2020, 2 = SDR sRGB
} pc;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

vec3 srgbToLinear(vec3 s)
{
    vec3 c = max(s, vec3(0.0));
    vec3 lo = c / 12.92;
    vec3 hi = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(lo, hi, step(vec3(0.04045), c));
}

vec3 linearToSrgb(vec3 lin)
{
    vec3 c = clamp(lin, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(lo, hi, step(vec3(0.0031308), c));
}

vec3 rec709ToRec2020(vec3 c)
{
    return vec3(
        dot(c, vec3(0.6274039, 0.3292830, 0.0433131)),
        dot(c, vec3(0.0690973, 0.9195404, 0.0113623)),
        dot(c, vec3(0.0163914, 0.0880133, 0.8955953))
    );
}

vec3 linearToPq(vec3 y)
{
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;
    vec3 ym1 = pow(clamp(y, 0.0, 1.0), vec3(m1));
    return pow((c1 + c2 * ym1) / (1.0 + c3 * ym1), vec3(m2));
}

// Smooth luminance-preserving highlight roll-off for HDR->SDR fallback.
vec3 sdrSoftRolloff(vec3 lin)
{
    vec3 c = max(lin, vec3(0.0));
    float peak = max(c.r, max(c.g, c.b));
    const float shoulder = 0.85;
    if (peak <= shoulder)
        return c;
    float excess = peak - shoulder;
    float compressed = shoulder + (1.0 - shoulder) * (excess / (excess + (1.0 - shoulder)));
    return c * (compressed / max(peak, 1e-6));
}

void main()
{
    vec4 rawScene = texture(uSceneTex, inUv);
    vec3 sceneScRgb = (pc.sceneIsLinearHdr != 0u)
        ? rawScene.rgb
        : srgbToLinear(rawScene.rgb) * (pc.fallbackSdrNits / 80.0);

    // Read live F2 UI brightness (nits) packed in scene alpha by true_hdr.omwfx.
    float uiNits = (pc.sceneIsLinearHdr != 0u && rawScene.a >= 10.0 && rawScene.a <= 2000.0)
        ? rawScene.a
        : pc.fallbackUiNits;

    vec3 finalScRgb = sceneScRgb;
    if (pc.hasUiOverlay != 0u)
    {
        vec4 ui = texture(uUiTex, inUv);
        float a = clamp(ui.a, 0.0, 1.0);
        if (a > 0.001)
        {
            vec3 uiStraight = clamp(ui.rgb / a, 0.0, 1.0);
            vec3 uiLinear = srgbToLinear(uiStraight) * (uiNits / 80.0);
            finalScRgb = finalScRgb * (1.0 - a) + uiLinear * a;
        }
        else if (max(ui.r, max(ui.g, ui.b)) > 0.001)
        {
            // Additive-only UI elements with zero alpha
            finalScRgb += srgbToLinear(clamp(ui.rgb, 0.0, 1.0)) * (uiNits / 80.0);
        }
    }

    if (pc.outMode == 1u)
    {
        vec3 rec2020 = max(rec709ToRec2020(finalScRgb), vec3(0.0));
        outColor = vec4(linearToPq(rec2020 / 125.0), 1.0);
    }
    else if (pc.outMode == 2u)
    {
        // SDR fallback: keep pure SDR white exact (ffffff), soft roll-off only for linear HDR peaks.
        if (pc.sceneIsLinearHdr != 0u)
        {
            vec3 norm = finalScRgb / (203.0 / 80.0);
            outColor = vec4(linearToSrgb(sdrSoftRolloff(norm)), 1.0);
        }
        else
        {
            vec3 norm = finalScRgb / max(pc.fallbackSdrNits / 80.0, 1e-4);
            outColor = vec4(linearToSrgb(norm), 1.0);
        }
    }
    else
    {
        outColor = vec4(finalScRgb, 1.0);
    }
}
