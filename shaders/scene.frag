#version 330 core

in vec3 vWorldPos;
in vec3 vNormal;
flat in int vType;

out vec4 FragColor;

uniform vec3 uCameraPos;
uniform float uTime;
uniform vec2 uResolution;
uniform int uLightCount;
uniform vec3 uLightPos[18];
uniform vec3 uLightColor[18];  // 已含按时间计算的强度与缓慢明暗
uniform vec3 uFogColor;
uniform float uFogDensity;

const float PI = 3.14159265;

float hash21(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p)
{
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += a * valueNoise(p);
        p *= 2.02;
        a *= 0.5;
    }
    return v;
}

// 墙纸：竖条纹 + 周期接缝 + 值噪声污渍 + 细斑点，全部由世界坐标算法生成
vec3 wallpaper(vec2 p)
{
    float stripes = 0.5 + 0.5 * sin(p.x * 17.0 + sin(p.y * 0.7) * 0.4);
    float seam = 1.0 - smoothstep(0.0, 0.035, abs(fract(p.x / 1.2) - 0.5));
    float band = 1.0 - smoothstep(0.0, 0.02, abs(fract(p.y / 1.5) - 0.5));
    float dirt = fbm(p * vec2(1.8, 0.9));
    float speck = hash21(floor(p * vec2(40.0, 24.0)));
    vec3 c = vec3(0.72, 0.70, 0.56);
    c *= 0.90 + 0.10 * stripes;
    c *= 0.78 + 0.36 * dirt;
    c -= 0.10 * seam;
    c -= 0.05 * band;
    c -= 0.06 * step(0.93, speck);
    return c;
}

// 地毯：编织网格 + 低频噪声 + 不规则深色污渍
vec3 carpet(vec2 p)
{
    float n = fbm(p * 1.6);
    float n2 = fbm(p * 0.5 + 13.7);
    float weave = 0.5 + 0.5 * sin(p.x * 24.0) * sin(p.y * 24.0);
    vec3 c = vec3(0.29, 0.21, 0.16);
    c *= 0.72 + 0.5 * n;
    c += 0.035 * weave;
    float stain = smoothstep(0.62, 0.78, n2);
    c = mix(c, vec3(0.13, 0.10, 0.09), stain * 0.75);
    return c;
}

// 吊顶：0.6m 板材网格 + 噪声
vec3 ceilingTile(vec2 p)
{
    vec2 g = abs(fract(p / 0.6) - 0.5);
    float grid = 1.0 - smoothstep(0.44, 0.5, max(g.x, g.y));
    float n = fbm(p * 2.0);
    vec3 c = vec3(0.74, 0.73, 0.66) * (0.85 + 0.22 * n);
    c *= 1.0 - 0.25 * grid;
    return c;
}

void main()
{
    vec2 wp = abs(vNormal.x) > 0.5 ? vWorldPos.zy : vWorldPos.xy;
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 color;

    if (vType == 3) {
        // 荧光灯管：自发光，沿长边有轻微亮斑
        float band = 0.85 + 0.15 * sin(vWorldPos.x * 9.0);
        color = vec3(1.0, 0.95, 0.78) * 1.9 * band;
    } else if (vType == 5) {
        // 门缝微光：低恐元素里的“那边有光”，亮度远低于灯管
        color = vec3(0.55, 0.42, 0.20) * 0.9;
    } else {
        vec3 albedo;
        if (vType == 0)      albedo = wallpaper(wp);
        else if (vType == 1) albedo = carpet(vWorldPos.xz);
        else if (vType == 2) albedo = ceilingTile(vWorldPos.xz);
        else                 albedo = vec3(0.16, 0.14, 0.12) *
                                     (0.80 + 0.35 * fbm(vWorldPos.xz * 6.0 + vWorldPos.y));

        vec3 lit = albedo * 0.12;  // 环境底光，坏灯区域仍可辨认轮廓
        if (vType == 2) lit += albedo * 0.08;  // 吊顶漫反射底色，避免无灯处天花板死黑
        for (int i = 0; i < 18; ++i) {
            if (i >= uLightCount) break;
            vec3 toLight = uLightPos[i] - vWorldPos;
            float dist = length(toLight);
            vec3 L = toLight / max(dist, 0.001);
            float att = 1.0 / (1.0 + 0.10 * dist + 0.036 * dist * dist);
            float ndl = max(dot(N, L), 0.0);
            vec3 H = normalize(L + V);
            float spec = pow(max(dot(N, H), 0.0), 24.0) * 0.12;
            lit += albedo * uLightColor[i] * (ndl + spec) * att;
        }
        color = lit;
    }

    // 指数平方雾：远处走廊逐渐没入黄绿色雾里
    float d = length(uCameraPos - vWorldPos);
    float fog = clamp(1.0 - exp(-pow(uFogDensity * d, 2.0)), 0.0, 0.92);
    color = mix(color, uFogColor, fog);

    // 轻微暗角：只压边缘，不做任何全屏强闪
    vec2 uv = gl_FragCoord.xy / uResolution;
    float vig = 1.0 - 0.38 * pow(length(uv - 0.5) * 1.3, 2.0);
    color *= clamp(vig, 0.62, 1.0);

    FragColor = vec4(color, 1.0);
}
