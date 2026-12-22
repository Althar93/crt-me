// Effects over the whole screen: mains hum, degaussing and switching off.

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

// Switching off: the current no signal asks for, landing wherever the dying scans still put it. That
// is the raster, spread by how far the beam is out of focus: a rounded rectangle, which is the whole
// picture to begin with and a disc once the scans have stopped. The same current over less screen is
// brighter. White over a full raster is 1.
float3 afterglow(float2 uv)
{
    float2 p = (uv - 0.5) * picture.xy; // mm
    float2 half_ = 0.5 * power.xy * picture.xy;
    float radius = collapse.y, soft = 0.4 + 0.6 * radius;

    // Red to one side, blue to the other.
    float3 inside;
    for (int beam = 0; beam < 3; ++beam)
    {
        float2 q = abs(p + float2((1 - beam) * collapse.z, 0)) - half_;
        float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
        inside[beam] = 1.0 - smoothstep(-soft, soft, outside);
    }
    float area = 4.0 * half_.x * half_.y + 4.0 * radius * (half_.x + half_.y) + 3.14159265 * radius * radius;
    float share = picture.x * picture.y / area;
    float3 light_ = collapse.x * share * inside;

    // With the blanking gone too, the lines the beam flies back up show across the raster.
    float retrace = 0.85 + 1.2 * pow(max(cos(6.2831853 * 20.0 * (uv.y - 0.5 + 0.04 * (uv.x - 0.5))), 0.0), 12.0);
    light_ *= lerp(1.0, retrace, smoothstep(0.5, 0.9, power.y));

    // Some of it is carried through the glass, a bluish glow round a small patch.
    float2 wide = half_ + radius + 8.0;
    light_ += min(collapse.x * share, 16.0) * 0.004 * exp(-dot(p / wide, p / wide)) * float3(0.55, 0.7, 1.0);
    return min(light_, 16.0); // a phosphor gives only so much
}
