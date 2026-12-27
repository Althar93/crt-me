// The source: the captured desktop region, reduced to the lines and pixels of a video signal.

// ---- Pass 1: area-average the desktop region down to the signal's resolution. ----

[shader("fragment")]
float4 signalMain(float4 position : SV_Position) : SV_Target
{
    const float2 cropOrigin = frame.crop.xy;
    const float2 cropSize = frame.crop.zw;
    const float2 sourceSize = frame.sizes.xy;
    const float2 signalSize = frame.sizes.zw;
    const float2 kept = frame.edge.zw; // share of the region that is source
    const float rowsPerLine = gun.supply.w;
    const float fieldOffset = gun.light.y;
    const float muted = video.tuning.y;

    float2 step = cropSize / signalSize;
    float2 lo   = cropOrigin + floor(position.xy) * step;

    // Original rows one to a scanline, centred, with black above and below.
    if (rowsPerLine > 0.0)
    {
        float rows = cropSize.y * kept.y / rowsPerLine;
        float above = floor((signalSize.y - rows) / 2.0 + 0.001);
        step.y = rowsPerLine;
        lo.y = cropOrigin.y + 0.5 * cropSize.y * (1.0 - kept.y) + (floor(position.y) - above) * step.y;
    }

    float2 hi = lo + step;
    // Interlaced, a field takes every other row of a picture with twice the lines.
    if (fieldOffset != 0.0)
    {
        lo.y += (fieldOffset + 0.25) * step.y;
        hi.y = lo.y + 0.5 * step.y;
    }

    // Beyond the source itself there is black, not whatever else is on the desktop.
    float2 centre = cropOrigin + 0.5 * cropSize, reach = 0.5 * cropSize * kept;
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

            if (x >= 0 && y >= 0 && x < int(sourceSize.x) && y < int(sourceSize.y))
            {
                sum += wx * wy * srgbToLinear(source.Load(int3(x, y, 0)).rgb);
            }
        }
    }

    // UI/Lettering
    float4 lettering = caption.SampleLevel(linearClamp, position.xy / signalSize, 0);
    if (any(hi <= lo))
    {
        return float4(lettering.rgb * lettering.a, 1);
    }

    // Stored as the voltage a video source would send.
    float3 voltage = linearToSrgb(sum / (step.x * step.y * (fieldOffset != 0.0 ? 0.5 : 1.0))) * (1.0 - muted);

    return float4(lerp(voltage, lettering.rgb, lettering.a), 1);
}
