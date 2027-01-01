#pragma once

namespace vw::shaders {

static const char* FULLSCREEN_VS = R"(#version 450 core
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUV = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)";

// Raymarched 3D Volumetric Nebula + Crisp Starfield + Analytical Planet & Shadow-Casting Rings
static const char* NEBULA_FS = R"(#version 450 core
in vec2 vUV;
out vec4 FragColor;

uniform mat4 uInvViewProj;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uNebulaPrimary;
uniform vec3 uNebulaSecondary;
uniform vec3 uNebulaAccent;
uniform vec3 uPlanetDir;
uniform float uPlanetAngularRadius;
uniform vec3 uPlanetColorA;
uniform vec3 uPlanetColorB;
uniform vec3 uPlanetAtmoColor;
uniform int uPlanetHasRings;
uniform int uRaySteps;
uniform float uTime;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

vec3 hash33(vec3 p3) {
    p3 = fract(p3 * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yxz + 33.33);
    return fract((p3.xxy + p3.yxx) * p3.zyx);
}

float noise3(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash31(i + vec3(0,0,0));
    float n100 = hash31(i + vec3(1,0,0));
    float n010 = hash31(i + vec3(0,1,0));
    float n110 = hash31(i + vec3(1,1,0));
    float n001 = hash31(i + vec3(0,0,1));
    float n101 = hash31(i + vec3(1,0,1));
    float n011 = hash31(i + vec3(0,1,1));
    float n111 = hash31(i + vec3(1,1,1));
    return mix(
        mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
        mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y),
        f.z
    );
}

float fbm(vec3 p) {
    float v = 0.0;
    float a = 0.5;
    mat3 rot = mat3(
         0.80,  0.60,  0.00,
        -0.60,  0.80,  0.00,
         0.00,  0.00,  1.00
    );
    for (int i = 0; i < 4; ++i) {
        v += a * noise3(p);
        p = rot * p * 2.07 + vec3(1.7, 9.2, 4.1);
        a *= 0.5;
    }
    return v;
}

vec3 starLayer(vec3 dir, float scale, float density, float brightness) {
    vec3 p = dir * scale;
    vec3 cell = floor(p);
    vec3 f = fract(p) - 0.5;
    vec3 rnd = hash33(cell);
    vec3 offset = (rnd - 0.5) * 0.72;
    float d = length(f - offset);
    float spark = smoothstep(density, 0.0, d);
    spark = pow(spark, 3.2);
    float temp = fract(rnd.x * 17.3 + rnd.y * 5.7);
    vec3 col = mix(vec3(0.68, 0.82, 1.0), vec3(1.0, 0.96, 0.88), smoothstep(0.0, 0.55, temp));
    col = mix(col, vec3(1.0, 0.68, 0.42), smoothstep(0.65, 1.0, temp));
    float mag = pow(rnd.z, 2.0);
    return col * spark * mag * brightness;
}

