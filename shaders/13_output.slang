// The final pass: what each pixel of the window shows.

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
            e = tube(uv, footprint);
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
        return float4(linearToSrgb(colour), 1);
    }

    // CRT off: show the source region, scaled to the window.
    float2 at = crop.xy + position.xy / target.xy * crop.zw;
    if (any(at < 0.0) || any(at >= sizes.xy))
        return float4(0, 0, 0, 1);
    return float4(source.SampleLevel(linearClamp, at / sizes.xy, 0).rgb, 1);
}

// The picture, with the yellow output frame laid over its edge when the frames are separate.
[shader("fragment")]
float4 tubeMain(float4 position : SV_Position) : SV_Target
{
    float4 pixel = screenPixel(position);
    float2 edge = min(position.xy, target.xy - position.xy);
    if (bands.z > 0.5 && min(edge.x, edge.y) < 2.0 * ui.z && target.w < 0.5)
        pixel.rgb = lerp(pixel.rgb, float3(1.0, 0.9, 0.0), bands.w);
    return pixel;
}
