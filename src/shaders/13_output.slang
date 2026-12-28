// The final pass: what each pixel of the window shows.

// How solid the black around the picture still is: it clears with the distance from the face,
// worked out on the glass so that it follows the curve. As platform/windows/shadow.cpp, which
// carries it on beyond the window.
float shadowAlpha(float2 uv)
{
    const float reach = frame.edge.x; // mm
    if (reach <= 0.0)
        return 1.0;
    return 1.0 - smoothstep(0.0, reach, max(outsidePicture(uv), 0.0));
}

// Khronos PBR Neutral tone mapper, from github.com/KhronosGroup/ToneMapping (Apache-2.0 licence),
// rewritten from GLSL. Linear Rec. 709 in, 0 to 1 out.
float3 pbrNeutral(float3 colour)
{
    const float startCompression = 0.8 - 0.04;
    const float desaturation     = 0.15;
    const float low              = min(colour.r, min(colour.g, colour.b));

    colour -= low < 0.08 ? low - 6.25 * low * low : 0.04;

    const float peak = max(colour.r, max(colour.g, colour.b));

    if (peak < startCompression)
    {
        return colour;
    }

    const float d       = 1.0 - startCompression;
    const float newPeak = 1.0 - d * d / (peak + d - startCompression);
    colour *= newPeak / peak;

    const float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);

    return lerp(colour, newPeak.xxx, g);
}

// The light leaving the face at a point of it: phosphors, then the room on the glass.
float3 faceColour(float2 uv, float2 footprint, float3 incoming, float3 normal, float4 mask)
{
    const bool curved           = optics.glass.z > 0.5;
    const bool halationOn       = optics.glass.w > 0.5;
    const float refractiveIndex = optics.glass.y;

    const float brightness      = gun.power.z;
    const float glow            = gun.collapse.x; // of switching off
    const float gain            = gun.light.x;
    const float ambient         = optics.room.x;
    const float panoramaScale   = optics.room.y;
    const float transmission    = optics.room.z;
    const float albedo          = optics.room.w;

    bool onPicture = all(uv >= 0.0) && all(uv <= 1.0);

    float3 e = 0;
    if (brightness > 0.0)
    {
        e = tube(uv, footprint, mask);

        if (halationOn && onPicture)
        {
            e += second.SampleLevel(linearClamp, uv, 0).rgb;
        }

        e = impurity(e * screenGain(uv) * rollingScanGain(uv), uv);
    }

    if (glow > 0.0)
    {
        e += afterglow(uv) * slotMask(uv, footprint) * gain;
    }

    // The bezel hides what lies beyond its rounded corners.
    float shown = 1.0;
    if (optics.picture.z > 0.0 || screen.unit.w > 0.0)
    {
        float2 pixel = footprint * optics.picture.xy; // mm
        shown = saturate(0.5 - outsidePicture(uv) / max(pixel.x, pixel.y));
        e *= shown;
    }

    float3 colour = float3(dot(screen.toRed.rgb, e), dot(screen.toGreen.rgb, e), dot(screen.toBlue.rgb, e));

    // Room light: diffusely off the screen (in and out through the tint) ...
    if (onPicture)
    {
        colour += ambient * albedo * transmission * transmission * shown;
    }

    // ... and mirrored by the front surface. A dark room, the usual one, has nothing to mirror.
    if (panoramaScale > 0.0)
    {
        float cosIn = saturate(-dot(incoming, normal));
        float f0 = pow((refractiveIndex - 1.0) / (refractiveIndex + 1.0), 2.0);
        float fresnel = f0 + (1.0 - f0) * pow(1.0 - cosIn, 5.0);
        float3 mirrored = curved ? reflect(incoming, normal) : reflect(incoming, float3(0, 0, 1));
        colour += fresnel * roomRadiance(mirrored) * shown;
    }

    return colour;
}

// Bloom (emulated): the glow of a camera lens or an eye around bright spots, which fills the gaps
// of the mask before the tone curve, so that the curve works on something nearer the colour seen.
// Its size is set by the program (frame.tone.w) and its share is assumed.
static const float bloomShare = 0.5;

// Where on the glass an output pixel looks, and how much of the picture it covers. It takes
// derivatives, so every pixel has to call it, outside any branch.
void glassPoint(float2 pixel, out float2 uv, out float2 footprint, out float3 incoming, out float3 normal)
{
    const bool curved = optics.glass.z > 0.5;
    const float2 outputSize = frame.target.xy;
    float2 traced = phosphorPoint(pixel, incoming, normal);
    uv = curved ? traced : pixel / outputSize;
    footprint = curved ? max(abs(ddx(traced)) + abs(ddy(traced)), 1e-5) : 1.0 / outputSize;
}

