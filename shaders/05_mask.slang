// The slot mask and phosphor stripes, as seen by one screen pixel. Used by 10_screen.slang.

// ---- Pass 3: scanlines, slot mask and colour, integrated over each screen pixel. ----

// A pulse train (lit from start for width, every period) at x, seen through a Gaussian
// pixel aperture (sigma half a screen pixel). step is one screen pixel in the same units as
// x. The Gaussian removes detail the display would alias into moire, and because it is
// never negative it neither rings below black nor changes the average brightness.
float3 pulses(float x, float3 start, float width, float period, float step)
{
    float duty = width / period;
    float3 sum = duty;
    for (int k = 1; k <= 8; ++k)
    {
        float cycles = k * step / period; // per screen pixel; 0.5 is the most it can show
        float keep = exp(-4.93 * cycles * cycles); // exp(-2 (pi * 0.5 * cycles)^2)
        float amplitude = 2.0 / (3.14159265 * k) * sin(3.14159265 * k * duty);
        sum += keep * amplitude * cos(6.2831853 * k / period * (x - start - 0.5 * width));
    }
    return sum;
}

// The staggered slot mask at one screen pixel, per colour.
float3 slotMask(float2 uv, float2 footprint)
{
    float2 at = uv * mask.xy; // triads and slot periods
    float2 step = footprint * mask.xy;
    float fill = mask.z;
    float slot = mask.w;
    float evenRows = pulses(at.y, float3(0.0), slot, 1.0, step.y).x;
    float oddRows = pulses(at.y, float3(0.5), slot, 1.0, step.y).x;
    float3 start = float3(0.0, 1.0, 2.0) / 3.0 + (1.0 - fill) / 6.0;
    return max(pulses(at.x, start, fill / 3.0, 2.0, step.x) * evenRows +
               pulses(at.x, start + 1.0, fill / 3.0, 2.0, step.x) * oddRows, 0.0);
}
