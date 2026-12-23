// The mask and phosphors, as seen by one screen pixel. Used by 10_screen.slang.

// ---- Pass 3: scanlines, slot mask and colour, integrated over each screen pixel. ----

// A pulse train (lit from start for width, every period) at x, seen through a Gaussian
// pixel aperture (sigma half a screen pixel). step is one screen pixel in the same units as
// x. The Gaussian removes detail the display would alias into moire, and because it is
// never negative it neither rings below black nor changes the average brightness.
float3 pulses(float x, float3 start, float width, float period, float step)
{
    float duty = width / period;
    float3 sum = duty;
    // As many harmonics as a screen pixel can show, which is more the more the mask is
    // magnified; never fewer than eight, nor so many as to be slow.
    int harmonics = int(clamp(ceil(period / step), 8.0, 40.0));
    [loop] for (int k = 1; k <= harmonics; ++k)
    {
        float cycles = k * step / period; // per screen pixel; 0.5 is the most it can show
        float keep = exp(-4.93 * cycles * cycles); // exp(-2 (pi * 0.5 * cycles)^2)
        float amplitude = 2.0 / (3.14159265 * k) * sin(3.14159265 * k * duty);
        sum += keep * amplitude * cos(6.2831853 * k / period * (x - start - 0.5 * width));
    }
    return sum;
}

// Unbroken vertical stripes, as in a Trinitron.
float3 grille(float2 at, float2 step)
{
    float fill = mask.z;
    float3 start = float3(0.0, 1.0, 2.0) / 3.0 + (1.0 - fill) / 6.0;
    return max(pulses(at.x, start, fill / 3.0, 1.0, step.x), 0.0);
}

// 2 J1(x) / x, the transform of a round dot, by its series. Good to the x used here.
float disc(float x)
{
    float q = 0.25 * x * x, term = 1.0, sum = 1.0;
    for (int m = 1; m <= 8; ++m)
    {
        term *= -q / (m * (m + 1));
        sum += term;
    }
    return sum;
}

// Round dots in triangles: each colour on a hexagonal lattice whose spacing is the pitch,
// summed as waves so that detail the display cannot show fades out instead of aliasing.
float3 dots(float2 at, float2 step)
{
    float radius = mask.z / (2.0 * 1.7320508);
    float mean = 3.14159265 * radius * radius / 0.8660254;
    float unit = 6.2831853 / 0.8660254; // length of the shortest wave vector
    float2 first = unit * float2(0.8660254, -0.5), second = unit * float2(0.0, 1.0);
    // One of each opposite pair of the three nearest rings of wave vectors.
    static const int2 waves[9] = { int2(1, 0), int2(0, 1), int2(1, 1), int2(1, -1), int2(2, 1),
                                   int2(1, 2), int2(2, 0), int2(0, 2), int2(2, 2) };
    float3 sum = 1.0;
    for (int i = 0; i < 9; ++i)
    {
        float2 wave = waves[i].x * first + waves[i].y * second;
        float2 cycles = wave * step / 6.2831853;
        float weight = 2.0 * exp(-4.93 * dot(cycles, cycles)) * disc(length(wave) * radius);
        float shift = dot(wave, float2(0.5, 0.28867513)); // from one colour to the next
        sum += weight * cos(dot(wave, at) - shift * float3(0.0, 1.0, 2.0));
    }
    return max(mean * sum, 0.0);
}

// A strip of each slot, from `left` across and `wide` (in triads), `tall` high (in slot periods).
// The columns of one triad and the next are half a slot out of step.
float3 slotStrip(float2 at, float2 step, float3 left, float wide, float tall)
{
    float shorter = 0.5 * (mask.w - tall); // taken off each end, so that the middle stays put
    float evenRows = pulses(at.y, float3(shorter), tall, 1.0, step.y).x;
    float oddRows = pulses(at.y, float3(0.5 + shorter), tall, 1.0, step.y).x;
    return pulses(at.x, left, wide, 2.0, step.x) * evenRows +
           pulses(at.x, left + 1.0, wide, 2.0, step.x) * oddRows;
}