// The mask at every output pixel, drawn only when the set or the window changes.
[shader("fragment")]
float4 fixedMaskMain(float4 position : SV_Position) : SV_Target
{
    float2 uv, footprint;
    float3 incoming, normal;
    glassPoint(position.xy, uv, footprint, incoming, normal);
    return screenMask(uv, footprint);
}

[shader("fragment")]
float4 faceMain(float4 position : SV_Position) : SV_Target
{
    float2 uv, footprint;
    float3 incoming, normal;
    glassPoint(position.xy, uv, footprint, incoming, normal);
    const float4 mask = fixedMask.Load(int3(position.xy, 0));
    return float4(faceColour(uv, footprint, incoming, normal, mask), 1.0);
}

// One direction of a Gaussian.
float4 blurred(float2 position, int2 along)
{
    const float bloomSigma = frame.tone.w; // output pixels
    int reach = min(int(ceil(2.5 * bloomSigma)), 32);
    int2 size = int2(frame.target.xy);
    float3 sum = 0;
    float total = 0;
    for (int i = -reach; i <= reach; ++i)
    {
        float weight = exp(-0.5 * float(i * i) / (bloomSigma * bloomSigma));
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
    const float2 outputSize = frame.target.xy;
    const bool crtEnabled = frame.target.z > 0.5;
    const bool linearOut = frame.tone.x > 0.5;
    const float toneMap = frame.tone.y; // 0: none, 1: Reinhard, 2: Khronos PBR Neutral
    const float invWhiteSquared = frame.tone.z;
    const float bloomSigma = frame.tone.w;

    // Traced before any branch, because the derivatives need every pixel.
    float2 uv, footprint;
    float3 incoming, normal;
    glassPoint(position.xy, uv, footprint, incoming, normal);

    if (crtEnabled)
    {
        // With bloom the face has been worked out already, for the blur to be taken from. Only
        // under the magnifying glass is it worked out afresh, to come out sharp.
        float3 colour;
        if (bloomSigma <= 0.0 || magnified)
        {
            // The stored mask is for the pixel drawn, so under the glass it is worked out here.
            float4 mask;
            if (magnified)
            {
                mask = screenMask(uv, footprint);
            }
            else
            {
                mask = fixedMask.Load(int3(position.xy, 0));
            }
            colour = faceColour(uv, footprint, incoming, normal, mask);
        }
        else
        {
            colour = face.Load(int3(position.xy, 0)).rgb;
        }
        if (bloomSigma > 0.0)
        {
            colour = lerp(colour, spread.SampleLevel(linearClamp, position.xy / outputSize, 0).rgb, bloomShare);
        }
        if (linearOut)
            return float4(colour, 1.0);
        if (toneMap > 1.5)
            colour = pbrNeutral(max(colour, 0.0));
        else if (toneMap > 0.5)
        {
            // Reinhard's curve, taken from the brightest channel and applied to all three, so that
            // the hue stays as it was. invWhiteSquared is one over the square of the white point.
            float high = max(max(colour.r, colour.g), colour.b);
            colour *= (1.0 + high * invWhiteSquared) / (1.0 + max(high, 0.0));
        }
        float alpha = shadowAlpha(uv);
        return float4(linearToSrgb(colour) * alpha, alpha); // premultiplied
    }

    // CRT off: show the source region, scaled to the window, with any lettering over it.
    const float2 cropOrigin = frame.crop.xy;
    const float2 cropSize = frame.crop.zw;
    const float2 sourceSize = frame.sizes.xy;
    const float2 kept = frame.edge.zw; // share of the region that is source
    float2 at = cropOrigin + position.xy / outputSize * cropSize;
    float3 shown = 0;
    if (!(any(at < 0.0) || any(at >= sourceSize) || any(abs(at - cropOrigin - 0.5 * cropSize) > 0.5 * cropSize * kept)))
        shown = source.SampleLevel(linearClamp, at / sourceSize, 0).rgb;
    float4 lettering = caption.SampleLevel(linearClamp, position.xy / outputSize, 0);
    return float4(lerp(shown, lettering.rgb, lettering.a), 1);
}

// The picture. What the program draws over it is a separate pass: shaders/ui/overlay.slang.
[shader("fragment")]
float4 tubeMain(float4 position : SV_Position) : SV_Target
{
    // Under a magnifying glass each pixel shows what is a third as far from its middle. The
    // picture is worked out there afresh, so mask and lines come out sharp.
    const float2 lensCentre = frame.lens.xy;
    const float lensRadius  = frame.lens.z;

    bool magnified = length(position.xy - lensCentre) < lensRadius;
    float4 shown = position;
    if (magnified)
    {
        shown.xy = lensCentre + (position.xy - lensCentre) / 3.0;
    }

    return screenPixel(shown, magnified);
}
