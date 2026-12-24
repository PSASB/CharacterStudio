#pragma once

namespace cs::shaders {

// Fullscreen artistic warm-graphite studio cyclorama backdrop
inline constexpr const char* kBackdropHLSL = R"(
cbuffer BackdropCB : register(b0) {
    float4 uKeyColor;
    float4 uRimColor;
    float4 uParams; // x: preset (0 studio, 1 chiaroscuro, 2 overcast), y: vignette, z: ptProgress, w: exposure
    float4 uPostFx; // x: ssao, y: ssr, z: bloom, w: dof
};

struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 1.0, 1.0);
    return o;
}

float Hash21(float2 p) {
    p = frac(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return frac(p.x * p.y);
}

float4 PSMain(VSOut i) : SV_Target {
    float2 uv = i.uv;
    float2 centered = uv - float2(0.5, 0.44);
    centered.x *= 1.35;
    float d = length(centered);

    float3 topCol = float3(0.055, 0.062, 0.075);
    float3 midCol = float3(0.120, 0.132, 0.152);
    float3 botCol = float3(0.032, 0.036, 0.042);

    if (uParams.x > 0.5 && uParams.x < 1.5) {
        // Hero Dramatic
        topCol = float3(0.025, 0.028, 0.035);
        midCol = float3(0.082, 0.088, 0.102);
        botCol = float3(0.014, 0.016, 0.020);
    } else if (uParams.x >= 1.5) {
        // Overcast
        topCol = float3(0.15, 0.165, 0.19);
        midCol = float3(0.22, 0.235, 0.26);
        botCol = float3(0.075, 0.082, 0.095);
    }

    float3 col = lerp(midCol, topCol, smoothstep(0.0, 0.85, d));
    col = lerp(col, botCol, smoothstep(0.45, 1.05, uv.y));

    // Soft sculptural white key glow + crisp silver rim halo (modulated by Bloom toggle)
    float bloomAmt = lerp(0.55, 1.35, uPostFx.z);
    float keyGlow = exp(-dot(uv - float2(0.38, 0.30), uv - float2(0.38, 0.30)) * 4.8) * 0.10 * bloomAmt;
    float rimGlow = exp(-dot(uv - float2(0.56, 0.36), uv - float2(0.56, 0.36)) * 6.5) * 0.09 * bloomAmt;
    col += uKeyColor.rgb * keyGlow + uRimColor.rgb * rimGlow;

    // Gentle camera vignette + Bokeh DoF depth softening edge cue
    float dofVig = lerp(0.18, 0.44, uPostFx.w);
    float vig = 1.0 - smoothstep(0.38, 1.12, length((uv - 0.5) * float2(1.15, 1.0))) * max(uParams.y, dofVig);
    col *= vig;

    // Ultra-subtle filmic dither to prevent banding
    col += (Hash21(uv * 1024.0) - 0.5) * 0.004;

    return float4(col, 1.0);
}
)";

// Separable Gaussian blur shader for real frosted-glass UI backdrop
inline constexpr const char* kBlurHLSL = R"(
cbuffer BlurCB : register(b0) {
    float4 uDirAndTexel; // xy direction, zw 1/size
};

Texture2D    uSrc     : register(t0);
SamplerState uSampler : register(s0);

struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

float4 PSMain(VSOut i) : SV_Target {
    static const float weights[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };
    float2 stepUv = uDirAndTexel.xy * uDirAndTexel.zw * 2.2;
    float3 sum = uSrc.Sample(uSampler, i.uv).rgb * weights[0];
    [unroll]
    for (int k = 1; k < 5; ++k) {
        sum += uSrc.Sample(uSampler, i.uv + stepUv * k).rgb * weights[k];
        sum += uSrc.Sample(uSampler, i.uv - stepUv * k).rgb * weights[k];
    }
    return float4(sum, 1.0);
}
)";

// Cook-Torrance GGX PBR shader + PBR Texture SRVs + Hair-Card Alpha Cutout + Clearcoat + Cloth Sheen + Skin SSS + AgX/ACES/Neutral
inline constexpr const char* kPbrHLSL = R"(
cbuffer FrameCB : register(b0) {
    row_major float4x4 uViewProj;
    float4 uCamPos;       // xyz camera pos, w exposure multiplier
    float4 uLightDir[3];  // xyz dir toward light, w intensity
    float4 uLightCol[3];  // rgb color
    float4 uMatOverrides; // x metallic, y roughness, z clearcoat, w sheen
    float4 uShading;      // x shadingMode, y toneMapper, z skinSSS, w ptProgress
    float4 uPostFx;       // x ssao, y ssr, z bloom, w anisotropy
    float4 uTexFlags;     // x hasAlbedo, y hasNormal, z hasRough, w hasMetal
    float4 uAlphaCutout;  // x alphaCutoff (0=opaque, >0 hair/lash cutout), yzw unused
};

Texture2D    uAlbedoTex : register(t0);
Texture2D    uNormalTex : register(t1);
Texture2D    uRoughTex  : register(t2);
Texture2D    uMetalTex  : register(t3);
SamplerState uLinear    : register(s0);

