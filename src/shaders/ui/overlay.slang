// What the program draws over the tube's picture: the move and resize handles, the frames, the
// corner buttons, the hovered button's name and the magnifying glass's rim. Nothing to do with the
// simulated tube. It is blended on top, so everything here is premultiplied.

#include "../common.slang"

// Layout must match UiParams in platform/windows/ui_pass.cpp.
cbuffer UiParams : register(b0)
{
    float4 target; // output.xy, border width, self-test pattern
    float4 style;  // outline opacity, active zone, DPI scale, separate frames
    float4 state;  // the frame's opacity, the buttons', filling the screen, true size: 0 not to be had, 1 off, 2 on
    float4 lens;   // magnifying glass: centre.xy (output pixels), radius (0: none to show), its button is on
    float4 label;  // the hovered button's name: left, top, width, height (output pixels); width 0 for none
    float4 flags;  // benchmark figures on
    float4 chart;  // the benchmark's panel: left, top, width, height (output pixels); width 0 for none
};

Texture2D<float4> labelText    : register(t0); // the hovered button's name
Texture2D<float4> chartPicture : register(t1); // the benchmark's panel

[shader("vertex")]
float4 vsOverlay(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}

// Move / resize controls. The grip position must match main.cpp.
bool controls(float2 p, out float3 colour)
{
    // With a separate source frame (green), this output frame is yellow.
    const float3 orange = style.w > 0.5 ? float3(1.0, 0.9, 0.0) : float3(1.0, 0.6, 0.0);
    const float3 active = float3(1.0, 0.95, 0.6);
    float2 size = target.xy;
    float s = style.z;
    int zone = int(style.y);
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

    // Move grip: a tab near the top with three rows of dots. There is nowhere to move a full screen to.
    const bool fillsScreen = state.z > 0.5;
    const bool atTrueSize = state.w > 1.5;
    float2 grip = float2(fromMiddle.x, abs(p.y - 26 * s));
    if (!fillsScreen && grip.x < 48 * s && grip.y < 12 * s)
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
    // The resize handles, where the picture can be sized by hand; the thin outline either way.
    const bool sizable = !fillsScreen && !atTrueSize;
    if ((sizable && (corner || bar)) || nearest < 2 * s)
        return true;

    // A dark line inside the outline keeps it visible on orange content.
    colour = float3(0, 0, 0);
    return nearest < 3 * s;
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
    bool leaving = state.z > 0.5;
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
    float scale = style.z;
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
        if (i == 2 && state.w < 0.5) // true size: grey when there is none to be had,
            ink = float3(0.3, 0.3, 0.3);
        // True size, full screen, the magnifying glass and the bug are lit while on.
        if ((i == 2 && state.w > 1.5) || (i == 1 && state.z > 0.5) || (i == 10 && lens.w > 0.5) || (i == 11 && flags.x > 0.5))
        {
            ink = float3(1.0, 1.0, 0.6);
            back = float3(0.42, 0.36, 0.0);
        }
        float3 colour = lerp(back, ink, mark);
        pixel = lerp(pixel, float4(colour, 1.0), disc * state.y);
    }
    // The name of the button under the pointer, its dots kept square and sharp.
    float2 at = position - label.xy;
    if (label.z > 0.0 && all(at >= 0.0) && all(at < label.zw))
    {
        uint w, h;
        labelText.GetDimensions(w, h);
        float3 colour = labelText.Load(int3(at / label.zw * float2(w, h), 0)).rgb;
        pixel = lerp(pixel, float4(colour, 1.0), state.y);
    }
    return pixel;
}

// What is drawn, as premultiplied sRGB values.
float4 marks(float4 position)
{
    // The test pattern and the move mode's border belong to the picture, so under the glass they
    // are magnified with it.
    float fromLens = length(position.xy - lens.xy);
    float2 shown = fromLens < lens.z ? lens.xy + (position.xy - lens.xy) / 3.0 : position.xy;
    float4 pixel = 0; // nothing drawn yet
    float2 inset = min(shown, target.xy - shown);
    if (target.w > 0.5)
        pixel = float4(1, 0, 1, 1);
    else if (min(inset.x, inset.y) < target.z)
        pixel = float4(1.0, 0.6, 0.0, 1);
    if (target.w > 0.5)
        return pixel;

    if (lens.z > 0.0) // the glass's rim
        pixel = lerp(pixel, float4(1.0, 0.9, 0.0, 1.0), saturate(1.5 * style.z - abs(fromLens - lens.z) + 0.5));
    float3 control = float3(0, 0, 0);
    if (style.x > 0.0 && controls(position.xy, control))
        pixel = lerp(pixel, float4(control, 1.0), style.x);
    inset = min(position.xy, target.xy - position.xy);
    if (style.w > 0.5 && min(inset.x, inset.y) < 2.0 * style.z)
        pixel = lerp(pixel, float4(1.0, 0.9, 0.0, 1.0), state.x);
    if (state.y > 0.0)
        pixel = cornerButtons(position.xy, pixel);
    float2 at = position.xy - chart.xy;
    if (chart.z > 0.0 && all(at >= 0.0) && all(at < chart.zw))
    {
        uint w, h;
        chartPicture.GetDimensions(w, h);
        float4 dot = chartPicture.Load(int3(at / chart.zw * float2(w, h), 0));
        pixel = lerp(pixel, float4(dot.rgb, 1.0), dot.a); // clear between its parts
    }
    return pixel;
}

// The target is sRGB and takes linear light, so the values are decoded. It blends in linear light.
[shader("fragment")]
float4 overlayMain(float4 position : SV_Position) : SV_Target
{
    const float4 pixel = marks(position);
    if (pixel.a <= 0.0)
    {
        return 0;
    }
    return float4(srgbToLinear(pixel.rgb / pixel.a) * pixel.a, pixel.a);
}
