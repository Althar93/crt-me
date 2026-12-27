// The electron gun, horizontally: video amplifier, gamma and spot width along each scanline.

// ---- Pass 2: beam current along each scanline, one output column per screen column. ----

// The source's sample-and-hold signal after the video amplifier's Gaussian low-pass.
float3 voltage(float u, int line)
{
    const float amplifierSigma = gun.spot.w;
    const int samplesPerLine = int(optics.picture.w);
    float sigma = max(amplifierSigma, 0.01);
    int centre = int(floor(u));
    // A fine source puts several of its pixels under the amplifier's blur. Samples are read to three
    // sigma each side, but never more than 8: beyond a sigma of 8/3 samples the blur is cut shorter,
    // and with much wider blur the picture would darken and lose softness. Today that takes a source
    // about 2850 samples wide on a set with the softest amplifier. Raise the cap, at a cost in time,
    // or blur in two steps, before widening the blur.
    int reach = clamp(int(ceil(3.0 * sigma)), 1, 8);
    float3 v = 0;
    // Each sample's weight is the blur between its two edges, and each edge is shared with the next.
    float before = phi(float3((u - (centre - reach)) / sigma)).x;
    [loop] for (int i = centre - reach; i <= centre + reach; ++i)
    {
        float after = phi(float3((u - i - 1) / sigma)).x;
        if (i >= 0 && i < samplesPerLine) // else blanking
            v += source.Load(int3(i, line, 0)).rgb * (before - after);
        before = after;
    }
    return v;
}

[shader("fragment")]
float4 linesMain(float4 position : SV_Position) : SV_Target
{
    const float samplesPerLine = optics.picture.w;
    const float outputWidth = frame.target.x;
    const float horizontalSigma = gun.spot.z;
    const float defocus = gun.faults.y;
    const float3 drive = gun.drive.rgb;

    float footprint = samplesPerLine / outputWidth; // input samples per screen column
    float u = position.x * footprint;
    float across = 2.0 * position.x / outputWidth - 1.0;
    float focus = horizontalSigma * (1.0 + defocus * across * across);
    float sigma = sqrt(focus * focus + footprint * footprint / 12.0);
    int line = int(position.y);

    float3 current = 0;
    float total = 0;
    for (int k = -4; k <= 4; ++k)
    {
        float t = k * 0.6;
        float weight = exp(-0.5 * t * t);
        // Gun transfer: light is proportional to voltage to the power 2.4 (BT.1886).
        current += weight * pow(max(voltage(u + t * sigma, line) * drive, 0.0), 2.4);
        total += weight;
    }
    return float4(current / total, 1);
}
