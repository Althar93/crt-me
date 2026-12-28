// Shared helpers: the full-screen triangle, sRGB conversion, the normal distribution and noise.

#define PI      (3.14159265)
#define TWO_PI  (2.0 * PI)

[shader("vertex")]
float4 vsMain(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}

float3 srgbToLinear(float3 v)
{
    return select(v <= 0.04045, v / 12.92, pow((max(v, 0.0) + 0.055) / 1.055, 2.4));
}

float3 linearToSrgb(float3 v)
{
    v = saturate(v);
    return select(v <= 0.0031308, v * 12.92, 1.055 * pow(v, 1.0 / 2.4) - 0.055);
}

// Cumulative normal distribution (Abramowitz and Stegun 7.1.26).
float3 phi(float3 x)
{
    float3 z = abs(x) * 0.70710678;
    float3 s = 1.0 / (1.0 + 0.3275911 * z);
    float3 poly = s * (0.254829592 + s * (-0.284496736 + s * (1.421413741 + s * (-1.453152027 + s * 1.061405429))));
    float3 erfValue = 1.0 - poly * exp(-z * z);
    return 0.5 + 0.5 * select(x < 0.0, -erfValue, erfValue);
}

float hash(float3 p)
{
    p = frac(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return frac((p.x + p.y) * p.z);
}
