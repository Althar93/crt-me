// Halation: light bouncing inside the faceplate and landing back on the phosphor.

// ---- Halation: emission at low resolution, convolved with the glass's ring kernel. ----

float3 maskMean()
{
    const float gain = gun.light.x;
    return float3(maskOpen() * gain);
}

// Target: the halation image (optics.halation.xy) over the picture. Input: beam current per scanline.
[shader("fragment")]
float4 haloEmissionMain(float4 position : SV_Position) : SV_Target
{
    const float2 haloSize = optics.halation.xy;
    int2 texel = int2(position.xy);
    float3 sum = 0;
    for (int n = 0; n < 4; ++n)
    {
        for (int k = 0; k < 8; ++k)
        {
            float2 at = raster((float2(texel) + float2((k + 0.5) / 8.0, (n + 0.5) / 4.0)) / haloSize);
            if (all(at >= 0.0) && all(at <= 1.0))
            {
                sum += source.SampleLevel(linearClamp, at, 0).rgb;
            }
        }
    }

    // The glow comes from where the beams land, and only as the sweep lights it.
    const float2 uv = (float2(texel) + 0.5) / haloSize;
    return float4(impurity(sum / 32.0, uv) * rollingScanGain(uv) * maskMean(), 1);
}

[shader("fragment")]
float4 haloMain(float4 position : SV_Position) : SV_Target
{
    int2 texel = int2(position.xy);
    const int2 haloSize = int2(optics.halation.xy);
    const int radius = int(optics.halation.z);
    int2 lo = max(texel - radius, int2(0, 0));
    int2 hi = min(texel + radius, haloSize - 1);
    float3 sum = 0;
    [loop] for (int y = lo.y; y <= hi.y; ++y)
        [loop] for (int x = lo.x; x <= hi.x; ++x)
            sum += second.Load(int3(abs(x - texel.x), abs(y - texel.y), 0)).r * source.Load(int3(x, y, 0)).rgb;
    return float4(sum, 1);
}