void main() {
    vec4 ndc = vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
    vec4 world = uInvViewProj * ndc;
    vec3 dir = normalize(world.xyz / world.w);
    vec3 sunDir = normalize(uSunDir);

    // Rich deep-space cosmic floor
    vec3 col = vec3(0.002, 0.004, 0.010);

    // Subtle tilted galactic plane dust glow
    float galPlane = exp(-abs(dir.y * 0.86 + dir.x * 0.35 - dir.z * 0.28) * 5.8);
    float galDust = fbm(dir * 3.8 + vec3(2.1, -1.4, 3.7));
    col += mix(uNebulaSecondary, uNebulaPrimary, galDust) * galPlane * (0.025 + 0.065 * galDust);

    // 3D Volumetric Nebula Raymarch with Henyey-Greenstein forward scattering
    int steps = max(8, uRaySteps);
    float cosTheta = dot(dir, sunDir);
    float hg = (1.0 - 0.45 * 0.45) / (4.0 * 3.14159265 * pow(max(0.05, 1.0 + 0.45 * 0.45 - 2.0 * 0.45 * cosTheta), 1.5));
    float forwardScatter = 0.55 + clamp(hg * 0.85, 0.0, 0.9);

    float accumTrans = 1.0;
    vec3 nebLight = vec3(0.0);
    float stepSize = 2.6 / float(steps);
    for (int i = 0; i < 48; ++i) {
        if (i >= steps) break;
        float t = 0.65 + (float(i) + 0.5) * stepSize;
        vec3 p = dir * t;
        float n1 = fbm(p * 1.35 + vec3(0.0, uTime * 0.004, 0.0));
        float n2 = fbm(p * 2.65 - vec3(1.9, 3.4, -0.8) + n1 * 0.9);
        // Sculpt dramatic dark rifts against glowing filaments
        float bandMask = exp(-abs(dir.y * 0.78 - dir.z * 0.20 + (n1 - 0.5) * 0.65) * 2.8);
        float density = max(0.0, (n2 - 0.48) * 2.10) * (0.30 + 0.90 * bandMask);
        if (density > 0.004) {
            vec3 tint = mix(uNebulaSecondary, uNebulaPrimary, smoothstep(0.28, 0.72, n1));
            tint = mix(tint, uNebulaAccent, smoothstep(0.55, 0.92, n2) * 0.75);
            float lit = 0.34 + 0.52 * smoothstep(0.2, 0.9, n1) * forwardScatter;
            float alpha = 1.0 - exp(-density * stepSize * 1.35);
            nebLight += accumTrans * tint * lit * alpha * 1.05;
            accumTrans *= (1.0 - alpha * 0.90);
            if (accumTrans < 0.04) break;
        }
    }
    col += nebLight;

    // Multi-layer crisp starfield (dimmed subtly behind thick nebula cores)
    float starVis = 0.35 + 0.65 * accumTrans;
    col += starLayer(dir, 140.0, 0.14, 1.35) * starVis;
    col += starLayer(dir, 240.0, 0.12, 1.05) * starVis;
    col += starLayer(dir, 390.0, 0.11, 0.75) * starVis;

    // Sector sun disc + controlled atmospheric corona (crisp star without blowing out sky)
    float sunDot = max(0.0, cosTheta);
    float sunDisc = smoothstep(0.9991, 0.99968, sunDot);
    float sunHalo = pow(sunDot, 220.0) * 1.8 + pow(sunDot, 36.0) * 0.24 + pow(sunDot, 8.0) * 0.05;
    col += uSunColor * (sunDisc * 4.2 + sunHalo);

    // Analytical Ray-Sphere Planet + Translucent Shadow-Casting Rings
    vec3 pDir = normalize(uPlanetDir);
    float pDist = 10.0;
    float pRad = pDist * sin(clamp(uPlanetAngularRadius, 0.04, 0.48));
    vec3 pCenter = pDir * pDist;

    // Tilted ring plane normal
    vec3 ringNormal = normalize(vec3(0.24, 0.92, -0.30));
    float ringInner = pRad * 1.36;
    float ringOuter = pRad * 2.45;

    // Intersect planet sphere
    float proj = dot(pCenter, dir);
    float cS = dot(pCenter, pCenter) - pRad * pRad;
    float discS = proj * proj - cS;
    float tPlanet = 1e9;
    bool hitPlanet = false;
    if (discS >= 0.0) {
        float tHit = proj - sqrt(discS);
        if (tHit > 0.0) {
            tPlanet = tHit;
            hitPlanet = true;
        }
    }

    // Intersect ring plane
    float tRing = 1e9;
    bool hitRing = false;
    vec3 ringCol = vec3(0.0);
    float ringAlpha = 0.0;
    if (uPlanetHasRings != 0) {
        float denom = dot(dir, ringNormal);
        if (abs(denom) > 1e-4) {
            float tR = dot(pCenter, ringNormal) / denom;
            if (tR > 0.0) {
                vec3 hitP = dir * tR;
                float rDist = length(hitP - pCenter);
                if (rDist > ringInner && rDist < ringOuter) {
                    float u = (rDist - ringInner) / (ringOuter - ringInner);
                    float bands = 0.55 + 0.45 * sin(u * 68.0) * sin(u * 19.0 + 1.2);
                    float cassini = smoothstep(0.03, 0.06, abs(u - 0.62));
                    float edgeFade = smoothstep(0.0, 0.07, u) * smoothstep(1.0, 0.90, u);
                    float dens = clamp(bands * cassini * edgeFade * 0.88, 0.0, 0.92);

                    // Planet shadow cast onto rings
                    vec3 rel = hitP - pCenter;
                    float projSun = dot(rel, sunDir);
                    float shadow = 1.0;
                    if (projSun < 0.0) {
                        vec3 perp = rel - sunDir * projSun;
                        float pd = length(perp);
                        shadow = smoothstep(pRad * 0.96, pRad * 1.05, pd);
                    }
                    vec3 rTint = mix(uPlanetColorA, uPlanetColorB, 0.35 + 0.55 * sin(u * 14.0));
                    ringCol = rTint * (0.04 + 1.25 * shadow) * (0.65 + 0.35 * uSunColor);
                    ringAlpha = dens;
                    tRing = tR;
                    hitRing = (ringAlpha > 0.01);
                }
            }
        }
    }

    // Back side of rings (behind planet)
    if (hitRing && tRing > tPlanet) {
        col = mix(col, ringCol, ringAlpha);
    }

    // Planet surface + atmosphere scattering
    if (hitPlanet) {
        vec3 hitP = dir * tPlanet;
        vec3 N = normalize(hitP - pCenter);
        float ndl = dot(N, sunDir);
        float diffuse = smoothstep(-0.08, 0.85, ndl);
        float warp = fbm(N * 3.8 + vec3(0.0, uTime * 0.002, 0.0));
        float lat = N.y * 8.5 + (warp - 0.5) * 1.65;
        float storm = fbm(N * 8.5 + vec3(warp * 2.2, 0.0, -warp * 1.5));
        float band = 0.5 + 0.5 * sin(lat * 3.14159);
        vec3 surf = mix(uPlanetColorA, uPlanetColorB, clamp(band * 0.72 + storm * 0.38, 0.0, 1.0));
        // Subtle twilight hue at terminator
        float termGlow = exp(-abs(ndl) * 12.0) * smoothstep(-0.2, 0.15, ndl);
        vec3 pLit = surf * (0.015 + diffuse * 1.15 * uSunColor) + uPlanetAtmoColor * termGlow * 0.25;
        // Atmospheric rim glow
        float fres = pow(1.0 - max(0.0, dot(N, -dir)), 3.2);
        pLit += uPlanetAtmoColor * fres * (0.12 + 0.95 * smoothstep(-0.25, 0.65, ndl));
        col = pLit;
    } else {
        // Outer atmospheric halo around planet silhouette
        float closest = max(0.0, proj);
        float dLine = length(dir * closest - pCenter);
        float halo = exp(-max(0.0, dLine - pRad) / (pRad * 0.11));
        float sunSide = smoothstep(-0.4, 0.6, dot(normalize(dir * closest - pCenter), sunDir));
        if (proj > 0.0 && dLine >= pRad * 0.98) {
            col += uPlanetAtmoColor * halo * (0.08 + 0.72 * sunSide);
        }
    }

    // Front side of rings (in front of planet)
    if (hitRing && tRing < tPlanet) {
        col = mix(col, ringCol, ringAlpha);
    }

    FragColor = vec4(max(col, vec3(0.0)), 1.0);
}
)";

