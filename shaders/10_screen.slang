// The phosphor screen: scanlines from the three beams, convergence errors, focus and the mask.

// uv and footprint are positions on the glass, in picture units. The mask is fixed there;
// the raster moves over it.
float3 tube(float2 uv, float2 footprint)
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
        float3 d = y - (n + 0.5);
        float3 share = phi((d + 0.5 * height) / sigma) - phi((d - 0.5 * height) / sigma);
        emission += beam * share / height;
    }

    float mean = mask.z / 3.0 * mask.w;
    float3 m = lerp(slotMask(uv, footprint), float3(mean), light.y);
    float2 covered = saturate(uv / footprint + 0.5) * saturate((1.0 - uv) / footprint + 0.5);
    return emission * m * light.x * covered.x * covered.y;
}
