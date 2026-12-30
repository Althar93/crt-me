// Shared helpers: the full-screen triangle, sRGB conversion, the normal distribution and noise.

#define PI      (3.14159265)
#define TWO_PI  (2.0 * PI)

// Rec. 601: how much of R', G' and B' (gamma encoded) makes up luma, as PAL and NTSC send it.
#define LUMA_WEIGHTS float3(0.299, 0.587, 0.114)

// PAL and NTSC colour: U and V are the differences of B' and R' from luma, scaled by these.
// Composite adds them to luma on a subcarrier, so they are scaled down to keep even a fully saturated
// colour within about 33% below black and 33% above white. Divide by them to undo it.
#define B_MINUS_Y_TO_U (0.492)
#define R_MINUS_Y_TO_V (0.877)

// NTSC sends I and Q instead, which are U and V turned by 33 degrees: its sine and cosine.
#define NTSC_IQ_AXIS float2(0.544639, 0.838671)

// real is half in a shader built with ENABLE_HALF_PRECISION, for cards with 16-bit arithmetic, and
// float otherwise. CMakeLists.txt says which entry points are built with it.
#ifdef ENABLE_HALF_PRECISION
    typedef half real;
    typedef half3 real3;
#else
    typedef float real;
    typedef float3 real3;
#endif

[shader("vertex")]
float4 vsMain(uint id : SV_VertexID) : SV_Position
{
    const float2 uv = float2((id << 1) & 2, id & 2);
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
#ifdef ENABLE_PERFORMANCE_MODE
    // A logistic curve, much cheaper, with longer tails. 1.65 is fitted to the light a pixel gets from
    // the scanlines; it is within 0.013 of the Gaussian.
    return 1.0 / (1.0 + exp(-1.65 * x));
#else
    const float3 z          = abs(x) * 0.70710678;
    const float3 s          = 1.0 / (1.0 + 0.3275911 * z);
    const float3 poly       = s * (0.254829592 + s * (-0.284496736 + s * (1.421413741 + s * (-1.453152027 + s * 1.061405429))));
    const float3 erfValue   = 1.0 - poly * exp(-z * z);
    return 0.5 + 0.5 * select(x < 0.0, -erfValue, erfValue);
#endif
}

float hash(float3 p)
{
    p = frac(p * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return frac((p.x + p.y) * p.z);
}
