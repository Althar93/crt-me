// Switching off.

// Switching off: the current no signal asks for, landing wherever the dying scans still put it. That
// is the raster, spread by how far the beam is out of focus: a rounded rectangle, which is the whole
// picture to begin with and a disc once the scans have stopped. The same current over less screen is
// brighter. White over a full raster is 1.
float3 afterglow(float2 uv)
{
    const float2 pictureSize = optics.picture.xy; // mm
    const float2 rasterSize = gun.power.xy;
    const float rasterHeight = gun.power.y;
    const float glow = gun.collapse.x;
    const float beamSpread = gun.collapse.y; // mm
    const float beamsApart = gun.collapse.z; // mm

    float2 p = (uv - 0.5) * pictureSize; // mm
    float2 half_ = 0.5 * rasterSize * pictureSize;
    float radius = beamSpread, soft = 0.4 + 0.6 * radius;

    // Red to one side, blue to the other.
    float3 inside;
    for (int beam = 0; beam < 3; ++beam)
    {
        float2 q = abs(p + float2((1 - beam) * beamsApart, 0)) - half_;
        float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
        inside[beam] = 1.0 - smoothstep(-soft, soft, outside);
    }
    float area = 4.0 * half_.x * half_.y + 4.0 * radius * (half_.x + half_.y) + PI * radius * radius;
    float share = pictureSize.x * pictureSize.y / area;
    float3 light_ = glow * share * inside;

    // With the blanking gone too, the lines the beam flies back up show across the raster.
    float retrace = 0.85 + 1.2 * pow(max(cos(TWO_PI * 20.0 * (uv.y - 0.5 + 0.04 * (uv.x - 0.5))), 0.0), 12.0);
    light_ *= lerp(1.0, retrace, smoothstep(0.5, 0.9, rasterHeight));

    // Some of it is carried through the glass, a bluish glow round a small patch.
    float2 wide = half_ + radius + 8.0;
    light_ += min(glow * share, 16.0) * 0.004 * exp(-dot(p / wide, p / wide)) * float3(0.55, 0.7, 1.0);

    return min(light_, 16.0); // a phosphor gives only so much
}