// The staggered slot mask.
float3 slots(float2 at, float2 step)
{
    float fill = mask.z;
    float slot = mask.w;
    float wide = fill / 3.0;
    float3 start = float3(0.0, 1.0, 2.0) / 3.0 + (1.0 - fill) / 6.0;
    float radius = slotEnds.x * wide / 2.0; // of the corners, in triads
    // A corner smaller than a screen pixel cannot be seen: square ends then, shortened to pass as
    // much light, and no extra work.
    if (radius <= step.x)
        return max(slotStrip(at, step, start, wide, slot - 0.8584 * radius * radius * slotEnds.y / wide), 0.0);
    // Rounded ends, as a middle strip and two narrower ones down each side, each as long as the
    // round end is on average across it, so that the lit area is exactly right.
    float3 sum = slotStrip(at, step, start + radius, wide - 2.0 * radius, slot);
    float cuts[2] = { 0.0434, 0.3858 }; // of the radius
    for (int i = 0; i < 2; ++i)
    {
        float tall = slot - 2.0 * cuts[i] * radius * slotEnds.y;
        float in_ = radius * (0.5 - 0.5 * i); // from the slot's edge
        sum += slotStrip(at, step, start + in_, radius / 2.0, tall) +
               slotStrip(at, step, start + wide - in_ - radius / 2.0, radius / 2.0, tall);
    }
    return max(sum, 0.0);
}

// Whichever mask the set has, at one screen pixel, per colour.
float3 slotMask(float2 uv, float2 footprint, float2 pixel)
{
    float2 at = uv * mask.xy; // triads and slot periods
    float2 step = footprint * mask.xy;
    if (unit.w > 0.5)
    {
        // Emulated: each repeat is a whole number of screen pixels, the nearest to the set's
        // own pitch, so that every triad looks alike. It is laid flat on the screen.
        float2 wanted = target.xy / mask.xy;
        float2 period;
        if (unit.x > 1.5)
        {
            // Dots: an even pitch, and whole pixels between rows.
            float pitch = 2.0 * max(round(wanted.x / 2.0), 2.0);
            period = float2(pitch, round(0.8660254 * pitch) / 0.8660254);
        }
        else
        {
            // Three equal stripes across; an even slot height, for the half-slot stagger.
            period = float2(3.0 * max(round(wanted.x / 3.0), 1.0), 2.0 * max(round(wanted.y / 2.0), 2.0));
        }
        at = pixel / period;
        step = 1.0 / period;
    }
    float3 pattern;
    if (unit.x > 1.5)
        pattern = dots(at, step);
    else if (unit.x > 0.5)
        pattern = grille(at, step);
    else
        pattern = slots(at, step);
    return pattern;
}

// The share of the screen that glows, for one colour. As maskOpen() in core/tube.h.
float maskOpen()
{
    if (unit.x > 1.5)
        return 0.3023 * mask.z * mask.z;
    if (unit.x > 0.5)
        return mask.z / 3.0;
    float corner = slotEnds.x * mask.z / 6.0;
    return mask.z / 3.0 * mask.w - 0.8584 * corner * corner * slotEnds.y;
}

// The shadows of the wires that steady an aperture grille. Their width and depth are assumed.
float damperShadow(float2 uv, float2 footprint)
{
    float shadow = 1.0;
    for (int i = 0; i < int(unit.z); ++i)
    {
        float at = unit.z > 1.5 ? (i + 1.0) / 3.0 : 2.0 / 3.0;
        float sigma = max(0.05, 0.5 * footprint.y * picture.y); // mm
        float d = (uv.y - at) * picture.y;
        shadow -= 0.2 * (0.05 / sigma) * exp(-d * d / (2.0 * sigma * sigma));
    }
    return shadow;
}
