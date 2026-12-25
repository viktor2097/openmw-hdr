#version 450

layout(set = 0, binding = 0) uniform sampler2D uSceneTex;
layout(set = 0, binding = 1) uniform sampler2D uUiTex;

layout(push_constant) uniform PushConstants {
    float fallbackUiNits;
    float fallbackSdrNits;
    uint  sceneIsLinearHdr;
    uint  hasUiOverlay;
    uint  outMode; // 0 = scRGB FP16, 1 = HDR10 PQ BT.2020, 2 = SDR
    float scenePaperWhiteNits; // uPaperWhiteNits of true_hdr.omwfx, used by the SDR output only
} pc;

layout(location = 0) in vec2 inUv;
layout(location = 0) out vec4 outColor;

// Display transfer shared by the scene and the UI: pure gamma 2.2 or piecewise sRGB. Sign-preserving and
// continued past 1.0, so an HDR scene survives the round trip through display-encoded space.
vec3 decodeDisplay(vec3 v, bool gamma22)
{
    vec3 a = abs(v);
    vec3 lin = gamma22
        ? pow(a, vec3(2.2))
        : mix(a / 12.92, pow((a + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), a));
    return sign(v) * lin;
}

vec3 encodeDisplay(vec3 v, bool gamma22)
{
    vec3 a = abs(v);
    vec3 enc = gamma22
        ? pow(a, vec3(1.0 / 2.2))
        : mix(a * 12.92, 1.055 * pow(a, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), a));
    return sign(v) * enc;
}

// Replaces NaN with 0 and bounds everything else to +-10,000 nits, which also catches infinities. Finite colours
// inside that range, including negative scRGB components, pass through unchanged.
vec3 sanitizeScRgb(vec3 v)
{
    bvec3 isNan = greaterThan(floatBitsToUint(v) & uvec3(0x7FFFFFFFu), uvec3(0x7F800000u));
    return mix(clamp(v, -125.0, 125.0), vec3(0.0), isNan);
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

// Highlight roll-off for showing the HDR scene on an SDR swapchain: identity up to 0.85, asymptotic to 1.0,
// applied to the largest channel so RGB ratios are kept.
vec3 sdrSoftRolloff(vec3 lin)
{
    vec3 c = max(lin, vec3(0.0));
    float peak = max(c.r, max(c.g, c.b));
    const float shoulder = 0.85;
    if (peak <= shoulder)
        return c;
    float excess = peak - shoulder;
    float compressed = shoulder + (1.0 - shoulder) * (excess / (excess + (1.0 - shoulder)));
    return c * (compressed / peak);
}

void main()
{
    vec4 rawScene = texture(uSceneTex, inUv);

    // Scene and UI in linear light. HDR outputs: scRGB units (1.0 = 80 nits). SDR output: 1.0 = SDR white.
    vec3 scene;
    float uiWhite = pc.fallbackUiNits / 80.0;
    bool gamma22 = true;

    if (pc.sceneIsLinearHdr != 0u)
    {
        scene = sanitizeScRgb(rawScene.rgb);
        // true_hdr.omwfx alpha: magnitude = UI brightness in nits, sign = decode (negative: piecewise sRGB).
        float uiNits = abs(rawScene.a);
        if (uiNits >= 10.0 && uiNits <= 2000.0)
        {
            uiWhite = uiNits / 80.0;
            gamma22 = rawScene.a > 0.0;
        }
        if (pc.outMode == 2u)
            scene = sdrSoftRolloff(scene / (pc.scenePaperWhiteNits / 80.0));
    }
    else
    {
        // true_hdr.omwfx is not running (menus, loading screens): the frame is plain SDR.
        scene = decodeDisplay(clamp(rawScene.rgb, 0.0, 1.0), gamma22);
        if (pc.outMode != 2u)
            scene *= pc.fallbackSdrNits / 80.0;
    }
    if (pc.outMode == 2u)
        uiWhite = 1.0;

    if (pc.hasUiOverlay != 0u)
    {
        // The overlay holds MyGUI as OpenMW blended it: premultiplied, display-encoded. Blend it over the scene
        // in the same encoded space, with UI white as 1.0, so translucent panels cover what they do in SDR.
        vec4 ui = texture(uUiTex, inUv);
        if (ui.a > 0.0 || max(ui.r, max(ui.g, ui.b)) > 0.0)
        {
            vec3 sceneEncoded = encodeDisplay(scene / uiWhite, gamma22);
            vec3 blended = ui.rgb + sceneEncoded * (1.0 - clamp(ui.a, 0.0, 1.0));
            scene = decodeDisplay(blended, gamma22) * uiWhite;
        }
    }

    if (pc.outMode == 1u)
    {
        vec3 rec2020 = max(rec709ToRec2020(scene), vec3(0.0));
        outColor = vec4(linearToPq(rec2020 / 125.0), 1.0);
    }
    else if (pc.outMode == 2u)
    {
        outColor = vec4(encodeDisplay(clamp(scene, 0.0, 1.0), gamma22), 1.0);
    }
    else
    {
        outColor = vec4(scene, 1.0);
    }
}
