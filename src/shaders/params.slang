// Values and textures the program hands to every pass. Layout must match FrameParams in
// core/frame_params.h.

cbuffer Params : register(b0)
{
    float4 crop;                    // source region: origin.xy, size.xy
    float4 sizes;                   // source.xy, signal.xy
    float4 target;                  // output.xy, CRT enabled
    float4 mask;                    // triads across, slot periods down, stripe fill, slot fill
    float4 spot;                    // dark sigma, bright sigma (lines); horizontal, amp sigma (input samples)
    float4 light;                   // gain, field's offset (lines, 0 when progressive), rolling scan depth, its position
    float4 toRed, toGreen, toBlue;  // phosphor light to linear sRGB
    float4 view;                    // apparent picture size on the front plane (mm).xy, eye distance, face radius
    float4 glass;                   // thickness, refractive index, curved, halation
    float4 room;                    // ambient radiance, panorama scale, tint transmission, phosphor albedo
    float4 picture;                 // picture size (mm).xy, halation kernel radius, samples per line into linesMain
    float4 carrier;                 // subcarrier cycles per sample, field phase (cycles), connection, field number
    float4 rf;                      // noise, ghost level, ghost delay (samples), sound beat level
    float4 bands;                   // luma, chroma cut-off (cycles per sample)
    float4 faults;                  // convergence (picture widths), defocus, breathing, limiter
    float4 faults2;                 // pincushion, tilt, hum, line jitter (picture widths)
    float4 power;                   // raster width, height, brightness, degauss
    float4 collapse;                // switching off: glow, spread (mm), beams apart (mm); time (s)
    float4 supply;                  // supply smoothing, unused, sound beat / subcarrier, source rows to a scanline (0: fill them)
    float4 trail;                   // light carried over to the next field, per colour
    float4 standard;                // line phase (cycles), PAL, encoder first and second colour cut-off
    float4 colourFilter;            // the set's colour circuits: offset of the first weight, how many (0: ideal)
    float4 unit;                    // mask kind (slot, grille, dot), faceplate (sphere, cylinder, flat), damper wires
    float4 edge;                    // shadow: how far the black around the picture reaches (mm, 0 for solid black); unused; share of the source region, across and down, that is source
    float4 phosphor;                // saturation of green and of blue, electron scatter, grain
    float4 wear;                    // doming (in domeMain: its share of this frame), burn-in (likewise), tail level and decay
    float4 tuning;                  // static, muted, IF cut-off (cycles per sample)
    float4 colourError;             // decoder phase error (radians), delayed line's size, its phase error (radians)
    float4 slotEnds;                // rounding of the slots' ends (0 square, 1 half circles), triad pitch over slot pitch
    float4 lens;                    // magnified part of the picture: centre.xy (output pixels), radius (0: none)
    float4 tone;                    // x 1: hand out linear light (a reference render); y tone map: 1 Reinhard, 2 Khronos PBR Neutral; z 1/Reinhard's white point squared (0: none); w bloom sigma (output pixels, 0: none)
    float4 drive;                   // gain on the voltage at the red, green and blue guns
    float4 overscan;                // share of the picture hidden at each side, and at the top and bottom
    float4 chromaTaps[16];          // the weights of colourFilter, four to a row
};

Texture2D<float4> source   : register(t0);  // each pass reads its input here
Texture2D<float4> second   : register(t1);  // halation kernel or image, or previous state
Texture2D<float4> load     : register(t2);  // average beam current (1x1)
Texture2D<float4> panorama : register(t3);  // the room, for reflections
Texture2D<float4> dome     : register(t4);  // mask heat: here, and over the whole screen
Texture2D<float4> burn     : register(t5);  // how long each place has been lit
Texture2D<float4> caption  : register(t6);  // on-screen display over the picture; clear if unbound
Texture2D<float4> face     : register(t8);  // for bloom: the light leaving the face,
Texture2D<float4> spread   : register(t9);  // and that light blurred

SamplerState linearClamp   : register(s0);