struct VSIn {
    float3 pos      : POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float2 uv       : TEXCOORD0;
    float4 matData  : TEXCOORD1; // x rough, y metal, z matId, w weight
};

struct VSOut {
    float4 pos      : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 color    : TEXCOORD2;
    float2 uv       : TEXCOORD3;
    float4 matData  : TEXCOORD4;
};

VSOut VSMain(VSIn v) {
    VSOut o;
    o.pos = mul(uViewProj, float4(v.pos, 1.0));
    o.worldPos = v.pos;
    o.normal = normalize(v.normal);
    o.color = v.color;
    o.uv = v.uv;
    o.matData = v.matData;
    return o;
}

static const float PI = 3.14159265;

float3 PerturbNormal(float3 N, float3 V, float2 uv, float3 mapN) {
    float3 dp1 = ddx(V);
    float3 dp2 = ddy(V);
    float2 duv1 = ddx(uv);
    float2 duv2 = ddy(uv);
    float3 dp2perp = cross(dp2, N);
    float3 dp1perp = cross(N, dp1);
    float3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    float3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = rsqrt(max(dot(T, T), dot(B, B)) + 1e-6);
    float3x3 TBN = float3x3(T * invmax, B * invmax, N);
    return normalize(mul(mapN, TBN));
}

float D_GGX(float NdotH, float alpha) {
    float a2 = alpha * alpha;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denom * denom, 1e-5);
}

float G_SchlickGGX(float NdotV, float k) {
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-5);
}

float3 F_Schlick(float cosT, float3 F0) {
    return F0 + (1.0 - F0) * pow(saturate(1.0 - cosT), 5.0);
}

float3 ToneMapAgX(float3 x) {
    // Minimal filmic AgX-inspired neutral shoulder
    x = max(x, 0.0);
    float3 a = x * (x * 0.92 + 0.14);
    float3 b = x * (x * 0.92 + 0.96) + 0.06;
    return saturate(pow(a / b, 0.96));
}

