// The final pass: what each pixel of the window shows.

// How solid the black around the picture still is: it clears with the distance from the face,
// worked out on the glass so that it follows the curve. As platform/windows/shadow.cpp, which
// carries it on beyond the window.
float shadowAlpha(float2 uv)
{
    if (edge.x <= 0.0)
        return 1.0;
    float2 outside = max(abs(uv - 0.5) - 0.5, 0.0) * picture.xy; // mm
    return 1.0 - smoothstep(0.0, edge.x, length(outside));
}

float4 screenPixel(float4 position)
{
    // Traced before any branch, because the derivatives need every pixel.
    float3 incoming, normal;
    float2 traced = phosphorPoint(position.xy, incoming, normal);
    bool curved = glass.z > 0.5;
    float2 uv = curved ? traced : position.xy / target.xy;
    float2 footprint = curved ? max(abs(ddx(traced)) + abs(ddy(traced)), 1e-5) : 1.0 / target.xy;

    if (target.w > 0.5)
        return float4(1, 0, 1, 1);

    float3 control = float3(0, 0, 0);
    if (ui.x > 0.5 && controls(position.xy, control))
        return float4(control, 1);

    float2 edge = min(position.xy, target.xy - position.xy);
    if (min(edge.x, edge.y) < target.z)
        return float4(1.0, 0.6, 0.0, 1);
    if (ui.w > 0.5)
    {
        bool onPicture = all(uv >= 0.0) && all(uv <= 1.0);
        float3 e = 0;
        if (power.z > 0.0)
        {
            e = tube(uv, footprint, position.xy);
            if (glass.w > 0.5 && onPicture)
                e += second.SampleLevel(linearClamp, uv, 0).rgb;
            e = impurity(e * screenGain(uv) * rollingScanGain(uv), uv);
        }
        e += afterglow(uv);
        float3 colour = float3(dot(toRed.rgb, e), dot(toGreen.rgb, e), dot(toBlue.rgb, e));

        // Room light: diffusely off the screen (in and out through the tint) ...
        if (onPicture)
            colour += room.x * room.w * room.z * room.z;
        // ... and mirrored by the front surface.
        float cosIn = saturate(-dot(incoming, normal));
        float f0 = pow((glass.y - 1.0) / (glass.y + 1.0), 2.0);
        float fresnel = f0 + (1.0 - f0) * pow(1.0 - cosIn, 5.0);
        float3 mirrored = curved ? reflect(incoming, normal) : reflect(incoming, float3(0, 0, 1));
        colour += fresnel * roomRadiance(mirrored);
        float alpha = shadowAlpha(uv);
        return float4(linearToSrgb(colour) * alpha, alpha); // premultiplied
    }

    // CRT off: show the source region, scaled to the window.
    float2 at = crop.xy + position.xy / target.xy * crop.zw;
    if (any(at < 0.0) || any(at >= sizes.xy))
        return float4(0, 0, 0, 1);
    return float4(source.SampleLevel(linearClamp, at / sizes.xy, 0).rgb, 1);
}

// The buttons at the top right, coming and going with the yellow frame: from the right, close,
// help, source, which is dragged onto what is to be shown, and screenshot. Each is on a dark disc, p being in units from its centre.
float powerSymbol(float2 p, float scale)
{
    float ring = saturate((1.2 - abs(length(p) - 6.5)) * scale + 0.5);
    if (p.y < 0.0 && abs(p.x) < 3.2)
        ring = 0.0;
    float bar = saturate((1.2 - abs(p.x)) * scale + 0.5) * saturate((p.y + 9.0) * scale)
        * saturate((-1.0 - p.y) * scale);
    return max(ring, bar);
}

float helpSymbol(float2 p, float scale)
{
    // The hook is three quarters of a ring, open at the lower left; then a stem and a dot.
    float2 q = p - float2(0.0, -3.5);
    float hook = (q.x < 0.0 && q.y > 0.0) ? 99.0 : abs(length(q) - 4.0);
    float stem = length(float2(p.x, p.y - clamp(p.y, 0.5, 2.5)));
    float line = saturate((1.2 - min(hook, stem)) * scale + 0.5);
    float dot_ = saturate((1.5 - length(p - float2(0.0, 6.5))) * scale + 0.5);
    return max(line, dot_);
}

// Source: an arrow going into an open box.
float sourceSymbol(float2 p, float scale)
{
    float box = min(length(float2(p.x - 6.0, p.y - clamp(p.y, -7.0, 7.0))),
                    length(float2(p.x - clamp(p.x, 0.0, 6.0), abs(p.y) - 7.0)));
    float shaft = length(float2(p.x - clamp(p.x, -8.0, 2.0), p.y));
    float head = length(float2(abs(p.y) - (2.0 - p.x) * 0.9, max(max(-2.5 - p.x, p.x - 2.0), 0.0)));
    return saturate((1.2 - min(box, min(shaft, head))) * scale + 0.5);
}

// Screenshot: a camera, its body, the hump on top and the lens.
float cameraSymbol(float2 p, float scale)
{
    float2 q = abs(p - float2(0.0, 1.0)) - float2(8.0, 5.5);
    float body = abs(max(q.x, q.y));
    float hump = length(float2(p.x - clamp(p.x, -3.0, 3.0), p.y + 6.0));
    float lens = abs(length(p - float2(0.0, 1.0)) - 2.8);
    return saturate((1.1 - min(body, min(hump, lens))) * scale + 0.5);
}

float4 cornerButtons(float2 position, float4 pixel)
{
    float scale = ui.z;
    for (int i = 0; i < 4; ++i)
    {
        float2 p = (position - float2(target.x - (28.0 + 34.0 * i) * scale, 28.0 * scale)) / scale;
        float disc = saturate((14.0 - length(p)) * scale + 0.5);
        if (disc <= 0.0)
            continue;
        float mark = i == 0 ? powerSymbol(p, scale) : i == 1 ? helpSymbol(p, scale)
            : i == 2 ? sourceSymbol(p, scale) : cameraSymbol(p, scale);
        float3 colour = lerp(float3(0.06, 0.06, 0.06), float3(1.0, 0.9, 0.0), mark);
        pixel = lerp(pixel, float4(colour, 1.0), disc * bands.w);
    }
    return pixel;
}

// The picture, with the yellow output frame laid over its edge when the frames are separate.
[shader("fragment")]
float4 tubeMain(float4 position : SV_Position) : SV_Target
{
    float4 pixel = screenPixel(position);
    float2 edge = min(position.xy, target.xy - position.xy);
    if (bands.z > 0.5 && min(edge.x, edge.y) < 2.0 * ui.z && target.w < 0.5)
        pixel = lerp(pixel, float4(1.0, 0.9, 0.0, 1.0), bands.w);
    if (bands.z > 0.5 && bands.w > 0.0 && target.w < 0.5)
        pixel = cornerButtons(position.xy, pixel);
    return pixel;
}
