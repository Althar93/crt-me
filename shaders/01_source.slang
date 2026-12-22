// The source: the captured desktop region, reduced to the lines and pixels of a video signal.

// ---- Pass 1: area-average the desktop region down to the signal's resolution. ----

[shader("fragment")]
float4 signalMain(float4 position : SV_Position) : SV_Target
{
    float2 step = crop.zw / sizes.zw;
    float2 lo = crop.xy + floor(position.xy) * step;
    float2 hi = lo + step;
    float3 sum = 0;
    for (int y = int(floor(lo.y)); y < int(ceil(hi.y)); ++y)
    {
        float wy = min(hi.y, y + 1.0) - max(lo.y, float(y));
        for (int x = int(floor(lo.x)); x < int(ceil(hi.x)); ++x)
        {
            float wx = min(hi.x, x + 1.0) - max(lo.x, float(x));
            if (x >= 0 && y >= 0 && x < int(sizes.x) && y < int(sizes.y))
                sum += wx * wy * srgbToLinear(source.Load(int3(x, y, 0)).rgb);
        }
    }
    // Stored as the voltage a video source would send.
    return float4(linearToSrgb(sum / (step.x * step.y)), 1);
}
