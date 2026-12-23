// The phosphor screen: scanlines from the three beams, convergence errors, focus and the mask.

// Green and blue sulphides fall behind the beam at high current; red keeps up. Full drive is
// left at white, as a set is adjusted, so the mid tones gain a touch of green and blue.
float3 saturated(float3 drive)
{
    float3 k = float3(0.0, phosphor.x, phosphor.y);
    return drive * (1.0 + k) / (1.0 + k * drive);
}

// A bulging mask lets the beams land on their neighbours' phosphors. It is worst part of the way
// out from the middle: at the centre the beam meets the mask head on, and the frame holds the edges.
float3 domed(float3 e, float2 uv)
{
    if (wear.x <= 0.0)
        return e;
    float2 heat = dome.SampleLevel(linearClamp, uv, 0).rg;
    float side = uv.x - 0.5;
    float amount = saturate(wear.x * max(heat.r - heat.g, 0.0) * sin(3.14159265 * saturate(2.0 * abs(side))));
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
    if (phosphor.w <= 0.0)
        return 1.0;
    float2 mm = uv * picture.xy;
    float pixel = max(footprint.x * picture.x, 0.01);
    return 1.0 + phosphor.w * (mottle(mm, pixel, 0.7, 11.0) + mottle(mm, pixel, 0.25, 12.0)
                               + mottle(mm, pixel, 0.11, 13.0));
}

// uv and footprint are positions on the glass, in picture units. The mask is fixed there;
// the raster moves over it.
float3 tube(float2 uv, float2 footprint, float2 pixel)
{
    float2 c = uv - 0.5;
    float corner = 2.0 * dot(c, c); // 0 in the centre, 1 in the corners
    float current = load.Load(int3(0, 0, 0)).r;
    float2 at = raster(uv);

    // The three guns miss each other, more toward the corners.
    float2 miss = 0.5 * faults.x * c / 0.5 * corner * float2(1.0, picture.x / picture.y);
    float3 u = at.x + float3(miss.x, 0.0, -miss.x);
    float3 v = at.y + float3(miss.y, 0.0, -miss.y);

    float2 size = footprint * (1.0 - 2.0 * supply.y) / max(power.xy, 0.001);
    float height = size.y * sizes.w; // scanlines covered by this screen pixel
    float3 y = v * sizes.w;          // line n is centred at n + 0.5
    int nearest = int(floor(y.g));
    float widen = (1.0 + faults.y * corner) * (1.0 + 4.0 * faults.z * current);

    float3 emission = 0;
    for (int n = nearest - 3; n <= nearest + 3; ++n)
    {
        if (n < 0 || n >= int(sizes.w))
            continue;
        float row = (n + 0.5) / sizes.w;
        float jitter = faults2.w * (hash(float3(n, carrier.w, 3.0)) - 0.5);
        float3 beam = float3(source.SampleLevel(linearClamp, float2(u.r + jitter, row), 0).r,
                             source.SampleLevel(linearClamp, float2(u.g + jitter, row), 0).g,
                             source.SampleLevel(linearClamp, float2(u.b + jitter, row), 0).b);
        // Nothing is drawn outside the signal.
        beam *= saturate(u / size.x + 0.5) * saturate((1.0 - u) / size.x + 0.5);
        float3 sigma = lerp(float3(spot.x), float3(spot.y), sqrt(saturate(beam))) * widen;
        beam = saturated(beam);
        float3 d = y - (n + 0.5);
        float3 share = phi((d + 0.5 * height) / sigma) - phi((d - 0.5 * height) / sigma);
        emission += beam * share / height;
    }

    emission = domed(emission, uv);
    float mean = maskOpen();
    float2 covered = saturate(uv / footprint + 0.5) * saturate((1.0 - uv) / footprint + 0.5);
    float3 slots = slotMask(uv, footprint, pixel);
    float3 lit = emission * slots * light.x;
    if (light.y > 0.5)
    {
        // Boost (emulated): the source's brightness with as much of the mask as still fits.
        // `level` is the light without a mask and `pattern` averages to 1, so the average is
        // kept. The mask's swing is full in the shadows and shrinks toward white, where bright
        // phosphors would have nowhere to go; a little is always left to be seen.
        float3 level = emission * mean * light.x;
        float3 pattern = slots / mean;
        float3 room = max(1.0 - level, 0.0) / (1.0 / mean - 1.0);
        float3 swing = min(level, max(room, 0.12 * level));
        lit = level + swing * (pattern - 1.0);
    }
    // Worn phosphor gives less, and the coating's unevenness is in the light it gives.
    if (wear.y > 0.0)
        lit *= 1.0 - wear.y * saturate(burn.SampleLevel(linearClamp, uv, 0).rgb);
    lit *= grain(uv, footprint);
    // Electrons bounced off the mask and the inside of the tube land anywhere, mask or no mask.
    lit += phosphor.z * current * mean * light.x;
    return lit * covered.x * covered.y * damperShadow(uv, footprint);
}
