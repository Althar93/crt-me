// The cable, sending end: PAL or NTSC luma and colour combined into the waveform a source sends.
// Skipped on RGB input.

// ---- PAL and NTSC: build the waveform a source sends, then decode it as a set does. ----
// connection: 1 S-Video (luma and chroma on separate wires), 2 composite, 3 RF.

// Windowed-sinc low-pass tap.
float lowPass(int n, float cutoff, int reach)
{
    const float x    = TWO_PI * cutoff * n;
    const float sinc = n == 0 ? 1.0 : sin(x) / x;

    return 2.0 * cutoff * sinc * (0.5 + 0.5 * cos(PI * n / (reach + 1.0)));
}

// Subcarrier angle. Only the fraction of a cycle matters.
float subcarrier(int sampleIndex, int line)
{
    const float cyclesPerSample = video.carrier.x;
    const float fieldPhase      = video.carrier.y;
    const float linePhase       = video.standard.x;
    return TWO_PI * frac((sampleIndex + 0.5) * cyclesPerSample + line * linePhase + fieldPhase);
}

// PAL inverts the V component's phase on alternate lines. NTSC does not.
float vSwitch(int line)
{
    const bool pal = video.standard.y > 0.5;
    return pal && (line & 1) != 0 ? -1.0 : 1.0;
}

// The source's colour averaged over one signal sample, which lasts `width` source pixels.
// Taking the nearest pixel instead would give equal pixels unequal durations.
float3 sampleSource(int sampleIndex, int line, float width)
{
    const int signalWidth = int(frame.sizes.z);
    const float start     = sampleIndex * width, end = start + width;

    // Only the columns from 0 to signalWidth are visited: outside the picture is black, and adds nothing.
    const int first = max(int(floor(start)), 0);
    const int last  = min(int(ceil(end)), signalWidth);

    float3 sum = 0;

    [loop] 
    for (int column = first; column < last; ++column)
    {
        float share = (min(end, column + 1.0) - max(start, float(column))) / width;
        sum += share * source.Load(int3(column, line, 0)).rgb;
    }

    return sum;
}

// Target: samples per line x signal lines. Output: luma in r, modulated chroma in g.
[shader("fragment")]
float4 encodeMain(float4 position : SV_Position) : SV_Target
{
    const int x                     = int(position.x);
    const int line                  = int(position.y);

    const float signalWidth         = frame.sizes.z;
    const float samplesPerLine      = frame.target.x; // what the target holds in this pass
    const bool pal                  = video.standard.y > 0.5;
    const float lumaCutoff          = video.bands.x;
    const float firstColourCutoff   = video.standard.z;
    const float secondColourCutoff  = video.standard.w;

    const float toPixel             = signalWidth / samplesPerLine;
    const float2 axis               = pal ? float2(0.0, 1.0) : NTSC_IQ_AXIS;
    const int reach                 = pal ? 13 : 24;          // NTSC's narrow filters need more taps

    float3 sum   = 0;
    float3 total = 0;

    [loop] 
    for (int n = -reach; n <= reach; ++n)
    {
        const float3 rgb = sampleSource(x + n, line, toPixel);
        const float y    = dot(rgb, LUMA_WEIGHTS);
        const float2 uv  = float2(B_MINUS_Y_TO_U * (rgb.b - y), R_MINUS_Y_TO_V * (rgb.r - y));

        // PAL carries U and V as they are; NTSC turns them into I and Q.
        const float2 pair = pal ? uv : float2(-uv.x * axis.x + uv.y * axis.y, uv.x * axis.y + uv.y * axis.x);
        const float3 weight = float3(abs(n) <= 8 ? lowPass(n, lumaCutoff, 8) : 0.0, lowPass(n, firstColourCutoff, reach), lowPass(n, secondColourCutoff, reach));

        sum   += weight * float3(y, pair);
        total += weight;
    }

    float3 yuv = sum / total;

    if (!pal) // back to U and V for modulation
    {
        yuv.yz = float2(-yuv.y * axis.x + yuv.z * axis.y, yuv.y * axis.y + yuv.z * axis.x);
    }

    float angle = subcarrier(x, line);

    return float4(yuv.x, yuv.y * sin(angle) + vSwitch(line) * yuv.z * cos(angle), 0, 1);
}