// Cook-Torrance PBR Spacecraft & Asteroid Shader with Procedural Hull Paneling & 24 Dynamic Combat Point Lights
static const char* PBR_VS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aColor;
layout(location = 4) in vec4 aMaterial;

uniform mat4 uModel;
uniform mat4 uViewProj;

out vec3 vWorldPos;
out vec3 vLocalPos;
out vec3 vNormal;
out vec3 vColor;
out vec4 vMaterial;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vLocalPos = aPos;
    mat3 normalMat = transpose(inverse(mat3(uModel)));
    vNormal = normalize(normalMat * aNormal);
    vColor = aColor;
    vMaterial = aMaterial;
    gl_Position = uViewProj * wp;
}
)";

static const char* PBR_FS = R"(#version 450 core
in vec3 vWorldPos;
in vec3 vLocalPos;
in vec3 vNormal;
in vec3 vColor;
in vec4 vMaterial;

out vec4 FragColor;

struct PointLight {
    vec4 posRadius;      // xyz = world pos, w = radius
    vec4 colorIntensity; // rgb = linear color, w = intensity
};

layout(std140, binding = 0) uniform LightBlock {
    vec4 uSunDirInt;       // xyz = dir toward sun, w = intensity
    vec4 uSunColor;
    vec4 uAmbSky;
    vec4 uAmbGround;
    vec4 uCamPosNumLights; // xyz = camera pos, w = active point light count
    vec4 uFogColorDens;    // xyz = nebula fog color, w = density
    PointLight uLights[24];
};

