// The source: the captured desktop region, reduced to the lines and pixels of a video signal.

// ---- Pass 1: area-average the desktop region down to the signal's resolution. ----

// Static, as between channels (emulated): grey noise in grains about as broad as a broadcast
// signal can carry, new sixty times a second.
float3 withSnow(float3 voltage, float2 position)
{
    if (supply.w <= 0)
        return voltage;
    float2 grain = floor(position / max(sizes.zw / float2(360, 288), 1.0));
    uint n = uint(grain.x) * 1973u + uint(grain.y) * 9277u + uint(collapse.w * 60.0) * 26699u;
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return lerp(voltage, float(n & 1023u) / 1023.0 * 0.85, supply.w);
}

[shader("fragment")]
float4 signalMain(float4 position : SV_Position) : SV_Target
{
    float2 step = crop.zw / sizes.zw;
    float2 lo = crop.xy + floor(position.xy) * step;
    float2 hi = lo + step;
    // Beyond the source itself there is black, not whatever else is on the desktop.
    float2 centre = crop.xy + 0.5 * crop.zw, reach = 0.5 * crop.zw * edge.zw;
    lo = max(lo, centre - reach);
    hi = min(hi, centre + reach);
    // The set's own lettering goes over whatever is there, black bars included.
    float4 lettering = caption.SampleLevel(linearClamp, position.xy / sizes.zw, 0);
    if (any(hi <= lo))
        return float4(lerp(withSnow(0, position.xy), lettering.rgb, lettering.a), 1);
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
    return float4(lerp(withSnow(linearToSrgb(sum / (step.x * step.y)), position.xy), lettering.rgb, lettering.a), 1);
}
