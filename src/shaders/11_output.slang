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

// Switching off: the current no signal asks for, landing wherever the dying scans still put it. That
// is the raster, spread by how far the beam is out of focus: a rounded rectangle, which is the whole
// picture to begin with and a disc once the scans have stopped. The same current over less screen is
// brighter. White over a full raster is 1.
float3 afterglow(float2 uv)
{
    const float2 pictureSize = optics.picture.xy; // mm
    const float2 rasterSize = gun.power.xy;
    const float rasterHeight = gun.power.y;
    const float glow = gun.collapse.x;
    const float beamSpread = gun.collapse.y; // mm
    const float beamsApart = gun.collapse.z; // mm

    float2 p = (uv - 0.5) * pictureSize; // mm
    float2 half_ = 0.5 * rasterSize * pictureSize;
    float radius = beamSpread, soft = 0.4 + 0.6 * radius;

    // Red to one side, blue to the other.
    float3 inside;
    for (int beam = 0; beam < 3; ++beam)
    {
        float2 q = abs(p + float2((1 - beam) * beamsApart, 0)) - half_;
        float outside = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
        inside[beam] = 1.0 - smoothstep(-soft, soft, outside);
    }
    float area = 4.0 * half_.x * half_.y + 4.0 * radius * (half_.x + half_.y) + PI * radius * radius;
    float share = pictureSize.x * pictureSize.y / area;
    float3 light_ = glow * share * inside;

    // With the blanking gone too, the lines the beam flies back up show across the raster.
    float retrace = 0.85 + 1.2 * pow(max(cos(TWO_PI * 20.0 * (uv.y - 0.5 + 0.04 * (uv.x - 0.5))), 0.0), 12.0);
    light_ *= lerp(1.0, retrace, smoothstep(0.5, 0.9, rasterHeight));

    // Some of it is carried through the glass, a bluish glow round a small patch.
    float2 wide = half_ + radius + 8.0;
    light_ += min(glow * share, 16.0) * 0.004 * exp(-dot(p / wide, p / wide)) * float3(0.55, 0.7, 1.0);

    return min(light_, 16.0); // a phosphor gives only so much
}

// The light leaving the face at a point of it: phosphors, then the room on the glass.
float3 faceColour(float2 uv, float2 footprint, float3 incoming, float3 normal, float4 mask)
{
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

    }

    if (glow > 0.0)
    {
        e += afterglow(uv) * gun.white.rgb * slotMask(uv, footprint) * gain;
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
        float3 mirrored = reflect(incoming, normal);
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
    // A faceplate shown flat mirrors the room as a flat one does.
    if (!curved)
    {
        normal = float3(0, 0, 1);
    }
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

// One direction of a Gaussian. Neighbouring texels are taken two at a time, with one bilinear
// sample placed between them to give each its weight; past the edge the sampler repeats it.
float4 blurred(float2 position, int2 along)
{
    const float bloomSigma = frame.tone.w; // output pixels
    const int reach        = min(int(ceil(2.5 * bloomSigma)), 32);
    const float falloff    = -0.5 / (bloomSigma * bloomSigma);
    const float2 size      = frame.target.xy;

    float3 sum  = 0;
    float total = 0;
    for (int i = -reach; i <= reach; i += 2)
    {
        const float first  = exp(falloff * float(i * i));
        const float next   = i < reach ? exp(falloff * float((i + 1) * (i + 1))) : 0.0; // the last is alone
        const float weight = first + next;
        const float2 at    = position + float2(along) * (i + next / weight);
        sum += weight * source.SampleLevel(linearClamp, at / size, 0).rgb;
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
    const bool linearOut    = frame.tone.x > 0.5;
    const float bloomSigma  = frame.tone.w;

    // Traced before any branch, because the derivatives need every pixel.
    float2 uv, footprint;
    float3 incoming, normal;
    glassPoint(position.xy, uv, footprint, incoming, normal);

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

    // Mix bloom
    if (bloomSigma > 0.0)
    {
        colour = lerp(colour, spread.SampleLevel(linearClamp, position.xy / outputSize, 0).rgb, bloomShare);
    }

    // Raw linear (HDR) vs. tone-mapped (LDR) output
    if (linearOut)
    {
        return float4(colour, 1.0);
    }
    else
    {
        colour = pbrNeutral(max(colour, 0.0));
    }

    float alpha = shadowAlpha(uv);

    // The target is sRGB, so it encodes what is returned. Windows wants the encoded colour
    // premultiplied, which only differs from that where the pixel is partly clear.
    if (alpha < 1.0)
    {
        colour = srgbToLinear(linearToSrgb(colour) * alpha);
    }

    return float4(colour, alpha);
}

// The position in the picture that a pixel shows. Under a magnifying glass each pixel shows what is
// a third as far from its middle.
float4 lensPosition(float4 position, out bool magnified)
{
    const float2 lensCentre = frame.lens.xy;
    const float lensRadius  = frame.lens.z;

    magnified = length(position.xy - lensCentre) < lensRadius;
    if (magnified)
    {
        position.xy = lensCentre + (position.xy - lensCentre) / 3.0;
    }

    return position;
}

// The picture. What the program draws over it is a separate pass: shaders/ui/overlay.slang.
[shader("fragment")]
float4 tubeMain(float4 position : SV_Position) : SV_Target
{
    // The picture under the glass is worked out there afresh, so mask and lines come out sharp.
    bool magnified;
    const float4 shown = lensPosition(position, magnified);

    return screenPixel(shown, magnified);
}

// In place of tubeMain with the CRT effect off: the source region, scaled to the window, with any
// lettering over it.
[shader("fragment")]
float4 tubeMainDisabled(float4 position : SV_Position) : SV_Target
{
    bool magnified;
    const float2 pixel      = lensPosition(position, magnified).xy;
    const float2 outputSize = frame.target.xy;
    const float2 cropOrigin = frame.crop.xy;
    const float2 cropSize   = frame.crop.zw;
    const float2 sourceSize = frame.sizes.xy;
    const float2 kept       = frame.edge.zw; // share of the region that is source
    const float2 at         = cropOrigin + pixel / outputSize * cropSize;

    float3 shown = 0;
    if (!(any(at < 0.0) || any(at >= sourceSize) || any(abs(at - cropOrigin - 0.5 * cropSize) > 0.5 * cropSize * kept)))
    {
        shown = source.SampleLevel(linearClamp, at / sourceSize, 0).rgb;
    }

    const float4 lettering = caption.SampleLevel(linearClamp, pixel / outputSize, 0);

    // Both are sRGB values, and the target encodes what is returned.
    return float4(srgbToLinear(lerp(shown, lettering.rgb, lettering.a)), 1);
}
