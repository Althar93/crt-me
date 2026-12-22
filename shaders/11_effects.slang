// Effects over the whole screen: mains hum, degaussing and the switch-off glow.

// Brightness changes that apply to everything the screen emits.
float screenGain(float2 uv)
{
    float hum = 1.0 + faults2.z * sin(6.2831853 * (uv.y - 0.6 * collapse.w));
    return limiterGain() * power.z * hum;
}

// Emulated, not simulated: a real beam crosses the screen once a field, far too fast to show
// on a 60 Hz display. This sweeps a bright front down the picture slowly enough to be seen,
// with a fade behind it. It darkens only; the front itself is at normal brightness.
float rollingScanGain(float2 uv)
{
    float behind = frac(light.w - uv.y); // how long ago the front passed, in sweeps
    float faded = (1.0 - exp(-behind / 0.3)) * (1.0 - smoothstep(0.9, 1.0, behind));
    return 1.0 - light.z * faded;
}

// While the coil rings, the beams stray onto their neighbours' phosphors.
float3 impurity(float3 e, float2 uv)
{
    float2 wave = sin(float2(7.0 * uv.x + 314.159 * collapse.w, 9.0 * uv.y - 251.0 * collapse.w));
    float amount = saturate(0.5 * power.w * (1.0 + wave.x * wave.y));
    return lerp(e, e.brg, amount * 0.8);
}

// The folded raster at switch-off: a bright line, then a dot.
float3 afterglow(float2 uv)
{
    float2 p = (uv - 0.5) * picture.xy; // mm on the screen
    float outside = max(abs(p.x) - collapse.y * picture.x, 0.0);
    float line = collapse.x * exp(-(p.y * p.y + outside * outside) / (2.0 * 0.6 * 0.6));
    float spotLight = collapse.z * exp(-dot(p, p) / (2.0 * 1.4 * 1.4));
    return float3(line + spotLight);
}
