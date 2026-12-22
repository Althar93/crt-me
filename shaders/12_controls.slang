// The overlay's own move and resize handles. Nothing to do with the simulated tube.

// Move / resize controls. The grip position must match main.cpp.
bool controls(float2 p, out float3 colour)
{
    // With a separate source frame (green), this output frame is yellow.
    const float3 orange = bands.z > 0.5 ? float3(1.0, 0.9, 0.0) : float3(1.0, 0.6, 0.0);
    const float3 active = float3(1.0, 0.95, 0.6);
    float2 size = target.xy;
    float s = ui.z;
    int zone = int(ui.y);
    float2 edge = min(p, size - p);
    float2 fromMiddle = abs(p - size * 0.5);
    float nearest = min(edge.x, edge.y);
    colour = orange;

    if (((zone & 1) != 0 && p.x < 6 * s) || ((zone & 2) != 0 && p.x > size.x - 6 * s) ||
        ((zone & 4) != 0 && p.y < 6 * s) || ((zone & 8) != 0 && p.y > size.y - 6 * s))
    {
        colour = active;
        return true;
    }

    // Move grip: a tab near the top with three rows of dots.
    float2 grip = float2(fromMiddle.x, abs(p.y - 26 * s));
    if (grip.x < 48 * s && grip.y < 12 * s)
    {
        colour = (zone & 16) != 0 ? active : orange;
        bool dot = grip.x < 24 * s && grip.y < 7 * s &&
                   fmod(grip.x, 8 * s) < 3 * s && fmod(grip.y, 5 * s) < 2 * s;
        if (dot || grip.x > 46 * s || grip.y > 10 * s)
            colour = float3(0, 0, 0);
        return true;
    }

    bool corner = nearest < 6 * s && max(edge.x, edge.y) < 36 * s;
    bool bar = (edge.x < 6 * s && fromMiddle.y < 24 * s) || (edge.y < 6 * s && fromMiddle.x < 24 * s);
    if (corner || bar || nearest < 2 * s)
        return true;

    // A dark line inside the outline keeps it visible on orange content.
    colour = float3(0, 0, 0);
    return nearest < 3 * s;
}