uniform vec3 uHitFlash;     // subtle white/red hit flash
uniform vec3 uTeamTint;     // optional accent tint (e.g. Ace Bloodfang)
uniform float uTeamTintAmt;

const float PI = 3.14159265359;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return GeometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           GeometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 evalPBR(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness) {
    vec3 H = normalize(V + L);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 spec = (NDF * G * F) / max(4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0), 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPosNumLights.xyz - vWorldPos);

    float metallic = clamp(vMaterial.x, 0.0, 1.0);
    float roughness = clamp(vMaterial.y, 0.05, 0.98);
    float emissive = max(vMaterial.z, 0.0);
    float panelScale = vMaterial.w;

    vec3 albedo = mix(vColor, uTeamTint, uTeamTintAmt);

    // Procedural hull paneling & micro-weathering (zero external texture dependency!)
    if (panelScale > 0.5) {
        vec2 pCoord = (abs(N.y) > 0.65) ? vLocalPos.xz :
                      (abs(N.x) > 0.65) ? vLocalPos.zy : vLocalPos.xy;
        vec2 cell = floor(pCoord * panelScale * 0.42);
        vec2 f = fract(pCoord * panelScale * 0.42);
        float panelVar = hash21(cell);
        float seamX = smoothstep(0.0, 0.045, f.x) * smoothstep(1.0, 0.955, f.x);
        float seamY = smoothstep(0.0, 0.045, f.y) * smoothstep(1.0, 0.955, f.y);
        float seam = seamX * seamY;
        albedo *= (0.86 + 0.24 * panelVar) * (0.72 + 0.28 * seam);
        roughness = clamp(roughness + (panelVar - 0.5) * 0.14 + (1.0 - seam) * 0.18, 0.06, 0.96);
    }

    vec3 Lo = vec3(0.0);

    // Directional sector star
    vec3 Lsun = normalize(uSunDirInt.xyz);
    vec3 sunRad = uSunColor.rgb * uSunDirInt.w;
    Lo += evalPBR(N, V, Lsun, sunRad, albedo, metallic, roughness);

    // Up to 24 dynamic combat point lights (lasers, explosions, engines!)
    int numLights = int(uCamPosNumLights.w + 0.5);
    for (int i = 0; i < 24; ++i) {
        if (i >= numLights) break;
        vec3 toL = uLights[i].posRadius.xyz - vWorldPos;
        float dist = length(toL);
        float rad = max(uLights[i].posRadius.w, 1.0);
        if (dist < rad) {
            float att = clamp(1.0 - dist / rad, 0.0, 1.0);
            att *= att;
            vec3 L = toL / max(dist, 0.001);
            vec3 lRad = uLights[i].colorIntensity.rgb * uLights[i].colorIntensity.w * att;
            Lo += evalPBR(N, V, L, lRad, albedo, metallic, roughness);
        }
    }

    // Hemisphere nebula ambient + subtle Fresnel silhouette rim light
    float hemi = N.y * 0.5 + 0.5;
    vec3 amb = mix(uAmbGround.rgb, uAmbSky.rgb, hemi) * albedo * (1.0 - metallic * 0.45);
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.4);
    vec3 rimCol = mix(uAmbSky.rgb * 1.8, uSunColor.rgb * 0.9, max(dot(N, Lsun), 0.0)) * rim * 0.42;

    vec3 color = amb + Lo + rimCol + albedo * emissive + uHitFlash;

    // Subtle distance aerial nebula blend for huge capital ships
    float viewDist = length(uCamPosNumLights.xyz - vWorldPos);
    float fog = 1.0 - exp(-viewDist * uFogColorDens.w);
    color = mix(color, uFogColorDens.rgb, clamp(fog, 0.0, 0.35));

    FragColor = vec4(color, 1.0);
}
)";

