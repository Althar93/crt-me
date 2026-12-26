// The electron gun, horizontally: video amplifier, gamma and spot width along each scanline.

// ---- Pass 2: beam current along each scanline, one output column per screen column. ----

// The source's sample-and-hold signal after the video amplifier's Gaussian low-pass.
float3 voltage(float u, int line)
{
    float sigma = max(spot.w, 0.01);
    int centre = int(floor(u));
    // A fine source puts several of its pixels under the amplifier's blur.
    int reach = clamp(int(ceil(3.0 * sigma)), 3, 8);
    float3 v = 0;
    [loop] for (int i = centre - reach; i <= centre + reach; ++i)
    {
        if (i < 0 || i >= int(picture.w))
            continue; // blanking
        v += source.Load(int3(i, line, 0)).rgb * (phi((u - i) / sigma).x - phi((u - i - 1) / sigma).x);
    }
    return v;
}

[shader("fragment")]
float4 linesMain(float4 position : SV_Position) : SV_Target
{
    float footprint = picture.w / target.x; // input samples per screen column
    float u = position.x * footprint;
    float across = 2.0 * position.x / target.x - 1.0;
    float focus = spot.z * (1.0 + faults.y * across * across);
    float sigma = sqrt(focus * focus + footprint * footprint / 12.0);
    int line = int(position.y);

    float3 current = 0;
    float total = 0;
    for (int k = -4; k <= 4; ++k)
    {
        float t = k * 0.6;
        float weight = exp(-0.5 * t * t);
        // Gun transfer: light is proportional to voltage to the power 2.4 (BT.1886).
        current += weight * pow(max(voltage(u + t * sigma, line) * drive.rgb, 0.0), 2.4);
        total += weight;
    }
    return float4(current / total, 1);
}
