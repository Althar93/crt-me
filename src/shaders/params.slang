// Values and textures the program hands to every pass. The values are grouped by what they are
// about. Layout must match FrameParams in core/frame_params.h: the same groups, fields and order.

// Where things are: the source, the signal and the output, and how the output is handed back.
struct FrameLayoutParams
{
    float4 crop;            // source region. xy: origin, zw: size (source pixels)
    float4 sizes;           // xy: source size, zw: signal size. In decodeMain x: samples per line
    float4 target;          // xy: output size (in encodeMain x: samples per line), zw: unused
    float4 edge;            // x: reach of the black around the picture as it clears (mm, 0: solid black),
                            // y: unused, zw: share of the source region, across and down, that is source
    float4 overscan;        // x: share of the picture hidden at each side, y: at the top and bottom, zw: unused
    float4 lens;            // magnifying glass. xy: centre, z: radius (output pixels, 0: none), w: unused
    float4 tone;            // x: hand out linear light (a reference render) instead of tone mapping,
                            // yz: unused, w: bloom sigma (output pixels, 0: none)
    float4 surround;        // screen glow's target. xy: the picture coordinates of its top left corner,
                            // zw: picture coordinates to a pixel
};

// The signal on the cable, and the set's circuits that decode it.
struct VideoParams
{
    float4 carrier;         // x: subcarrier cycles per sample, y: field phase (cycles),
                            // z: connection (0: RGB, 1: S-Video, 2: composite, 3: RF), w: field number
    float4 standard;        // x: line phase (cycles), y: PAL, z: encoder first colour cut-off,
                            // w: encoder second colour cut-off (cycles per sample)
    float4 bands;           // x: luma cut-off, y: chroma cut-off (cycles per sample), zw: unused
    float4 rf;              // x: noise, y: ghost level, z: ghost delay (samples), w: sound beat level
    float4 tuning;          // x: static, y: muted, z: IF cut-off (cycles per sample), w: lettering to show
    float4 colourError;     // x: decoder phase error (radians), y: delayed line's size,
                            // z: delayed line's phase error (radians), w: the colour control (1: as sent)
    float4 colourFilter;    // the set's colour circuits. x: offset of the first weight,
                            // y: how many weights (0: ideal), zw: unused
    float4 chromaTaps[16];  // the weights of colourFilter, four to a row
};

// The electron gun: its beam, its deflection, its supply and their faults.
struct GunParams
{
    float4 spot;            // beam's sigma. x: dark, y: bright (lines), z: horizontal, w: video amplifier
                            // (input samples)
    float4 drive;           // rgb: gain on the voltage at the red, green and blue guns, w: unused
    float4 light;           // x: gain, y: field's offset (lines, 0 when progressive),
                            // z: rolling scan depth, w: rolling scan position
    float4 supply;          // x: supply smoothing, y: unused, z: sound beat / subcarrier,
                            // w: source rows to a scanline (0: fill them)
    float4 faults;          // x: convergence (picture widths), y: defocus, z: breathing, w: limiter
    float4 faults2;         // x: pincushion, y: tilt, z: hum, w: line jitter (picture widths)
    float4 power;           // x: raster width, y: raster height, z: brightness, w: degauss
    float4 collapse;        // switching off. x: glow, y: spread (mm), z: beams apart (mm), w: time (s)
    float4 white;           // rgb: current of the red, green and blue guns at the set's white, w: unused
};

// The mask and the phosphors behind it.
struct ScreenParams
{
    float4 mask;            // x: triads across, y: slot periods down, z: stripe fill, w: slot fill
    float4 slotEnds;        // x: rounding of the slots' ends (0: square, 1: half circles),
                            // y: triad pitch over slot pitch, zw: unused
    float4 unit;            // x: mask kind (0: slot, 1: grille, 2: dot),
                            // y: faceplate (0: sphere, 1: cylinder, 2: flat), z: damper wires, w: bow of the picture's edges (mm)
    float4 phosphor;        // x: saturation of green, y: of blue, z: electron scatter, w: grain
    float4 wear;            // x: doming (in domeMain: its share of this frame), y: burn-in (likewise),
                            // z: faint tail's level, w: faint tail's decay
    float4 trail;           // rgb: light carried over to the next field, w: unused
    float4 toRed, toGreen, toBlue;  // phosphor light to linear sRGB (rgb)
};

// The glass in front, the viewer and the room.
struct OpticsParams
{
    float4 view;            // xy: apparent picture size on the front plane (mm), z: eye distance,
                            // w: face radius (mm)
    float4 glass;           // x: thickness (mm), y: refractive index, z: curved,
                            // w: share of head-on light the front mirrors (f0)
    float4 halation;        // x: halation image width, y: height, z: kernel radius (texels), w: on
    float4 picture;         // xy: picture size (mm), z: radius of its corners (mm), w: samples per line into linesMain
    float4 room;            // x: ambient radiance, y: panorama scale, z: tint transmission, w: phosphor albedo
};

cbuffer Params : register(b0)
{
    FrameLayoutParams frame;
    VideoParams       video;
    GunParams         gun;
    ScreenParams      screen;
    OpticsParams      optics;
};

Texture2D<float4> source    : register(t0);  // each pass reads its input here
Texture2D<float4> second    : register(t1);  // halation kernel or image, or previous state
Texture2D<float4> load      : register(t2);  // average beam current (1x1)
Texture2D<float4> panorama  : register(t3);  // the room, for reflections
Texture2D<float4> dome      : register(t4);  // mask heat: here, and over the whole screen
Texture2D<float4> burn      : register(t5);  // how long each place has been lit
Texture2D<float4> caption   : register(t6);  // on-screen display over the picture; clear if unbound
Texture2D<float4> fixedMask : register(t7);  // the screen's mask at each output pixel: screenMask()
Texture2D<float4> face      : register(t8);  // for bloom: the light leaving the face,
Texture2D<float4> spread    : register(t9);  // and that light blurred

SamplerState linearClamp   : register(s0);

// How far a place lies outside the visible picture, in millimetres, negative within it. The bezel
// may round the corners, and draw its edges in from their middles towards their ends.
float outsidePicture(float2 uv)
{
    const float2 pictureSize = optics.picture.xy;                       // mm
    const float cornerRadius = optics.picture.z;                        // mm
    const float edgeBow      = screen.unit.w;                           // mm
    const float2 p           = abs(uv - 0.5) * pictureSize;             // mm from the middle
    const float2 along       = saturate(p.yx / (0.5 * pictureSize.yx)); // how far towards each edge's end
    const float2 q           = p - (0.5 * pictureSize - edgeBow * along * along) + cornerRadius;

    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - cornerRadius;
}