// Animated Hexagonal Energy Shield Impact Shader
static const char* SHIELD_VS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;

uniform mat4 uModel;
uniform mat4 uViewProj;

out vec3 vLocalDir;
out vec3 vWorldPos;
out vec3 vWorldNormal;

void main() {
    vLocalDir = normalize(aPos);
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vWorldNormal = normalize(transpose(inverse(mat3(uModel))) * aNormal);
    gl_Position = uViewProj * wp;
}
)";

static const char* SHIELD_FS = R"(#version 450 core
in vec3 vLocalDir;
in vec3 vWorldPos;
in vec3 vWorldNormal;

out vec4 FragColor;

uniform vec3 uCamPos;
uniform vec3 uImpactDir;
uniform vec3 uShieldColor;
uniform float uStrength;
uniform float uTime;

float hexDist(vec2 p) {
    p = abs(p);
    return max(dot(p, normalize(vec2(1.0, 1.73205))), p.x);
}

float hexGrid(vec2 uv) {
    vec2 r = vec2(1.0, 1.73205);
    vec2 h = r * 0.5;
    vec2 a = mod(uv, r) - h;
    vec2 b = mod(uv - h, r) - h;
    vec2 gv = (dot(a, a) < dot(b, b)) ? a : b;
    float edge = 0.5 - hexDist(gv);
    return smoothstep(0.06, 0.0, edge);
}

void main() {
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 N = normalize(vWorldNormal);
    float fresnel = pow(1.0 - abs(dot(N, V)), 2.2);

    float impactAlign = max(0.0, dot(normalize(vLocalDir), normalize(uImpactDir)));
    float ripplePhase = (1.0 - uStrength) * 1.4;
    float ripple = exp(-pow((1.0 - impactAlign) - ripplePhase * 0.65, 2.0) * 32.0);
    float hotspot = pow(impactAlign, 3.0);

    vec2 sphUV = vec2(atan(vLocalDir.z, vLocalDir.x) * 3.8, asin(clamp(vLocalDir.y, -1.0, 1.0)) * 6.5);
    float grid = hexGrid(sphUV * 1.65 + vec2(0.0, uTime * 0.25));

    float intensity = (0.16 * fresnel + 0.42 * hotspot + 0.55 * ripple) * (0.28 + 1.15 * grid) * uStrength;
    vec3 col = uShieldColor * intensity * 1.15;
    FragColor = vec4(col, clamp(intensity * 0.85, 0.0, 0.72));
}
)";

// Volumetric HDR Particle / Laser Bolt / Plume / Warp Streak Shader
static const char* FX_VS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in float aMode; // 0=soft glow, 1=laser beam, 2=shockwave ring

uniform mat4 uViewProj;

out vec2 vUV;
out vec4 vColor;
out float vMode;

