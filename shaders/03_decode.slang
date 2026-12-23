// The cable, receiving end: aerial ghost and noise, then the set separating colour from
// brightness. Skipped on RGB input.

// The signal as it was `delay` samples ago. The delay falls between samples, and at about
// four samples per colour cycle it needs a windowed sinc to keep the colour's size and phase.
float delayedSignal(int x, int line, float delay)
{
    float at = x - delay;
    int first = int(floor(at)) - 3;
    float sum = 0, total = 0;
    [loop] for (int i = 0; i < 8; ++i)
    {
        float d = at - (first + i);
        float a = 3.14159265 * (abs(d) < 1e-4 ? 1e-4 : d);
        float weight = sin(a) / a * (0.54 + 0.46 * cos(a / 4.0));
        int column = first + i;
        float2 wire = column >= 0 && column < int(sizes.x) ? source.Load(int3(column, line, 0)).rg : float2(0.0);
        sum += weight * (wire.r + wire.g);
        total += weight;
    }
    return sum / total;
}

// What arrives at the set: r = luma (S-Video only), g = the signal the chroma circuit sees.
float2 received(int x, int line)
{
    if (x < 0 || x >= int(sizes.x) || line < 0)
        return float2(0.0); // blanking
    float2 wire = source.Load(int3(x, line, 0)).rg;
    int connection = int(carrier.z);
    if (connection == 1)
        return wire;
    float v = wire.r + wire.g;
    if (connection == 3)
    {
        v = (v + rf.y * delayedSignal(x, line, rf.z)) / (1.0 + rf.y);
        // Gaussian noise (Box-Muller), new every field.
        float a = max(hash(float3(x, line, carrier.w)), 1e-4);
        float b = hash(float3(line, carrier.w + 17.0, x));
        v += rf.x * sqrt(-2.0 * log(a)) * cos(6.2831853 * b);
        v += rf.w * sin(6.2831853 * frac(x * supply.z * carrier.x + line * 0.37 + carrier.y));
    }
    return float2(v, v);
}

// Static: the video a set makes of a channel with nothing on it. The tuner's own noise is all
// there is, so the automatic gain runs right up. The noise comes through the IF filter as two
// parts, in phase with the carrier and across it, and the detector takes their combined strength:
// never negative, and lopsided (Rayleigh). PAL and NTSC send more carrier for darker, so strong
// noise is dark. Samples are spaced in time, so the grain does not depend on the source.
// The gain is assumed. The timebases, which would have nothing to lock to, are not modelled.
float tunerStatic(int x, int line)
{
    const int reach = 8;
    float2 sum = 0;
    float power_ = 0;
    [loop] for (int n = -reach; n <= reach; ++n)
    {
        float a = max(hash(float3(x + n, line, carrier.w + 31.0)), 1e-4);
        float b = hash(float3(line, carrier.w + 59.0, x + n));
        float h = lowPass(n, tuning.z, reach);
        sum += h * sqrt(-2.0 * log(a)) * float2(cos(6.2831853 * b), sin(6.2831853 * b));
        power_ += h * h;
    }
    // Carrier strength, 1 being sync tips, with its mean where the gain control leaves it.
    float envelope = length(sum) / sqrt(power_) * 0.45 / 1.2533;
    const float blanking = 0.76, white = 0.125;
    return clamp((blanking - envelope) / (blanking - white), 0.0, 1.1);
}

// What the PAL delay line adds to the decoder's own phase error, while its line is being read.
static float delayShift = 0.0;

// The colour signal at one sample, multiplied by the two phases of the subcarrier. A set's
// reference is never quite on the burst: that turns every colour by the same angle, which on PAL
// is the opposite way on alternate lines.
float2 demodulated(int x, int line)
{
    float angle = subcarrier(x, line) + colourError.x + delayShift;
    return 2.0 * received(x, line).g * float2(sin(angle), vSwitch(line) * cos(angle));
}

// U and V as an ideal decoder gets them: a sharp filter that takes no time.
float2 idealColour(int x, int line)
{
    int reach = standard.y > 0.5 ? 13 : 24;
    float2 sum = 0;
    float total = 0;
    [loop] for (int n = -reach; n <= reach; ++n)
    {
        float h = lowPass(n, bands.y, reach);
        sum += h * demodulated(x + n, line);
        total += h;
    }
    return sum / total;
}

// U and V as they come out of a set's own filters: smeared and late, mostly to the right of an
// edge, and ringing a little. The weights are worked out in core/chroma.h.
float2 setColour(int x, int line)
{
    float2 sum = 0;
    [loop] for (int i = 0; i < int(colourFilter.y); ++i)
        sum += chromaTaps[i / 4][i % 4] * demodulated(x + int(colourFilter.x) + i, line);
    return sum;
}

// sizes.x is samples per line in this pass. Output: decoded RGB voltage.
[shader("fragment")]
float4 decodeMain(float4 position : SV_Position) : SV_Target
{
    int x = int(position.x);
    int line = int(position.y);
    bool pal = standard.y > 0.5;
    bool filtered = colourFilter.y > 0.0;
    float2 here = idealColour(x, line); // also what brightness is cleared of, below

    float y = received(x, line).r;
    if (int(carrier.z) != 1)
    {
        // One wire: the set traps the subcarrier out of brightness with a notch filter
        // (second order, Q 1.5), run here over the samples leading up to this one.
        float w = 6.2831853 * carrier.x;
        float alpha = sin(w) / 3.0, c = 2.0 * cos(w);
        float in1 = 0, in2 = 0, out1 = 0, out2 = 0;
        [loop] for (int n = x - 24; n <= x; ++n)
        {
            float v = received(n, line).r;
            float result = (v - c * in1 + in2 + c * out1 - (1.0 - alpha) * out2) / (1.0 + alpha);
            in2 = in1;
            in1 = v;
            out2 = out1;
            out1 = result;
        }
        y = out1;
    }

    float2 uv = filtered ? setColour(x, line) : here;
    // A PAL set's delay line averages chroma with the previous line, which undoes the turning
    // and leaves a little less colour. An imperfect line leaves lines unalike: Hanover bars.
    if (pal && line > 0)
    {
        delayShift = colourError.z;
        float2 before = filtered ? setColour(x, line - 1) : idealColour(x, line - 1);
        uv = (uv + colourError.y * before) / (1.0 + colourError.y);
    }
    float r = y + uv.y / 0.877;
    float b = y + uv.x / 0.492;
    float g = (y - 0.299 * r - 0.114 * b) / 0.587;
    float3 rgb = float3(r, g, b);
    if (tuning.x > 0.0)
    {
        // With no colour burst to find, the set switches its colour off. Its own lettering is
        // added after the detector, so it stays readable.
        float4 lettering = caption.SampleLevel(linearClamp, position.xy / float2(sizes.x, sizes.w), 0);
        rgb = lerp(rgb, lerp(float3(tunerStatic(x, line)), lettering.rgb, lettering.a), tuning.x);
    }
    return float4(rgb, 1);
}
