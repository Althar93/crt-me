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

// Khronos PBR Neutral tone mapper, from github.com/KhronosGroup/ToneMapping (Apache-2.0 licence),
// rewritten from GLSL. Linear Rec. 709 in, 0 to 1 out.
float3 pbrNeutral(float3 colour)
{
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;
    float low = min(colour.r, min(colour.g, colour.b));
    colour -= low < 0.08 ? low - 6.25 * low * low : 0.04;
    float peak = max(colour.r, max(colour.g, colour.b));
    if (peak < startCompression)
        return colour;
    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    colour *= newPeak / peak;
    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return lerp(colour, newPeak.xxx, g);
}

// The light leaving the face at a point of it: phosphors, then the room on the glass.
float3 faceColour(float2 uv, float2 footprint, float3 incoming, float3 normal)
{
    bool curved = glass.z > 0.5;
    bool onPicture = all(uv >= 0.0) && all(uv <= 1.0);
    float3 e = 0;
    if (power.z > 0.0)
    {
        e = tube(uv, footprint);
        if (glass.w > 0.5 && onPicture)
            e += second.SampleLevel(linearClamp, uv, 0).rgb;
        e = impurity(e * screenGain(uv) * rollingScanGain(uv), uv);
    }
    if (collapse.x > 0.0)
        e += afterglow(uv) * slotMask(uv, footprint) * light.x;
    float3 colour = float3(dot(toRed.rgb, e), dot(toGreen.rgb, e), dot(toBlue.rgb, e));

    // Room light: diffusely off the screen (in and out through the tint) ...
    if (onPicture)
        colour += room.x * room.w * room.z * room.z;
    // ... and mirrored by the front surface. A dark room, the usual one, has nothing to mirror.
    if (room.y > 0.0)
    {
        float cosIn = saturate(-dot(incoming, normal));
        float f0 = pow((glass.y - 1.0) / (glass.y + 1.0), 2.0);
        float fresnel = f0 + (1.0 - f0) * pow(1.0 - cosIn, 5.0);
        float3 mirrored = curved ? reflect(incoming, normal) : reflect(incoming, float3(0, 0, 1));
        colour += fresnel * roomRadiance(mirrored);
    }
    return colour;
}

// Bloom (emulated): the glow of a camera lens or an eye around bright spots, which fills the gaps
// of the mask before the tone curve, so that the curve works on something nearer the colour seen.
// Its size is set by the program (tone.w) and its share is assumed.
static const float bloomShare = 0.5;

[shader("fragment")]
float4 faceMain(float4 position : SV_Position) : SV_Target
{
    float3 incoming, normal;
    float2 traced = phosphorPoint(position.xy, incoming, normal);
    bool curved = glass.z > 0.5;
    float2 uv = curved ? traced : position.xy / target.xy;
    float2 footprint = curved ? max(abs(ddx(traced)) + abs(ddy(traced)), 1e-5) : 1.0 / target.xy;
    return float4(faceColour(uv, footprint, incoming, normal), 1.0);
}

// One direction of a Gaussian, tone.w pixels in sigma.
float4 blurred(float2 position, int2 along)
{
    int reach = min(int(ceil(2.5 * tone.w)), 32);
    int2 size = int2(target.xy);
    float3 sum = 0;
    float total = 0;
    for (int i = -reach; i <= reach; ++i)
    {
        float weight = exp(-0.5 * float(i * i) / (tone.w * tone.w));
        sum += weight * source.Load(int3(clamp(int2(position) + i * along, int2(0, 0), size - 1), 0)).rgb;
        total += weight;
    }
    return float4(sum / total, 1.0);
}

[shader("fragment")]
float4 bloomAcrossMain(float4 position : SV_Position) : SV_Target
{
    return blurred(position.xy, int2(1, 0));
}

[shader("fragment")]
float4 bloomDownMain(float4 position : SV_Position) : SV_Target
{
    return blurred(position.xy, int2(0, 1));
}

float4 screenPixel(float4 position, bool magnified)
{
    // Traced before any branch, because the derivatives need every pixel.
    float3 incoming, normal;
    float2 traced = phosphorPoint(position.xy, incoming, normal);
    bool curved = glass.z > 0.5;
    float2 uv = curved ? traced : position.xy / target.xy;
    float2 footprint = curved ? max(abs(ddx(traced)) + abs(ddy(traced)), 1e-5) : 1.0 / target.xy;

    if (target.z > 0.5)
    {
        // With bloom the face has been worked out already, for the blur to be taken from. Only
        // under the magnifying glass is it worked out afresh, to come out sharp.
        float3 colour;
        if (tone.w <= 0.0)
            colour = faceColour(uv, footprint, incoming, normal);
        else
        {
            colour = magnified ? faceColour(uv, footprint, incoming, normal) : face.Load(int3(position.xy, 0)).rgb;
            colour = lerp(colour, spread.SampleLevel(linearClamp, position.xy / target.xy, 0).rgb, bloomShare);
        }
        if (tone.x > 0.5)
            return float4(colour, 1.0);
        if (tone.y > 1.5)
            colour = pbrNeutral(max(colour, 0.0));
        else if (tone.y > 0.5)
        {
            // Reinhard's curve, taken from the brightest channel and applied to all three, so that
            // the hue stays as it was. tone.z is one over the square of the white point.
            float high = max(max(colour.r, colour.g), colour.b);
            colour *= (1.0 + high * tone.z) / (1.0 + max(high, 0.0));
        }
        float alpha = shadowAlpha(uv);
        return float4(linearToSrgb(colour) * alpha, alpha); // premultiplied
    }

    // CRT off: show the source region, scaled to the window, with any lettering over it.
    float2 at = crop.xy + position.xy / target.xy * crop.zw;
    float3 shown = 0;
    if (!(any(at < 0.0) || any(at >= sizes.xy) || any(abs(at - crop.xy - 0.5 * crop.zw) > 0.5 * crop.zw * edge.zw)))
        shown = source.SampleLevel(linearClamp, at / sizes.xy, 0).rgb;
    float4 lettering = caption.SampleLevel(linearClamp, position.xy / target.xy, 0);
    return float4(lerp(shown, lettering.rgb, lettering.a), 1);
}

// The picture. What the program draws over it is a separate pass: shaders/ui/overlay.slang.
[shader("fragment")]
float4 tubeMain(float4 position : SV_Position) : SV_Target
{
    // Under a magnifying glass each pixel shows what is a third as far from its middle. The
    // picture is worked out there afresh, so mask and lines come out sharp.
    bool magnified = length(position.xy - lens.xy) < lens.z;
    float4 shown = position;
    if (magnified)
        shown.xy = lens.xy + (position.xy - lens.xy) / 3.0;
    return screenPixel(shown, magnified);
}
