// Screen glow (emulated): the light the picture casts on what is around the set, when the program
// fills the screen and the rest of it is black. The surround is not modelled: it is taken as a matt
// surface all round the opening, lit by the face as if standing a little way back from it. Both
// figures below are assumed, and were chosen by eye.

static const float surroundReflectance = 0.4;
static const float surroundStandOff    = 0.12; // of the picture's width

// The face as a grid of patches, each giving its average light.
static const int2 surroundPatches = int2(16, 12); // as kSurroundColumns and kSurroundRows in core/frame_params.h

// Target the grid. Input: the halation's emission image, ten texels to a patch each way, taken four
// at a time.
[shader("fragment")]
float4 surroundGridMain(float4 position : SV_Position) : SV_Target
{
    const float2 patch = floor(position.xy);
    float3 sum = 0;

    for (int y = 0; y < 5; ++y)
    {
        for (int x = 0; x < 5; ++x)
        {
            const float2 uv = (patch + (float2(x, y) + 0.5) / 5.0) / float2(surroundPatches);
            sum += source.SampleLevel(linearClamp, uv, 0).rgb;
        }
    }

    return float4(sum / 25.0, 1);
}

// Target the whole monitor, at a fraction of its size. Input: the grid.
[shader("fragment")]
float4 surroundMain(float4 position : SV_Position) : SV_Target
{
    const float2 pictureSize = optics.picture.xy;                                  // mm
    const float2 uv          = frame.surround.xy + position.xy * frame.surround.zw; // on the picture
    const float2 step        = frame.surround.zw * pictureSize;                    // mm to a pixel
    const float brightness   = gun.power.z;

    // Well inside, the picture's window covers it.
    if (brightness <= 0.0 || outsidePicture(uv) < -2.0 * max(step.x, step.y))
    {
        return float4(0, 0, 0, 1);
    }

    const float2 at        = (uv - 0.5) * pictureSize; // mm from the middle
    const float2 patchSize = pictureSize / float2(surroundPatches);
    const float height     = surroundStandOff * pictureSize.x;
    float3 e               = 0;

    for (int y = 0; y < surroundPatches.y; ++y)
    {
        for (int x = 0; x < surroundPatches.x; ++x)
        {
            const float2 to    = (float2(x, y) + 0.5) * patchSize - 0.5 * pictureSize - at;
            const float spread = dot(to, to) + height * height;
            e += second.Load(int3(x, y, 0)).rgb / (spread * spread);
        }
    }
    e *= surroundReflectance * height * height * patchSize.x * patchSize.y / PI;

    const float3 colour = float3(dot(screen.toRed.rgb, e), dot(screen.toGreen.rgb, e), dot(screen.toBlue.rgb, e));

    // Dithered, as so slow a fade would otherwise show its steps.
    const float3 encoded = linearToSrgb(colour) + (hash(float3(position.xy, 5.0)) - 0.5) / 255.0;

    return float4(srgbToLinear(saturate(encoded)), 1);
}
