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
    // ... and mirrored by the front surface.
    float cosIn = saturate(-dot(incoming, normal));
    float f0 = pow((glass.y - 1.0) / (glass.y + 1.0), 2.0);
    float fresnel = f0 + (1.0 - f0) * pow(1.0 - cosIn, 5.0);
    float3 mirrored = curved ? reflect(incoming, normal) : reflect(incoming, float3(0, 0, 1));
    colour += fresnel * roomRadiance(mirrored);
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

    if (target.w > 0.5)
        return float4(1, 0, 1, 1);

    float2 inset = min(position.xy, target.xy - position.xy);
    if (min(inset.x, inset.y) < target.z)
        return float4(1.0, 0.6, 0.0, 1);
    if (ui.w > 0.5)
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

// The buttons along the top, coming and going with the mouse: from the right, close, full screen, true size and help;
// the next input, the next signal and source, which is dragged onto what is to be shown; and the
// next TV unit. From the left, screenshot and the folder they are saved in. Each is on a dark
// disc, p being in units from its centre.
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

// A screen on a stand.
float monitorSymbol(float2 p, float scale)
{
    float2 d = abs(p - float2(0.0, -1.5)) - float2(8.0, 5.5);
    float frame = saturate((1.1 - abs(max(d.x, d.y))) * scale + 0.5);
    float neck = saturate((1.1 - abs(p.x)) * scale + 0.5) * saturate((p.y - 4.0) * scale + 0.5)
        * saturate((8.0 - p.y) * scale + 0.5);
    float foot = saturate((1.1 - abs(p.y - 8.0)) * scale + 0.5) * saturate((5.0 - abs(p.x)) * scale + 0.5);
    return max(frame, max(neck, foot));
}

// A filled box, its edges a screen pixel soft.
float plugBox(float2 p, float2 centre, float2 halves, float scale)
{
    float2 d = abs(p - centre) - halves;
    return saturate(-max(d.x, d.y) * scale + 0.5);
}

// An S-Video socket, for the input: the shell, its key, the four pins and the guide block.
float socketSymbol(float2 p, float scale)
{
    float shell = saturate((1.1 - abs(length(p) - 9.2)) * scale + 0.5);
    float key = plugBox(p, float2(0.0, -6.6), float2(1.3, 2.0), scale);
    float block = plugBox(p, float2(0.0, 5.3), float2(2.6, 1.0), scale);
    float2 q = float2(abs(p.x), p.y); // the pins match left and right
    float pins = saturate((1.6 - min(length(q - float2(2.6, -2.6)), length(q - float2(4.6, 1.0)))) * scale + 0.5);
    return max(max(shell, key), max(block, pins));
}

// A magnifying glass: the lens and its handle.
float lensSymbol(float2 p, float scale)
{
    float rim = abs(length(p - float2(-2.0, -2.0)) - 6.0);
    float along = clamp((p.x + p.y - 5.0) / 10.0, 0.0, 1.0);
    float handle = length(p - 2.5 - along * 5.0);
    return saturate((1.2 - min(rim, handle)) * scale + 0.5);
}

float stroke(float2 p, float2 from, float2 to)
{
    float2 along = to - from;
    return length(p - from - along * saturate(dot(p - from, along) / dot(along, along)));
}

// A bug, for the benchmark figures: head, feelers, a back parted down the middle and six legs.
float bugSymbol(float2 p, float scale)
{
    float2 q = float2(abs(p.x), p.y); // both sides alike
    float back = saturate((4.6 - stroke(p, float2(0.0, -0.5), float2(0.0, 3.5))) * scale + 0.5);
    back *= saturate((abs(p.x) - 0.6) * scale + 0.5);
    float head = saturate((2.8 - length(p - float2(0.0, -6.0))) * scale + 0.5);
    float thin = min(stroke(q, float2(1.5, -8.0), float2(4.0, -10.0)), stroke(q, float2(4.0, -1.0), float2(8.5, -3.5)));
    thin = min(thin, min(stroke(q, float2(4.0, 1.5), float2(9.0, 1.5)), stroke(q, float2(4.0, 4.0), float2(8.5, 7.5))));
    return max(max(back, head), saturate((0.9 - thin) * scale + 0.5));
}

// A square wave, for the signal.
float waveSymbol(float2 p, float scale)
{
    float low = plugBox(p, float2(-6.5, 4.0), float2(2.5, 1.0), scale);
    float rise = plugBox(p, float2(-4.0, 0.0), float2(1.0, 5.0), scale);
    float high = plugBox(p, float2(0.0, -4.0), float2(5.0, 1.0), scale);
    float fall = plugBox(p, float2(4.0, 0.0), float2(1.0, 5.0), scale);
    float after = plugBox(p, float2(6.5, 4.0), float2(2.5, 1.0), scale);
    return max(max(low, rise), max(high, max(fall, after)));
}

// A folder: the outline of its body with the tab standing on the left.
float folderSymbol(float2 p, float scale)
{
    float body = plugBox(p, float2(0.0, 1.5), float2(8.0, 5.5), scale);
    float hollow = plugBox(p, float2(0.0, 2.25), float2(6.2, 3.0), scale);
    float tab = plugBox(p, float2(-4.5, -5.0), float2(3.5, 1.5), scale);
    return max(body * (1.0 - hollow), tab);
}