void main() {
    vUV = aUV;
    vColor = aColor;
    vMode = aMode;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

static const char* FX_FS = R"(#version 450 core
in vec2 vUV;
in vec4 vColor;
in float vMode;

out vec4 FragColor;

void main() {
    vec2 p = vUV * 2.0 - 1.0;
    float alpha = 0.0;
    vec3 col = vColor.rgb;

    if (vMode < 0.5) {
        // Soft radial plasma glow / smoke / spark
        float r = length(p);
        alpha = exp(-r * r * 4.5) * smoothstep(1.0, 0.72, r);
        col = mix(col, vec3(1.0, 0.96, 0.88), smoothstep(0.35, 0.0, r) * 0.35);
    } else if (vMode < 1.5) {
        // Crisp velocity-stretched laser bolt: incandescent white core + saturated halo
        float across = abs(p.y);
        float along = abs(p.x);
        float tipFade = smoothstep(1.0, 0.62, along);
        float core = exp(-across * across * 24.0) * tipFade;
        float halo = exp(-across * across * 4.2) * tipFade;
        col = col * halo * 1.10 + vec3(1.0, 0.99, 0.95) * core * 1.35;
        alpha = clamp(halo * 0.75 + core, 0.0, 1.0);
    } else {
        // Expanding shockwave ring
        float r = length(p);
        float ring = exp(-pow((r - 0.72) * 8.5, 2.0));
        alpha = ring * smoothstep(1.0, 0.85, r);
        col *= 1.25;
    }

    FragColor = vec4(col * clamp(vColor.a, 0.0, 1.2) * alpha, alpha * clamp(vColor.a, 0.0, 1.0));
}
)";

// 3D Cockpit Alert + Glass Sheen Overlay
static const char* CANOPY_VS = R"(#version 450 core
out vec2 vUV;
void main() {
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUV = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* CANOPY_FS = R"(#version 450 core
in vec2 vUV;
out vec4 FragColor;
uniform vec2 uSunScreen;
uniform float uSunVisible;
uniform float uAlertPulse;
uniform float uDamageFlash;
void main() {
    vec2 p = vUV - 0.5;
    float edge = dot(p, p) * 2.2;
    vec3 col = vec3(0.0);
    float alpha = 0.0;

    // Very subtle curved canopy reflection tint
    if (uSunVisible > 0.01) {
        float d = length(vUV - uSunScreen);
        float glare = exp(-d * 6.0) * 0.05 * uSunVisible;
        float streak = exp(-abs(vUV.y - uSunScreen.y) * 24.0) * exp(-d * 3.0) * 0.06 * uSunVisible;
        col += vec3(0.55, 0.82, 1.0) * (glare + streak);
        alpha += (glare + streak) * 0.45;
    }
    // Red cockpit alert vignette when hull critical or incoming missile
    if (uAlertPulse > 0.001) {
        float rEdge = smoothstep(0.18, 0.95, edge) * uAlertPulse;
        col += vec3(1.0, 0.12, 0.06) * rEdge * 0.55;
        alpha = max(alpha, rEdge * 0.42);
    }
    if (uDamageFlash > 0.001) {
        col += vec3(1.0, 0.45, 0.12) * uDamageFlash * (0.22 + 0.45 * edge);
        alpha = max(alpha, uDamageFlash * 0.36);
    }
    FragColor = vec4(col, clamp(alpha, 0.0, 0.60));
}
)";

// HDR Bloom Prefilter with soft threshold knee & spike clamp
static const char* BLOOM_PREFILTER_FS = R"(#version 450 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
uniform float uThreshold;
uniform float uKnee;
void main() {
    vec3 c = min(texture(uTex, vUV).rgb, vec3(4.5));
    float br = max(c.r, max(c.g, c.b));
    float soft = clamp(br - uThreshold + uKnee, 0.0, 2.0 * uKnee);
    soft = soft * soft / max(4.0 * uKnee, 0.0001);
    float contrib = max(soft, br - uThreshold) / max(br, 0.0001);
    FragColor = vec4(c * max(contrib, 0.0), 1.0);
}
)";

// Dual-Kawase 5-tap downsample
static const char* BLOOM_DOWN_FS = R"(#version 450 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uTexelSize;
void main() {
    vec2 hp = uTexelSize * 0.5;
    vec3 sum = texture(uTex, vUV).rgb * 4.0;
    sum += texture(uTex, vUV - hp).rgb;
    sum += texture(uTex, vUV + hp).rgb;
    sum += texture(uTex, vUV + vec2(hp.x, -hp.y)).rgb;
    sum += texture(uTex, vUV + vec2(-hp.x, hp.y)).rgb;
    FragColor = vec4(sum / 8.0, 1.0);
}
)";

