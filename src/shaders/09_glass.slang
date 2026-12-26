// The curved glass: tracing the eye's ray to the phosphor, and the room it reflects.

// ---- The faceplate: trace the eye's ray through the curved glass. ----

// Distance to the first hit on a surface of the faceplate: a sphere centred at (0, 0, -view.w),
// an upright cylinder about the line through there, or for a flat tube the plane it touches.
float surfaceHit(float3 origin, float3 direction, float radius)
{
    float3 oc = origin - float3(0, 0, -view.w);
    if (unit.y > 1.5)
        return (radius - oc.z) / direction.z;
    if (unit.y > 0.5)
    {
        float a = dot(direction.xz, direction.xz);
        float along = dot(oc.xz, direction.xz);
        return (-along - sqrt(max(along * along - a * (dot(oc.xz, oc.xz) - radius * radius), 0.0))) / a;
    }
    float b = dot(oc, direction);
    return -b - sqrt(max(b * b - (dot(oc, oc) - radius * radius), 0.0));
}

float3 surfaceNormal(float3 at)
{
    if (unit.y > 1.5)
        return float3(0, 0, 1);
    float3 out_ = at - float3(0, 0, -view.w);
    if (unit.y > 0.5)
        out_.y = 0;
    return normalize(out_);
}

// Picture coordinates (0..1) seen at a screen position. Also the front-surface geometry.
float2 phosphorPoint(float2 pixel, out float3 incoming, out float3 normal)
{
    float2 plane = (pixel / target.xy - 0.5) * view.xy;
    float3 eye = float3(0, 0, view.z);
    incoming = normalize(float3(plane, 0) - eye);
    float3 front = eye + incoming * surfaceHit(eye, incoming, view.w);
    normal = surfaceNormal(front);
    float3 inside = refract(incoming, normal, 1.0 / glass.y);
    float3 back = front + inside * surfaceHit(front, inside, view.w - glass.x);
    return back.xy / picture.xy + 0.5;
}

// The room the front of the tube mirrors: a photographed panorama of one, turned so that its
// window is off to the viewer's left. +z is out towards the viewer, -y is up.
static const float kRoomHeading = 0.54; // how far across the panorama is straight back

float3 roomRadiance(float3 direction)
{
    float3 d = normalize(direction);
    float u = frac(kRoomHeading - atan2(d.x, d.z) / 6.2831853);
    float v = acos(clamp(-d.y, -1.0, 1.0)) / 3.14159265;
    return panorama.SampleLevel(linearClamp, float2(u, v), 0).rgb * room.y;
}