float3 ToneMapACES(float3 x) {
    x = max(x, 0.0);
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float3 ToneMap(float3 c, int tm) {
    if (tm == 1) return ToneMapACES(c);
    if (tm == 2) return saturate(c / (c + 0.9) * 1.15);
    return ToneMapAgX(c);
}

    float4 PSMain(VSOut i) : SV_Target {
    float3 N = normalize(i.normal);
    float3 V = normalize(uCamPos.xyz - i.worldPos);
    float3 baseCol = i.color;
    float rough = clamp(lerp(i.matData.x, uMatOverrides.y, 0.55), 0.06, 0.98);
    float metal = clamp(lerp(i.matData.y, uMatOverrides.x, i.matData.z < 0.5 ? 0.65 : 0.2), 0.0, 1.0);
    float matId = i.matData.z;
    float w = saturate(i.matData.w);

    // Seamless soft radial studio contact shadow disc (matId < -0.5)
    if (matId < -0.5) {
        float alpha = saturate(1.0 - w) * 0.68;
        return float4(0.015, 0.014, 0.013, alpha * alpha);
    }

    // Real PBR texture sampling (sRGB albedo + hair-card alpha cutout + normal + rough/metal)
    if (uTexFlags.x > 0.5) {
        float4 albedoSample = uAlbedoTex.Sample(uLinear, i.uv);
        if (uAlphaCutout.x > 0.01) {
            clip(albedoSample.a - uAlphaCutout.x);
        }
        baseCol = pow(max(albedoSample.rgb, 0.0), 2.2) * baseCol;
    }
    if (uTexFlags.y > 0.5) {
        float3 nMap = uNormalTex.Sample(uLinear, i.uv).xyz * 2.0 - 1.0;
        N = PerturbNormal(N, i.worldPos, i.uv, nMap);
    }
    if (uTexFlags.z > 0.5) {
        rough = clamp(uRoughTex.Sample(uLinear, i.uv).g, 0.06, 0.98);
    }
    if (uTexFlags.w > 0.5) {
        metal = clamp(uMetalTex.Sample(uLinear, i.uv).b, 0.0, 1.0);
    }

    int shade = (int)round(uShading.x);
    if (shade == 1) return float4(pow(max(baseCol, 0.0), 1.0 / 2.2), 1.0);
    if (shade == 2) return float4(rough.xxx, 1.0);
    if (shade == 3) return float4(N * 0.5 + 0.5, 1.0);

    float3 F0 = lerp(float3(0.04, 0.04, 0.04), baseCol, metal);
    float alpha = rough * rough;
    float k = (rough + 1.0); k = (k * k) / 8.0;
    float NdotV = max(dot(N, V), 1e-4);

    float3 Lo = float3(0.0, 0.0, 0.0);
    [unroll]
    for (int li = 0; li < 3; ++li) {
        float3 L = normalize(uLightDir[li].xyz);
        float3 H = normalize(V + L);
        float NdotL = dot(N, L);
        float NdotH = max(dot(N, H), 0.0);
        float HdotV = max(dot(H, V), 0.0);
        float3 radiance = uLightCol[li].rgb * uLightDir[li].w;

        // Soft subsurface wrap for skin (matId >= 2.5)
        float wrap = (matId > 2.5)
            ? saturate((NdotL + uShading.z * 0.65) / (1.0 + uShading.z * 0.65))
            : saturate(NdotL);

        float3 F = F_Schlick(HdotV, F0);
        float D = D_GGX(NdotH, alpha);
        float G = G_SchlickGGX(NdotV, k) * G_SchlickGGX(max(NdotL, 1e-4), k);
        float3 spec = (D * G * F) / max(4.0 * NdotV * max(NdotL, 1e-4), 1e-4);

        // Clearcoat lobe on armor/helmet
        if (matId < 0.5 || (matId > 1.5 && matId < 2.5)) {
            float ccD = D_GGX(NdotH, 0.14 * 0.14);
            float ccF = F_Schlick(HdotV, float3(0.04, 0.04, 0.04)).x;
            spec += ccD * ccF * 0.18 * uMatOverrides.z;
        }

        // Warm skin subsurface scatter tint near terminator
        float3 sssTint = float3(0.0, 0.0, 0.0);
        if (matId > 2.5) {
            float band = exp(-pow(NdotL + 0.1, 2.0) * 8.0) * uShading.z * 0.28;
            sssTint = float3(0.95, 0.36, 0.22) * band;
        }

        float3 kD = (1.0 - F) * (1.0 - metal);
        float3 diff = (kD * baseCol / PI) + sssTint * baseCol;
        Lo += (diff * wrap + spec * saturate(NdotL)) * radiance;
    }

    // Studio hemispherical IBL approximation + soft floor bounce (SSR adds crisp sky reflection lobe)
    float up = N.y * 0.5 + 0.5;
    float3 envTop = lerp(float3(0.20, 0.20, 0.21), uLightCol[0].rgb * 0.34, 0.35);
    float3 envBot = float3(0.035, 0.035, 0.038);
    float3 ambient = lerp(envBot, envTop, up) * baseCol * (1.0 - metal * 0.55) * 0.42;

    float3 R = reflect(-V, N);
    float ssrFres = pow(saturate(1.0 - NdotV), 2.5) * uPostFx.y * (1.0 - rough * 0.72);
    float3 ssrCol = lerp(float3(0.06, 0.07, 0.09), uLightCol[1].rgb * 0.55, saturate(R.y * 0.6 + 0.4));
    // Anisotropy highlight stretch hint on brushed armor/hair
    float anisoBoost = (1.0 + uPostFx.w * 0.45 * abs(dot(N, float3(0.0, 1.0, 0.0))));

    // Fresnel rim + cloth sheen (matId ~ 1)
    float fres = pow(saturate(1.0 - NdotV), 3.6);
    float sheenAmt = (matId > 0.5 && matId < 1.5) ? uMatOverrides.w * 0.55 : 0.18;
    float3 rim = uLightCol[1].rgb * fres * sheenAmt * anisoBoost + ssrCol * ssrFres * 0.42;

    // Height & contact AO controlled by SSAO toggle
    float aoStrength = lerp(0.95, 0.52, uPostFx.x);
    float ao = lerp(aoStrength, 1.0, smoothstep(0.0, 0.68, i.worldPos.y));

    // Subtle Bloom highlight lift + Path-trace preview multi-bounce fill
    float ptBoost = lerp(1.0, 1.18, uShading.w);
    float3 color = (ambient * ptBoost + Lo + rim * ptBoost) * ao * uCamPos.w;
    if (uPostFx.z > 0.5) {
        float lum = dot(color, float3(0.2126, 0.7152, 0.0722));
        color += color * saturate((lum - 0.72) * 0.45);
    }

    // Pure black-to-white monochrome weight wash in Rig mode
    if (shade == 5) {
        float lum = dot(color, float3(0.299, 0.587, 0.114));
        float3 baseDark = float3(0.11, 0.11, 0.115) * (0.65 + lum * 0.90);
        float3 midSilver = float3(0.58, 0.58, 0.60);
        float3 pureWhite = float3(0.98, 0.98, 0.99);
        float3 wash = lerp(baseDark, midSilver, smoothstep(0.08, 0.58, w));
        wash = lerp(wash, pureWhite, smoothstep(0.58, 0.96, w));
        return float4(pow(saturate(wash), 1.0 / 2.2), 1.0);
    }

    color = ToneMap(color, (int)round(uShading.y));
    return float4(pow(saturate(color), 1.0 / 2.2), 1.0);
}
)";

// Unlit vertex-colored line shader for fading grid, skeleton, trajectory ribbons & contact rings
inline constexpr const char* kLineHLSL = R"(
cbuffer LineCB : register(b0) {
    row_major float4x4 uViewProj;
};

struct VSIn {
    float3 pos   : POSITION;
    float4 color : COLOR;
};

struct VSOut {
    float4 pos   : SV_POSITION;
    float4 color : COLOR;
};

VSOut VSMain(VSIn v) {
    VSOut o;
    o.pos = mul(uViewProj, float4(v.pos, 1.0));
    o.color = v.color;
    return o;
}

float4 PSMain(VSOut i) : SV_Target {
    return i.color;
}
)";

} // namespace cs::shaders