// Four corner brackets: at the corners to fill the screen, turned inward to leave it.
float fullSymbol(float2 p, float scale)
{
    float2 q = abs(p); // one corner drawn, all four had
    bool leaving = trail.w > 0.5;
    float2 corner = leaving ? float2(3.0, 3.0) : float2(7.0, 7.0);
    float2 along = leaving ? float2(5.0, 3.0) : float2(5.0, 7.0);
    float level = plugBox(q, along, float2(3.0, 1.0), scale);
    float upright = plugBox(q, along.yx, float2(1.0, 3.0), scale);
    return max(plugBox(q, corner, float2(1.0, 1.0), scale), max(level, upright));
}

// True size: the full screen brackets set wider, with 1:1 between them.
float trueSymbol(float2 p, float scale)
{
    float2 q = abs(p);
    float brackets = max(plugBox(q, float2(7.5, 9.0), float2(2.0, 0.8), scale),
                         plugBox(q, float2(8.7, 7.3), float2(0.8, 2.5), scale));
    float ones = plugBox(float2(q.x, p.y), float2(4.0, 0.0), float2(0.8, 4.0), scale);
    float flags = max(plugBox(p, float2(-5.0, -3.2), float2(0.8, 0.8), scale),
                      plugBox(p, float2(3.0, -3.2), float2(0.8, 0.8), scale));
    float colon = plugBox(float2(p.x, q.y), float2(0.0, 2.0), float2(0.9, 0.9), scale);
    return max(max(brackets, colon), max(ones, flags));
}

float4 cornerButtons(float2 position, float4 pixel)
{
    float scale = ui.z;
    for (int i = 0; i < 12; ++i)
    {
        // Eight count in from the right; camera, folder, magnifying glass and bug from the left.
        // The groups on the right stand a little apart.
        float gap = i == 7 ? 24.0 : i >= 4 ? 12.0 : 0.0;
        float across = i < 8 ? target.x - (28.0 + 34.0 * i + gap) * scale : (28.0 + 34.0 * (i - 8)) * scale;
        float2 p = (position - float2(across, 28.0 * scale)) / scale;
        float disc = saturate((14.0 - length(p)) * scale + 0.5);
        if (disc <= 0.0)
            continue;
        float mark = i == 0 ? powerSymbol(p, scale) : i == 1 ? fullSymbol(p, scale)
            : i == 2 ? trueSymbol(p, scale) : i == 3 ? helpSymbol(p, scale)
            : i == 4 ? socketSymbol(p, scale) : i == 5 ? waveSymbol(p, scale)
            : i == 6 ? sourceSymbol(p, scale) : i == 7 ? monitorSymbol(p, scale)
            : i == 8 ? cameraSymbol(p, scale) : i == 9 ? folderSymbol(p, scale)
            : i == 10 ? lensSymbol(p, scale) : bugSymbol(p, scale);
        float3 ink = float3(1.0, 0.9, 0.0);
        float3 back = float3(0.06, 0.06, 0.06);
        if (i == 2 && tuning.w < 0.5) // true size: grey when there is none to be had,
            ink = float3(0.3, 0.3, 0.3);
        // True size, full screen, the magnifying glass and the bug are lit while on.
        if ((i == 2 && tuning.w > 1.5) || (i == 1 && trail.w > 0.5) || (i == 10 && lens.w > 0.5) || (i == 11 && colourError.w > 0.5))
        {
            ink = float3(1.0, 1.0, 0.6);
            back = float3(0.42, 0.36, 0.0);
        }
        float3 colour = lerp(back, ink, mark);
        pixel = lerp(pixel, float4(colour, 1.0), disc * edge.y);
    }
    // The name of the button under the pointer, its dots kept square and sharp.
    float2 at = position - label.xy;
    if (label.z > 0.0 && all(at >= 0.0) && all(at < label.zw))
    {
        uint w, h;
        labelText.GetDimensions(w, h);
        float3 colour = labelText.Load(int3(at / label.zw * float2(w, h), 0)).rgb;
        pixel = lerp(pixel, float4(colour, 1.0), edge.y);
    }
    return pixel;
}

// The picture, with the yellow output frame laid over its edge when the frames are separate.
[shader("fragment")]
float4 tubeMain(float4 position : SV_Position) : SV_Target
{
    // Under the magnifying glass each pixel shows what is a third as far from its middle. The
    // picture is worked out there afresh, so mask and lines come out sharp.
    float fromLens = length(position.xy - lens.xy);
    float4 shown = position;
    if (fromLens < lens.z)
        shown.xy = lens.xy + (position.xy - lens.xy) / 3.0;
    float4 pixel = screenPixel(shown, fromLens < lens.z);
    if (lens.z > 0.0 && target.w < 0.5) // its rim
        pixel = lerp(pixel, float4(1.0, 0.9, 0.0, 1.0), saturate(1.5 * ui.z - abs(fromLens - lens.z) + 0.5));
    float3 control = float3(0, 0, 0);
    if (ui.x > 0.0 && target.w < 0.5 && controls(position.xy, control))
        pixel = lerp(pixel, float4(control, 1.0), ui.x);
    float2 inset = min(position.xy, target.xy - position.xy);
    if (bands.z > 0.5 && min(inset.x, inset.y) < 2.0 * ui.z && target.w < 0.5)
        pixel = lerp(pixel, float4(1.0, 0.9, 0.0, 1.0), bands.w);
    if (edge.y > 0.0 && target.w < 0.5)
        pixel = cornerButtons(position.xy, pixel);
    return pixel;
}
