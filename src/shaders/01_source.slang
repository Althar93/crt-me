// The source: the captured desktop region, reduced to the lines and pixels of a video signal.

// ---- Pass 1: area-average the desktop region down to the signal's resolution. ----

[shader("fragment")]
float4 signalMain(float4 position : SV_Position) : SV_Target
{
    const float2 cropOrigin = frame.crop.xy;
    const float2 cropSize   = frame.crop.zw;
    const float2 sourceSize = frame.sizes.xy;
    const float2 signalSize = frame.sizes.zw;
    const float2 kept       = frame.edge.zw; // share of the region that is source

    const float rowsPerLine = gun.supply.w;
    const float fieldOffset = gun.light.y;

    const float2 centre = cropOrigin + 0.5 * cropSize;
    const float2 reach  = 0.5 * cropSize * kept;
    float2 step         = cropSize / signalSize;

    float2 lo   = cropOrigin + floor(position.xy) * step;

    // Original rows one to a scanline, centred, with black above and below.
    if (rowsPerLine > 0.0)
    {
        const float rows  = cropSize.y * kept.y / rowsPerLine;
        const float above = floor((signalSize.y - rows) / 2.0 + 0.001);

        step.y = rowsPerLine;
        lo.y   = cropOrigin.y + 0.5 * cropSize.y * (1.0 - kept.y) + (floor(position.y) - above) * step.y;
    }

    // Interlaced, a field takes every other row of a picture with twice the lines
    if (fieldOffset != 0.0)
    {
        lo.y += (fieldOffset + 0.25) * step.y;

        // A field's line is one of the two rows, so it averages half the height
        step.y *= 0.5; 
    }

    float2 hi = lo + step;

    // Beyond the source itself there is black
    lo = clamp(centre - reach, lo, hi);
    hi = clamp(centre + reach, lo, hi);

    // Source signal: the average of the source over lo to hi. Beyond the source's edges is black,
    // which adds nothing. Texels are taken two by two, with one bilinear sample placed to weigh all
    // four by how much of each is covered. The view is sRGB, so the sampler mixes linear light.
    const float2 from = max(lo, 0.0);
    const float2 to   = min(hi, sourceSize);

    float3 sum = 0;
    for (int y = int(floor(from.y)); y < int(ceil(to.y)); y += 2)
    {
        const float above = max(min(to.y, y + 1.0) - max(from.y, float(y)), 0.0);
        const float below = max(min(to.y, y + 2.0) - max(from.y, y + 1.0), 0.0);
        const float wy    = above + below;
        const float atY   = y + 0.5 + below / max(wy, 1e-6);

        for (int x = int(floor(from.x)); x < int(ceil(to.x)); x += 2)
        {
            const float left  = max(min(to.x, x + 1.0) - max(from.x, float(x)), 0.0);
            const float right = max(min(to.x, x + 2.0) - max(from.x, x + 1.0), 0.0);
            const float wx    = left + right;
            const float atX   = x + 0.5 + right / max(wx, 1e-6);

            sum += wx * wy * source.SampleLevel(linearClamp, float2(atX, atY) / sourceSize, 0).rgb;
        }
    }

    // Stored as the voltage a video source would send
    return float4(linearToSrgb(sum / (step.x * step.y)), 1);
}
