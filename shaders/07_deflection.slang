// Deflection: where the raster is drawn. Picture swelling, geometry errors, and the
// brightness limiter.

// ---- Deflection: which part of the signal the beam is drawing at a point on the screen. ----

float2 raster(float2 uv)
{
    float2 c = uv - 0.5;
    float sag = 1.0 + faults.z * load.Load(int3(0, 0, 0)).r; // weaker voltage, bigger picture
    float2 s = c * (1.0 - 2.0 * overscan.xy) / (sag * max(power.xy, 0.001));
    s.x += s.x * faults2.x * 4.0 * c.y * c.y; // pincushion
    s.y += s.y * faults2.x * 4.0 * c.x * c.x;
    s += faults2.y * float2(-c.y, c.x);       // tilt
    s.x += power.w * 0.012 * sin(25.0 * c.y + 314.159 * collapse.w); // degauss ripple
    return s + 0.5;
}

float limiterGain()
{
    float current = load.Load(int3(0, 0, 0)).r;
    return 1.0 / (1.0 + faults.w * saturate((current - 0.3) / 0.7));
}
