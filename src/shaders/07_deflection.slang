// Deflection: where and when the beam lands. Picture swelling, geometry errors, the sweep, and
// stray landing while degaussing.

// ---- Deflection: which part of the signal the beam is drawing at a point on the screen. ----

float2 raster(float2 uv)
{
    const float breathing = gun.faults.z;
    const float2 overscan = frame.overscan.xy;
    const float2 rasterSize = gun.power.xy;
    const float degauss = gun.power.w;
    const float pincushion = gun.faults2.x;
    const float tilt = gun.faults2.y;
    const float time = gun.collapse.w; // seconds

    float2 c = uv - 0.5;
    float sag = 1.0 + breathing * load.Load(int3(0, 0, 0)).r; // weaker voltage, bigger picture
    float2 s = c * (1.0 - 2.0 * overscan) / (sag * max(rasterSize, 0.001));
    s.x += s.x * pincushion * 4.0 * c.y * c.y;
    s.y += s.y * pincushion * 4.0 * c.x * c.x;
    s += tilt * float2(-c.y, c.x);
    s.x += degauss * 0.012 * sin(25.0 * c.y + 314.159 * time); // degauss ripple
    return s + 0.5;
}

// Emulated, not simulated: a real beam crosses the screen once a field, far too fast to show
// on a 60 Hz display. This sweeps a bright front down the picture slowly enough to be seen,
// with a fade behind it. It darkens only; the front itself is at normal brightness.
float rollingScanGain(float2 uv)
{
    const float depth = gun.light.z;
    const float sweepPosition = gun.light.w;
    float behind = frac(sweepPosition - uv.y); // how long ago the front passed, in sweeps
    float faded = (1.0 - exp(-behind / 0.3)) * (1.0 - smoothstep(0.9, 1.0, behind));
    return 1.0 - depth * faded;
}

// While the coil rings, the beams stray onto their neighbours' phosphors.
float3 impurity(float3 e, float2 uv)
{
    const float time = gun.collapse.w; // seconds
    const float degauss = gun.power.w;
    float2 wave = sin(float2(7.0 * uv.x + 314.159 * time, 9.0 * uv.y - 251.0 * time));
    float amount = saturate(0.5 * degauss * (1.0 + wave.x * wave.y));
    return lerp(e, e.brg, amount * 0.8);
}