// Dual-Kawase tent upsample
static const char* BLOOM_UP_FS = R"(#version 450 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
uniform vec2 uTexelSize;
void main() {
    vec2 h = uTexelSize;
    vec3 sum = vec3(0.0);
    sum += texture(uTex, vUV + vec2(-h.x * 2.0, 0.0)).rgb;
    sum += texture(uTex, vUV + vec2(-h.x,  h.y)).rgb * 2.0;
    sum += texture(uTex, vUV + vec2(0.0,  h.y * 2.0)).rgb;
    sum += texture(uTex, vUV + vec2( h.x,  h.y)).rgb * 2.0;
    sum += texture(uTex, vUV + vec2( h.x * 2.0, 0.0)).rgb;
    sum += texture(uTex, vUV + vec2( h.x, -h.y)).rgb * 2.0;
    sum += texture(uTex, vUV + vec2(0.0, -h.y * 2.0)).rgb;
    sum += texture(uTex, vUV + vec2(-h.x, -h.y)).rgb * 2.0;
    FragColor = vec4(sum / 12.0, 1.0);
}
)";

// Final ACES Filmic Composite + Anamorphic Horizontal Lens Flare + Vignette + Chromatic Aberration
static const char* COMPOSITE_FS = R"(#version 450 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uSceneTex;
uniform sampler2D uBloomTex;
uniform float uExposure;
uniform float uBloomStrength;
uniform float uFlareStrength;
uniform float uChromaticAberr;

vec3 acesFilm(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec2 center = vUV - 0.5;
    vec3 scene;
    if (uChromaticAberr > 0.0002) {
        vec2 off = center * uChromaticAberr;
        scene.r = texture(uSceneTex, vUV + off).r;
        scene.g = texture(uSceneTex, vUV).g;
        scene.b = texture(uSceneTex, vUV - off).b;
    } else {
        scene = texture(uSceneTex, vUV).rgb;
    }

    vec3 bloom = texture(uBloomTex, vUV).rgb * uBloomStrength;

    // Subtle horizontal anamorphic sci-fi flare sampled from bloom mip
    vec3 flare = vec3(0.0);
    if (uFlareStrength > 0.001) {
        for (int i = -4; i <= 4; ++i) {
            float fi = float(i);
            float w = exp(-abs(fi) * 0.42);
            flare += texture(uBloomTex, vUV + vec2(fi * 0.022, 0.0)).rgb * w;
        }
        flare *= vec3(0.32, 0.65, 1.15) * (uFlareStrength / 4.2);
    }

    vec3 hdr = (scene + bloom + flare) * uExposure;
    vec3 mapped = acesFilm(hdr);

    // Subtle cinematic edge vignette
    float vig = 1.0 - smoothstep(0.45, 0.98, length(center) * 1.18);
    mapped *= mix(0.76, 1.0, vig);

    // Gamma encode (sRGB approximation)
    mapped = pow(max(mapped, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(mapped, 1.0);
}
)";

// 2D UI / HUD / Font Batch Shader
static const char* UI_VS = R"(#version 450 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in float aUseFont;

uniform vec2 uScreenSize;

out vec2 vUV;
out vec4 vColor;
out float vUseFont;

void main() {
    vec2 ndc = (aPos / uScreenSize) * 2.0 - 1.0;
    ndc.y = -ndc.y; // Top-left pixel origin
    vUV = aUV;
    vColor = aColor;
    vUseFont = aUseFont;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

static const char* UI_FS = R"(#version 450 core
in vec2 vUV;
in vec4 vColor;
in float vUseFont;

uniform sampler2D uFontTex;
out vec4 FragColor;

void main() {
    if (vUseFont > 0.5) {
        float cov = texture(uFontTex, vUV).r;
        FragColor = vec4(vColor.rgb, vColor.a * cov);
    } else {
        FragColor = vColor;
    }
}
)";

} // namespace vw::shaders
