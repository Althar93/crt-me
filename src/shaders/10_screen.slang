// The phosphor screen: scanlines from the three beams, convergence errors, focus and the mask.

// Green and blue sulphides fall behind the beam at high current; red keeps up. Full drive is
// left at white, as a set is adjusted, so the mid tones gain a touch of green and blue.
float3 phosphorResponse(float3 drive)
{
    const float greenSaturation = screen.phosphor.x;
    const float blueSaturation = screen.phosphor.y;
    float3 k = float3(0.0, greenSaturation, blueSaturation);
    const float3 white = gun.white.rgb; // the current of each gun at full white
    return drive * (1.0 + k * white) / (1.0 + k * drive);
}

// A bulging mask lets the beams land on their neighbours' phosphors. It is worst part of the way
// out from the middle: at the centre the beam meets the mask head on, and the frame holds the edges.
float3 domed(float3 e, float2 uv)
{
    const float doming = screen.wear.x;
    if (doming <= 0.0)
        return e;
    float2 heat = dome.SampleLevel(linearClamp, uv, 0).rg;
    float side = uv.x - 0.5;
    float amount = saturate(doming * max(heat.r - heat.g, 0.0) * sin(PI * saturate(2.0 * abs(side))));
    return lerp(e, side > 0.0 ? e.brg : e.gbr, amount);
}

// One size of the coating's mottle, -1 to 1: blotches `size` millimetres across, fixed on the
// glass, fading out where the screen's pixels are too coarse to show them.
float mottle(float2 mm, float pixel, float size, float seed)
{
    float shown = saturate(size / pixel - 0.5);
    if (shown <= 0.0)
        return 0.0;
    float2 at = mm / size;
    float2 cell = floor(at), f = smoothstep(0.0, 1.0, at - cell);
    float a = hash(float3(cell, seed)), b = hash(float3(cell + float2(1, 0), seed));
    float c = hash(float3(cell + float2(0, 1), seed)), d = hash(float3(cell + 1.0, seed));
    return shown * (2.0 * lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y) - 1.0);
}

// The coating is not even. Broad patches show at any size; the fine ones, within a single dash,
// when magnified. Sizes and strength are assumed.
float grain(float2 uv, float2 footprint)
{
    const float strength = screen.phosphor.w;
    const float2 pictureSize = optics.picture.xy; // mm
    if (strength <= 0.0)
        return 1.0;
    float2 mm = uv * pictureSize;
    float pixel = max(footprint.x * pictureSize.x, 0.01);
    return 1.0 + strength * (mottle(mm, pixel, 0.7, 11.0) + mottle(mm, pixel, 0.25, 12.0) + mottle(mm, pixel, 0.11, 13.0));
}

// What the screen does to the light at one place that stays the same from frame to frame, so that
// it can be worked out once and kept. rgb: the mask's pattern with the coating's grain, a: the share
// of the pixel that is on the screen and clear of the damper wires' shadows.
float4 screenMask(float2 uv, float2 footprint)
{
    const float2 covered = saturate(uv / footprint + 0.5) * saturate((1.0 - uv) / footprint + 0.5);
    const float3 pattern = slotMask(uv, footprint) * grain(uv, footprint);
    return float4(pattern, covered.x * covered.y * damperShadow(uv, footprint));
}

// uv and footprint are positions on the glass, in picture units. The mask (screenMask) is fixed
// there; the raster moves over it.
float3 tube(float2 uv, float2 footprint, float4 mask)
{
    const float convergence     = gun.faults.x;
    const float defocus         = gun.faults.y;
    const float breathing       = gun.faults.z;
    const float2 pictureSize    = optics.picture.xy; // mm
    const float2 overscan       = frame.overscan.xy;
    const float2 rasterSize     = gun.power.xy;
    const float brightness      = gun.power.z;
    const float signalLines     = frame.sizes.w;
    const float gain            = gun.light.x;
    const float fieldOffset     = gun.light.y;
    const float darkSigma       = gun.spot.x;
    const float brightSigma     = gun.spot.y;
    const float lineJitter      = gun.faults2.w;
    const float fieldNumber     = video.carrier.w;
    const float burnIn          = screen.wear.y;
    const float scatter         = screen.phosphor.z;

    float2 c = uv - 0.5;
    float corner = 2.0 * dot(c, c); // 0 in the centre, 1 in the corners
    float current = load.Load(int3(0, 0, 0)).r;
    float2 at = raster(uv);

    // The three guns miss each other, more toward the corners.
    float2 miss = 0.5 * convergence * c / 0.5 * corner * float2(1.0, pictureSize.x / pictureSize.y);
    float3 u = at.x + float3(miss.x, 0.0, -miss.x);
    float3 v = at.y + float3(miss.y, 0.0, -miss.y);

    float2 size = footprint * (1.0 - 2.0 * overscan) / max(rasterSize, 0.001);
    float height = size.y * signalLines; // scanlines covered by this screen pixel
    float3 y = v * signalLines - fieldOffset; // line n is centred at n + 0.5
    int nearest = int(floor(y.g));
    float widen = (1.0 + defocus * corner) * (1.0 + 4.0 * breathing * current);

    float3 emission = 0;
    const int first = max(nearest - 3, 0); // and no further than the signal has lines
    const int last  = min(nearest + 3, int(signalLines) - 1);
    for (int n = first; n <= last; ++n)
    {
        float row = (n + 0.5) / signalLines;
        float jitter = lineJitter * (hash(float3(n, fieldNumber, 3.0)) - 0.5);
        float3 beam = float3(source.SampleLevel(linearClamp, float2(u.r + jitter, row), 0).r,
                             source.SampleLevel(linearClamp, float2(u.g + jitter, row), 0).g,
                             source.SampleLevel(linearClamp, float2(u.b + jitter, row), 0).b);
        // Nothing is drawn outside the signal.
        beam *= saturate(u / size.x + 0.5) * saturate((1.0 - u) / size.x + 0.5);
        float3 sigma = lerp(float3(darkSigma), float3(brightSigma), sqrt(saturate(beam))) * widen;
        float3 d = y - (n + 0.5);
        // How much of the line's light falls between the pixel's top and bottom edges.
        float3 share = phi((d + 0.5 * height) / sigma) - phi((d - 0.5 * height) / sigma);
        emission += phosphorResponse(beam) * share / height;
    }

    emission = impurity(domed(emission, uv), uv) * rollingScanGain(uv);
    float mean = maskOpen();
    float3 lit = emission * mask.rgb * gain;

    // Worn phosphor gives less.
    if (burnIn > 0.0)
    {
        lit *= 1.0 - burnIn * saturate(burn.SampleLevel(linearClamp, uv, 0).rgb);
    }

    // Electrons bounced off the mask and the inside of the tube land anywhere, mask or no mask.
    lit += scatter * current * limiterGain(current) * brightness * mean * gain;
    return lit * mask.a;
}
