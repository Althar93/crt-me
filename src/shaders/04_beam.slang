// The video stage and the electron gun: the set's own lettering and blanking, the amplifier, gamma,
// the guns' strengths for white, what turns the beam up or down, and its width along each scanline.

// ---- Pass 2: beam current along each scanline, one output column per screen column. ----

// One sample of the video as the set sends it to its amplifier: blanked while it changes over,
// with its own lettering laid on top.
float3 videoSample(int i, int line, int samplesPerLine)
{
    const float muted       = video.tuning.y;
    const bool lettered     = video.tuning.w > 0.5;
    const float signalLines = frame.sizes.w;

    float3 v = source.Load(int3(i, line, 0)).rgb * (1.0 - muted);

    if (lettered)
    {
        const float2 at = float2((i + 0.5) / samplesPerLine, (line + 0.5) / signalLines);
        const float4 lettering = caption.SampleLevel(linearClamp, at, 0);
        v = lerp(v, lettering.rgb, lettering.a);
    }

    return v;
}

// The automatic brightness limiter: turns the beam down when the picture asks for too much.
float limiterGain(float current)
{
    const float limiter = gun.faults.w;
    return 1.0 / (1.0 + limiter * saturate((current - 0.3) / 0.7));
}

// The source's sample-and-hold signal after the video amplifier's Gaussian low-pass.
float3 voltage(float u, int line)
{
    const float amplifierSigma  = gun.spot.w;
    const int samplesPerLine    = int(optics.picture.w);

    const float sigma           = max(amplifierSigma, 0.01);
    const int centre            = int(floor(u));

    // A fine source puts several of its pixels under the amplifier's blur. Samples are read to three
    // sigma each side, but never more than 8: beyond a sigma of 8/3 samples the blur is cut shorter,
    // and with much wider blur the picture would darken and lose softness. Today that takes a source
    // about 2850 samples wide on a set with the softest amplifier. Raise the cap, at a cost in time,
    // or blur in two steps, before widening the blur.
    int reach = clamp(int(ceil(3.0 * sigma)), 1, 8);

    float3 v = 0;

    // Each sample's weight is the blur between its two edges, and each edge is shared with the next.
    float before = phi(float3((u - (centre - reach)) / sigma)).x;

    [loop] 
    for (int i = centre - reach; i <= centre + reach; ++i)
    {
        float after = phi(float3((u - i - 1) / sigma)).x;

        if (i >= 0 && i < samplesPerLine) // else blanking
        {
            v += videoSample(i, line, samplesPerLine) * (before - after);
        }

        before = after;
    }

    return v;
}

[shader("fragment")]
float4 linesMain(float4 position : SV_Position) : SV_Target
{
    const float samplesPerLine  = optics.picture.w;
    const float outputWidth     = frame.target.x;
    const float horizontalSigma = gun.spot.z;
    const float defocus         = gun.faults.y;
    const float3 drive          = gun.drive.rgb;

    const float footprint       = samplesPerLine / outputWidth; // input samples per screen column
    const float u               = position.x * footprint;
    const float across          = 2.0 * position.x / outputWidth - 1.0;
    const float focus           = horizontalSigma * (1.0 + defocus * across * across);
    const float sigma           = sqrt(focus * focus + footprint * footprint / 12.0);
    const int line              = int(position.y);

    float3 current = 0;
    float total = 0;
    for (int k = -4; k <= 4; ++k)
    {
        const float t      = k * 0.6;
        const float weight = exp(-0.5 * t * t);

        // Gun transfer: light is proportional to voltage to the power 2.4 (BT.1886).
        current += weight * pow(max(voltage(u + t * sigma, line) * drive, 0.0), 2.4);
        total   += weight;
    }

    // What turns the beam up or down: the guns' balance for white, the limiter, mains ripple on the
    // supply and how hot the cathodes are.
    const float3 white      = gun.white.rgb;
    const float humDepth    = gun.faults2.z;
    const float time        = gun.collapse.w; // seconds
    const float brightness  = gun.power.z;
    const float down        = (line + 0.5) / frame.sizes.w;
    const float hum         = 1.0 + humDepth * sin(TWO_PI * (down - 0.6 * time));
    const float gain        = limiterGain(load.Load(int3(0, 0, 0)).r) * hum * brightness;

    return float4(current / total * white * gain, 1);
}
