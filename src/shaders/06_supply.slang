// What carries over between frames: the load on the high-voltage supply, and phosphor trails.

// ---- State carried between frames. ----

// Target 1x1: the average beam current the picture asks for, smoothed as the high-voltage supply
// responds, full white being 1. The limiter's cut is taken out again, so that it does not feed
// back on itself.
[shader("fragment")]
float4 supplyMain(float4 position : SV_Position) : SV_Target
{
    const float smoothing = gun.supply.x;
    float sum = 0;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 32; ++x)
            sum += dot(source.SampleLevel(linearClamp, float2((x + 0.5) / 32.0, (y + 0.5) / 24.0), 0).rgb, float3(1.0 / 3.0));
    float previous = second.Load(int3(0, 0, 0)).r;
    const float atWhite = dot(gun.white.rgb, float3(1.0 / 3.0));
    return float4(lerp(previous, sum / 768.0 / atWhite / limiterGain(previous), smoothing).xxx, 1);
}

// Emulated phosphor trails: what is still glowing from before.
[shader("fragment")]
float4 trailMain(float4 position : SV_Position) : SV_Target
{
    int3 at = int3(int2(position.xy), 0);
    float3 before = second.Load(at).rgb;
    // The faint tail: below a low level, light goes on fading far more slowly.
    const float tailLevel = screen.wear.z;
    const float tailDecay = screen.wear.w;
    const float3 trail = screen.trail.rgb;
    float3 tail = min(before, tailLevel) * tailDecay;
    return float4(max(source.Load(at).rgb, max(before * trail, tail)), 1);
}

// Target a coarse grid, shaped as the screen: how warm the mask is under each part of the picture
// (r), and on the whole (g).
[shader("fragment")]
float4 domeMain(float4 position : SV_Position) : SV_Target
{
    float2 cell = floor(position.xy);
    uint2 cells;
    second.GetDimensions(cells.x, cells.y); // last frame's grid, the same size as this one
    float sum = 0;
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 4; ++x)
        {
            float2 uv = (cell + (float2(x, y) + 0.5) / 4.0) / float2(cells);
            sum += dot(source.SampleLevel(linearClamp, uv, 0).rgb, float3(1.0 / 3.0));
        }
    }

    float2 before = second.Load(int3(int2(cell), 0)).rg;
    const float atWhite = dot(gun.white.rgb, float3(1.0 / 3.0));
    float2 now = float2(sum / 16.0 / atWhite, load.Load(int3(0, 0, 0)).r);
    const float domeShare = screen.wear.x; // of this frame
    return float4(lerp(before, now, domeShare), 0, 1);
}

// Target the signal's size: the average light each place has given over a long while.
[shader("fragment")]
float4 burnMain(float4 position : SV_Position) : SV_Target
{
    const float2 signalSize = frame.sizes.zw;
    const float burnShare = screen.wear.y; // of this frame
    float2 uv = position.xy / signalSize;
    float3 before = second.Load(int3(int2(position.xy), 0)).rgb;
    return float4(lerp(before, source.SampleLevel(linearClamp, uv, 0).rgb, burnShare), 1);
}
