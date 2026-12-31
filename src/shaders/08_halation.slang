// Halation: light bouncing inside the faceplate and landing back on the phosphor.

#define HALO_KERNEL_SCALE 1024.0 // as kHaloKernelScale in core/frame_params.h

// ---- Halation: emission at low resolution, convolved with the glass's ring kernel. ----

float3 maskMean()
{
    const float gain = gun.light.x;
    return float3(maskOpen() * gain);
}

// Target: the halation image (optics.halation.xy) over the picture. Input: beam current per scanline.
[shader("fragment")]
float4 haloEmissionMain(float4 position : SV_Position) : SV_Target
{
    const float2 haloSize = optics.halation.xy;
    int2 texel = int2(position.xy);
    float3 sum = 0;

    for (int n = 0; n < 4; ++n)
    {
        for (int k = 0; k < 8; ++k)
        {
            float2 at = raster((float2(texel) + float2((k + 0.5) / 8.0, (n + 0.5) / 4.0)) / haloSize);
            if (all(at >= 0.0) && all(at <= 1.0))
            {
                sum += source.SampleLevel(linearClamp, at, 0).rgb;
            }
        }
    }

    // The glow comes from where the beams land, and only as the sweep lights it.
    const float2 uv = (float2(texel) + 0.5) / haloSize;
    return float4(impurity(sum / 32.0, uv) * rollingScanGain(uv) * maskMean(), 1);
}

// The blur's arithmetic is in half precision where the card has it: haloMainHalf is this built with
// ENABLE_HALF_PRECISION. Each row is summed so, and the rows are added up in full, where a long sum
// of small terms would lose too much of them.
//
// The emission is taken in blocks of two by two texels, with one bilinear sample for each. The
// kernel image holds, for the block at each offset from the pixel: where between the four to sample
// (x, y, as shares of a texel) and their weight together (z). Placed so, the four get the right
// weight across and down, though not exactly each: the kernel is smooth enough for that.
[shader("fragment")]
float4 haloMain(float4 position : SV_Position) : SV_Target
{
    const int2 texel    = int2(position.xy);
    const int2 haloSize = int2(optics.halation.xy);
    const int radius    = int(optics.halation.z);

    // The blocks with a texel on the image: beyond it there is no light.
    const int2 first = max((radius - texel) / 2, int2(0, 0));
    const int2 last  = min((haloSize - 1 - texel + radius) / 2, int2(radius, radius));

    float3 sum = 0; // in full even where row is half: see above

    [loop] 
    for (int j = first.y; j <= last.y; ++j)
    {
        const int top = texel.y - radius + 2 * j;
        real3 row     = real(0);

        [loop] 
        for (int i = first.x; i <= last.x; ++i)
        {
            const int left     = texel.x - radius + 2 * i;
            const float4 block = second.Load(int3(i, j, 0));
            float2 between     = block.xy;
            float weight       = block.z;

            // Over an edge, only the texel on the image counts.
            if (left < 0)                    
            { 
                weight *= between.x;       
                between.x = 1.0; 
            }
            else if (left + 1 >= haloSize.x) 
            {
                weight *= 1.0 - between.x; 
                between.x = 0.0; 
            }

            if (top < 0)                     
            { 
                weight *= between.y;       
                between.y = 1.0; 
            }
            else if (top + 1 >= haloSize.y)  
            { 
                weight *= 1.0 - between.y; 
                between.y = 0.0; 
            }

            const float2 at = (float2(left, top) + 0.5 + between) / float2(haloSize);
            row += real(weight) * real3(source.SampleLevel(linearClamp, at, 0).rgb);
        }
        sum += row;
    }

    // The kernel is stored enlarged, to keep its small values within a half's normal range.
    return float4(sum / HALO_KERNEL_SCALE, 1);
}
