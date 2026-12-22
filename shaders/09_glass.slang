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

// A simple room: even ambient light and one bright window up and to the left.
float3 roomRadiance(float3 direction)
{
    float2 at = direction.xy / max(direction.z, 0.05);
    float2 fromWindow = abs(at - float2(-0.40, -0.28)) - float2(0.14, 0.11);
    float inWindow = saturate(0.5 - max(fromWindow.x, fromWindow.y) / 0.01);
    float frame = saturate(min(abs(at.x + 0.40), abs(at.y + 0.28)) / 0.008);
    float ceiling = saturate(0.5 - at.y);
    return room.x * lerp(0.6, 1.4, ceiling) * float3(1.0, 0.96, 0.9) +
           room.y * inWindow * frame * float3(0.85, 0.92, 1.0);
}
