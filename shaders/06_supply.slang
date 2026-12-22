// What carries over between frames: the load on the high-voltage supply, and phosphor trails.

// ---- State carried between frames. ----

// Target 1x1: average beam current, smoothed as the high-voltage supply responds.
[shader("fragment")]
float4 supplyMain(float4 position : SV_Position) : SV_Target
{
    float sum = 0;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 32; ++x)
            sum += dot(source.SampleLevel(linearClamp, float2((x + 0.5) / 32.0, (y + 0.5) / 24.0), 0).rgb, float3(1.0 / 3.0));
    float previous = second.Load(int3(0, 0, 0)).r;
    return float4(lerp(previous, sum / 768.0, supply.x).xxx, 1);
}

// Emulated phosphor trails: what is still glowing from before.
[shader("fragment")]
float4 trailMain(float4 position : SV_Position) : SV_Target
{
    int3 at = int3(int2(position.xy), 0);
    return float4(max(source.Load(at).rgb, second.Load(at).rgb * trail.rgb), 1);
}
