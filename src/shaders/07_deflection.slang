// Deflection: where the raster is drawn. Picture swelling, geometry errors, and the
// brightness limiter.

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

float limiterGain()
{
    float current = load.Load(int3(0, 0, 0)).r;
    const float limiter = gun.faults.w;
    return 1.0 / (1.0 + limiter * saturate((current - 0.3) / 0.7));
}
