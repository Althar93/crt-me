// The curved glass: tracing the eye's ray to the phosphor, and the room it reflects.

// ---- The faceplate: trace the eye's ray through the curved glass. ----

// Distance to the first intersection with a sphere centred at (0, 0, -view.w).
float sphereHit(float3 origin, float3 direction, float radius)
{
    float3 oc = origin - float3(0, 0, -view.w);
    float b = dot(oc, direction);
    return -b - sqrt(max(b * b - (dot(oc, oc) - radius * radius), 0.0));
}

// Picture coordinates (0..1) seen at a screen position. Also the front-surface geometry.
float2 phosphorPoint(float2 pixel, out float3 incoming, out float3 normal)
{
    float2 plane = (pixel / target.xy - 0.5) * view.xy;
    float3 eye = float3(0, 0, view.z);
    incoming = normalize(float3(plane, 0) - eye);
    float3 front = eye + incoming * sphereHit(eye, incoming, view.w);
    normal = normalize(front - float3(0, 0, -view.w));
    float3 inside = refract(incoming, normal, 1.0 / glass.y);
    float3 back = front + inside * sphereHit(front, inside, view.w - glass.x);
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
