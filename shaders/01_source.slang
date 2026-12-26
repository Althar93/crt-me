// The source: the captured desktop region, reduced to the lines and pixels of a video signal.

// ---- Pass 1: area-average the desktop region down to the signal's resolution. ----

[shader("fragment")]
float4 signalMain(float4 position : SV_Position) : SV_Target
{
    float2 step = crop.zw / sizes.zw;
    float2 lo   = crop.xy + floor(position.xy) * step;
    // Original rows one to a scanline, centred, with black above and below.
    if (supply.w > 0.0)
    {
        float rows = crop.w * edge.w / supply.w;
        float above = floor((sizes.w - rows) / 2.0 + 0.001);
        step.y = supply.w;
        lo.y = crop.y + 0.5 * crop.w * (1.0 - edge.w) + (floor(position.y) - above) * step.y;
    }
    float2 hi = lo + step;
    // Interlaced, a field takes every other row of a picture with twice the lines.
    if (light.y != 0.0)
    {
        lo.y += (light.y + 0.25) * step.y;
        hi.y = lo.y + 0.5 * step.y;
    }

    // Beyond the source itself there is black, not whatever else is on the desktop.
    float2 centre = crop.xy + 0.5 * crop.zw, reach = 0.5 * crop.zw * edge.zw;
    lo            = max(lo, centre - reach);
    hi            = min(hi, centre + reach);

    // Source signal
    float3 sum = 0;
    for (int y = int(floor(lo.y)); y < int(ceil(hi.y)); ++y)
    {
        float wy = min(hi.y, y + 1.0) - max(lo.y, float(y));
        
        for (int x = int(floor(lo.x)); x < int(ceil(hi.x)); ++x)
        {
            float wx = min(hi.x, x + 1.0) - max(lo.x, float(x));

            if (x >= 0 && y >= 0 && x < int(sizes.x) && y < int(sizes.y))
            {
                sum += wx * wy * srgbToLinear(source.Load(int3(x, y, 0)).rgb);
            }
        }
    }

    // UI/Lettering
    float4 lettering = caption.SampleLevel(linearClamp, position.xy / sizes.zw, 0);
    if (any(hi <= lo))
    {
        return float4(lettering.rgb * lettering.a, 1);
    }

    // Stored as the voltage a video source would send.
    float3 voltage = linearToSrgb(sum / (step.x * step.y * (light.y != 0.0 ? 0.5 : 1.0))) * (1.0 - tuning.y);

    return float4(lerp(voltage, lettering.rgb, lettering.a), 1);
}
