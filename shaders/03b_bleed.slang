// Colour bleed: what a consumer set's colour circuits do beyond the ideal decoder. The colour is
// narrower than broadcast (a wider smear), arrives a little late (spilling to the right), and
// rings down like an analogue filter (a longer tail on the right than the left). Brightness
// is untouched. Skipped when the setting is off and on RGB input.

// sizes.x is samples per line in this pass. Input and output: decoded RGB voltage.
[shader("fragment")]
float4 bleedMain(float4 position : SV_Position) : SV_Target
{
    int x = int(position.x);
    int line = int(position.y);
    float sigma = max(bleed.x, 0.01); // all three in samples
    float delay = bleed.y;
    float tail = max(bleed.z, 0.01);
    float decay = exp(-1.0 / tail);

    // The response is a Gaussian, `delay` late, passed through a one-pole filter. `weight`
    // builds that up as the loop walks from the earliest sample that matters to the latest.
    float weight = 0, total = 0;
    float2 sum = 0;
    int last = int(ceil(delay + 3.0 * sigma + 6.0 * tail));
    [loop] for (int m = int(floor(delay - 3.0 * sigma)); m <= last; ++m)
    {
        float d = (m - delay) / sigma;
        weight = weight * decay + (1.0 - decay) * exp(-0.5 * d * d);
        total += weight;
        int column = x - m; // m > 0 is earlier in the line, to the left
        if (column < 0 || column >= int(sizes.x))
            continue; // blanking has no colour
        float3 rgb = source.Load(int3(column, line, 0)).rgb;
        float y = dot(rgb, float3(0.299, 0.587, 0.114));
        sum += weight * float2(0.492 * (rgb.b - y), 0.877 * (rgb.r - y));
    }
    float2 uv = sum / total;

    float y = dot(source.Load(int3(x, line, 0)).rgb, float3(0.299, 0.587, 0.114));
    float r = y + uv.y / 0.877;
    float b = y + uv.x / 0.492;
    float g = (y - 0.299 * r - 0.114 * b) / 0.587;
    return float4(r, g, b, 1);
}
