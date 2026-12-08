#include "MeshRenderer.h"

#include <algorithm>
#include <vector>

#include <QDebug>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector3D>
#include <glm/gtc/type_ptr.hpp>

namespace {

const char* kSolidVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aMark;
layout(location = 3) in vec4 aColor;
layout(location = 4) in float aFinish;
// The solid's own space, computed on the CPU: a material's figure is in
// proportion to the object instead of the world's metres.
layout(location = 5) in vec3 aFinishPoint;
uniform mat4 uViewProj;
out vec3 vNormal;
out float vMark;
out vec4 vColor;
out vec3 vFinishPoint;
out float vFinish;
void main()
{
    vNormal = aNormal;
    vMark = aMark;
    vColor = aColor;
    vFinishPoint = aFinishPoint;
    vFinish = aFinish;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

// Two-sided lighting: a single face still has to look solid from behind, which
// is how SketchUp behaves before geometry is closed.
const char* kSolidFragmentShader = R"(#version 330 core
in vec3 vNormal;
in float vMark;
in vec4 vColor;
in vec3 vFinishPoint;
in float vFinish;
out vec4 FragColor;

uniform vec3 uBaseColor;
uniform vec3 uKeyDirection;
uniform float uAlpha;
uniform float uDotScale;
uniform vec3 uSelectedColor;
uniform vec3 uHoverColor;

float hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float valueNoise(vec3 p)
{
    vec3 cell = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(cell + vec3(0.0, 0.0, 0.0));
    float n100 = hash13(cell + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(cell + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(cell + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(cell + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(cell + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(cell + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(cell + vec3(1.0, 1.0, 1.0));
    return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
               mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

/// Three octaves. Enough figure to break up the rings without a texture lookup.
float woodNoise(vec3 p)
{
    float total = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 3; ++i) {
        total += amplitude * valueNoise(p);
        p *= 2.03;
        amplitude *= 0.5;
    }
    return total;
}

/// Five octaves for broad tonal ranges: weathered clay, poured concrete and the
/// slow colour drift of a board.
float fbm5(vec3 p)
{
    float total = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 5; ++i) {
        total += amplitude * valueNoise(p);
        p = p * 2.03 + vec3(1.7, 3.1, 5.3);
        amplitude *= 0.5;
    }
    return total;
}

/// One pixel's footprint in the material's space, as the largest axis span.
/// Micro detail fades by it before it becomes small enough to shimmer.
float pixelFootprint(vec3 p)
{
    vec3 d = fwidth(p);
    return max(d.x, max(d.y, d.z));
}

/// The stipple both cues use, in logical pixels. The grid is offset by half a
/// pitch on every second row, which reads as stipple rather than as a dither
/// screen, and each dot's size is its own so the lattice does not read as
/// printed. Screen space throughout, so the size and spacing do not change
/// with the zoom.
float cueStipple(vec2 frag)
{
    const float finePitch = 6.5;
    vec2 bricked = frag;
    bricked.x += 0.5 * finePitch * mod(floor(frag.y / finePitch), 2.0);
    vec2 cell = floor(bricked / finePitch);
    float radius = mix(1.15, 1.5, hash13(vec3(cell, 7.0)));
    return 1.0 - smoothstep(radius, radius + 0.8, length(bricked - (cell + 0.5) * finePitch));
}

/// One board function with the tone and figure of the species the finish names.
/// The figure is a function of the solid's own space alone: the log axis is
/// fixed in that space, so every face of one solid samples the same board and
/// the grain runs unbroken across their shared edges instead of restarting per
/// face. The CPU normalises that space by the solid's size, so the figure keeps
/// its proportion whether the object is millimetres or metres across.
///
/// A board is a slab cut off-centre from that log, so the growth rings reach the
/// face as arcs (the cathedral figure) rather than circles. Long grain carries
/// the rings, sparse knots and fine pores stretched along the board; a face cut
/// across the log shows the end grain, where the same rings close around the
/// pith. Species set the two tones, how tightly the rings run, how strongly the
/// figure wanders, and how hard the latewood line reads.
///
/// Fine figure is faded by the pixel footprint before it can shimmer: a face
/// several metres away keeps its broad rings and loses only the tooth.
vec3 woodColor(vec3 p, vec3 normal, float code)
{
    vec3 light;
    vec3 dark;
    float ringScale;
    float figure;
    float hardness;
    if (code < 1.5) {           // oak
        light = vec3(0.80, 0.64, 0.41);
        dark = vec3(0.47, 0.31, 0.16);
        ringScale = 9.0;
        figure = 0.75;
        hardness = 0.58;
    } else if (code < 2.5) {    // walnut
        light = vec3(0.52, 0.36, 0.24);
        dark = vec3(0.19, 0.11, 0.07);
        ringScale = 12.0;
        figure = 0.48;
        hardness = 0.52;
    } else if (code < 3.5) {    // pine
        light = vec3(0.91, 0.78, 0.55);
        dark = vec3(0.62, 0.44, 0.24);
        ringScale = 7.0;
        figure = 0.90;
        hardness = 0.40;
    } else {                    // mahogany
        light = vec3(0.64, 0.29, 0.21);
        dark = vec3(0.26, 0.09, 0.06);
        ringScale = 10.0;
        figure = 0.38;
        hardness = 0.62;
    }

    float pixel = pixelFootprint(p);
    float fine = 1.0 - smoothstep(0.003, 0.018, pixel);
    float mid = 1.0 - smoothstep(0.018, 0.060, pixel);

    vec3 axis = normalize(vec3(0.86, 0.50, 0.0));
    vec3 acrossA = normalize(cross(axis, vec3(0.0, 0.0, 1.0)));
    vec3 acrossB = cross(axis, acrossA);
    // The log's centre line is offset from the object's centre, so a board is a
    // tangential slab: its rings bow across the face instead of circling it.
    vec3 rel = p - vec3(0.37, -0.21, 0.0);
    float alongCoord = dot(rel, axis);
    float u = dot(rel, acrossA);
    float v = dot(rel, acrossB);

    // A slow drift along the board keeps a face from being one flat tone.
    float drift = fbm5(vec3(alongCoord * 1.4, u * 0.9, 11.0)) - 0.5;
    vec3 early = light * (0.95 + 0.12 * drift);
    vec3 deep = dark * (0.95 + 0.12 * drift);

    float pores;
    vec3 wood;
    if (abs(dot(normal, axis)) > 0.6) {
        // End grain: the cut log. Year rings vary in width, the pith is a dark
        // heart, and fine rays run out from it.
        float radial = length(vec2(u, v));
        float wobble = fbm5(vec3(u * 6.0, v * 6.0, 1.0)) - 0.5;
        float spacing = 0.80 + 0.40 * woodNoise(vec3(u * 2.2, v * 2.2, 21.0));
        float ringCoord = radial * ringScale * 1.35 * spacing + wobble * 2.0;
        float growth = floor(ringCoord);
        float phase = fract(ringCoord);
        float band = smoothstep(0.42, 0.70, phase) * (1.0 - smoothstep(0.82, 1.0, phase));
        float crisp = smoothstep(0.78, 0.92, phase) * (1.0 - smoothstep(0.95, 1.0, phase));

        // Each year's ring carries its own tone.
        float yearTone = hash13(vec3(growth, 1.0, 3.0));
        wood = mix(early, deep, 0.18 + 0.50 * band + 0.30 * hardness * crisp * mid);
        wood *= 0.96 + 0.08 * yearTone;

        float angle = atan(u, v);
        // Radial rays are fine spokes, broken along their length.
        float spokes =
            sin(angle * 84.0 + woodNoise(vec3(radial * 9.0, 3.0, 7.0)) * 5.0) * 0.5 + 0.5;
        wood = mix(wood, early * 1.05, smoothstep(0.84, 0.97, spokes) * 0.12 * mid);

        // The many thin growth lines a cut log shows between the year rings.
        float fineRing = fract(ringCoord * 4.0 + 0.35);
        float fineBand =
            smoothstep(0.55, 0.85, fineRing) * (1.0 - smoothstep(0.90, 1.0, fineRing));
        wood *= 1.0 - 0.06 * fineBand * fine;

        float pith = 1.0 - smoothstep(0.0, 0.04, radial);
        wood = mix(wood, deep * 0.50, pith);
        pores = woodNoise(vec3(radial * 140.0, angle * 6.0, 2.0));
    } else {
        // Long grain: cathedral arcs, their spacing and path wandering.
        float radial = length(vec2(u, v * 1.35));
        float warp = fbm5(vec3(alongCoord * 1.6, radial * 6.0, 4.0)) - 0.5;

        // Sparse knots: one candidate per cell and most cells are empty. The
        // rings bend towards a knot before its dark eye and halo are drawn.
        vec2 knotCell = floor(vec2(alongCoord, u) / 0.62);
        vec2 knotLocal = fract(vec2(alongCoord, u) / 0.62) - 0.5;
        float knotChance = hash13(vec3(knotCell, 9.0));
        vec2 knotOffset =
            (vec2(hash13(vec3(knotCell, 1.0)), hash13(vec3(knotCell, 2.0))) - 0.5) * 0.42;
        float knotDistance = length((knotLocal - knotOffset) * vec2(1.0, 1.45));
        float knotMask = step(0.78, knotChance);
        radial += knotMask * 0.13 * exp(-knotDistance * knotDistance * 55.0);

        float ringCoord = radial * ringScale + warp * (0.8 + figure) * 2.2;
        float growth = floor(ringCoord);
        float phase = fract(ringCoord);
        float band = smoothstep(0.46, 0.72, phase) * (1.0 - smoothstep(0.84, 1.0, phase));
        float crisp = smoothstep(0.78, 0.92, phase) * (1.0 - smoothstep(0.95, 1.0, phase));

        float yearTone = hash13(vec3(growth, 1.0, 3.0));
        wood = mix(early, deep, 0.16 + 0.48 * band + 0.30 * hardness * crisp * mid);
        wood *= 0.96 + 0.08 * yearTone;

        // Fine parallel grain inside each growth ring, a fiber layer stretched
        // along the board, and the light flecks quarter-sawn oak shows.
        float grain = fract(radial * ringScale * 4.5 + warp * (0.8 + figure) * 5.0);
        float tooth = smoothstep(0.50, 0.84, grain) * (1.0 - smoothstep(0.88, 1.0, grain));
        float fiber = woodNoise(vec3(alongCoord * 6.0, u * 95.0, v * 55.0)) - 0.5;
        float fleck = smoothstep(0.74, 0.92, woodNoise(vec3(alongCoord * 24.0, u * 2.8, 13.0)));
        wood *= 1.0 - 0.07 * tooth * fine;
        wood *= 1.0 + 0.10 * fiber * fine;
        wood = mix(wood, early * 1.06, fleck * 0.10 * mid);

        float eye = knotMask * (1.0 - smoothstep(0.010, 0.045, knotDistance));
        float halo = knotMask * 0.30 * (1.0 - smoothstep(0.045, 0.16, knotDistance));
        wood = mix(wood, deep * 0.50, eye * 0.92 + halo);

        pores = woodNoise(vec3(alongCoord * 2.4, u * 52.0, v * 52.0));
    }
    return wood * (0.91 + 0.16 * pores * mix(0.45, 1.0, mid));
}

/// The two axes a flat pattern is laid out on, chosen from the face normal so a
/// wall and a floor both show the pattern rather than having it smear along one
/// axis. Shared by brick and the patterns. The coordinates are the solid's own
/// space, so a pattern keeps its proportion on small and large objects.
vec2 faceUv(vec3 p, vec3 normal)
{
    return abs(normal.z) > 0.7 ? p.xy : (abs(normal.x) > 0.7 ? p.zy : p.xz);
}

/// Masonry: courses running across the face, bricks offset every other row, and
/// mortar as the joint between them. Each brick is its own clay: the tone, the
/// burn and the hand-made edge vary, and the joint is recessed.
vec3 brickColor(vec3 p, vec3 normal)
{
    vec2 uv = faceUv(p, normal);
    const float course = 0.075;
    const float length = 0.215;
    const float joint = 0.011;

    float pixel = pixelFootprint(p);
    float fine = 1.0 - smoothstep(0.003, 0.020, pixel);

    float row = floor(uv.y / course);
    // Courses sit a little unevenly, so the bond is not a ruler.
    float shift = mod(row, 2.0) * length * 0.5 +
                  (valueNoise(vec3(row, 2.0, 5.0)) - 0.5) * 0.02;
    float shifted = uv.x + shift;
    float fy = fract(uv.y / course) * course;
    float fx = fract(shifted / length) * length;
    float edge = min(min(fx, length - fx), min(fy, course - fy));

    // A rough edge: fine noise bites into the brick.
    edge += (woodNoise(p * 110.0) - 0.5) * 0.005;

    float mortar = 1.0 - smoothstep(joint, joint + 0.006, edge);
    float cavity = smoothstep(joint, joint + 0.035, edge);

    float brickId = hash13(vec3(row, floor(shifted / length), 3.0));
    vec3 base = mix(vec3(0.46, 0.19, 0.14), vec3(0.73, 0.38, 0.27), brickId);
    // Burnt clay varies across one brick as well as between bricks.
    base *= 0.78 + 0.34 * fbm5(p * 24.0 + vec3(brickId * 17.0));
    base *= 0.94 + 0.12 * valueNoise(p * 170.0) * fine;

    vec3 grout = vec3(0.78, 0.76, 0.71) * (0.86 + 0.22 * woodNoise(p * 60.0));
    vec3 color = mix(base, grout, mortar);
    color *= 0.88 + 0.12 * cavity;
    return color;
}

/// Poured concrete: broad stains from the pour, the cement's own mottling, and
/// aggregate chips and air pits. Multi-scale, so it does not read as fog.
vec3 concreteColor(vec3 p)
{
    float pixel = pixelFootprint(p);
    float fine = 1.0 - smoothstep(0.003, 0.020, pixel);
    float mid = 1.0 - smoothstep(0.015, 0.050, pixel);

    float stain = fbm5(p * 2.4 + vec3(2.0));
    float body = woodNoise(p * 9.0);
    vec3 base = vec3(0.60, 0.61, 0.60);
    base *= 0.80 + 0.32 * stain;
    base *= 0.90 + 0.20 * body;

    // Aggregate chips and air pits at three scales: the small stones show as
    // light flecks, the shallower voids as dark pits.
    float chips = smoothstep(0.82, 0.95, valueNoise(p * 55.0));
    base += vec3(0.045, 0.045, 0.040) * chips * mid;
    float aggregate = valueNoise(p * 130.0);
    base += vec3(0.06, 0.06, 0.055) * smoothstep(0.74, 0.92, aggregate) * fine;
    float pits = smoothstep(0.64, 0.86, woodNoise(p * 42.0));
    base *= 1.0 - 0.24 * pits * mid;

    // A little colour temperature keeps it from reading as neutral fog.
    base += vec3(0.020, 0.012, -0.008) * (woodNoise(p * 3.0) - 0.5);
    return base;
}

/// Checkerboard: 20 cm tiles alternating charcoal and bone, set in grout. Each
/// tile has its own tone and a slight mottle, and the joint is shaded so the
/// pattern reads as tiles rather than paint.
vec3 checkerColor(vec3 p, vec3 normal)
{
    vec2 uv = faceUv(p, normal);
    const float tileSize = 0.20;
    vec2 cell = floor(uv / tileSize);
    vec2 local = fract(uv / tileSize);
    float dark = mod(cell.x + cell.y, 2.0);

    // Distance to the nearest joint, in tile units.
    float edge = min(min(local.x, 1.0 - local.x), min(local.y, 1.0 - local.y));
    float grout = 1.0 - smoothstep(0.018, 0.040, edge);
    float cavity = smoothstep(0.018, 0.10, edge);

    float tileTone = hash13(vec3(cell, 5.0));
    vec3 bone = vec3(0.87, 0.85, 0.79) * (0.96 + 0.07 * tileTone);
    vec3 charcoal = vec3(0.16, 0.18, 0.22) * (0.92 + 0.12 * tileTone);
    vec3 color = mix(bone, charcoal, dark);
    color *= 0.95 + 0.09 * valueNoise(p * 26.0);

    vec3 groutColor = vec3(0.60, 0.58, 0.54) * (0.88 + 0.16 * valueNoise(p * 80.0));
    color = mix(color, groutColor, grout);
    color *= 0.84 + 0.16 * cavity;
    return color;
}

/// Diagonal stripes at 45 degrees, in a dark teal on cream. The bands are
/// measured across the face so they stay the same width on every surface; the
/// edge wanders a little, as paint does.
vec3 stripeColor(vec3 p, vec3 normal)
{
    float pixel = pixelFootprint(p);
    float fine = 1.0 - smoothstep(0.003, 0.020, pixel);

    vec2 uv = faceUv(p, normal);
    float wobble = (valueNoise(p * 7.0) - 0.5) * 0.004;
    float coordinate = (uv.x + uv.y + wobble) / 0.13;
    float band = fract(coordinate);
    float ink = smoothstep(0.44, 0.56, band);

    float stripeId = hash13(vec3(floor(coordinate), 4.0, 6.0));
    vec3 cream = vec3(0.88, 0.86, 0.78) * (0.97 + 0.05 * stripeId);
    vec3 teal = vec3(0.13, 0.38, 0.41) * (0.94 + 0.10 * stripeId);
    vec3 tone = mix(cream, teal, ink);
    // A fine canvas tooth under the paint.
    tone *= 0.95 + 0.10 * valueNoise(p * 80.0) * fine;
    tone *= 0.94 + 0.10 * valueNoise(p * 22.0);
    return tone;
}

/// Herringbone parquet: courses of boards laid diagonally, the direction
/// flipping every course so the grain meets in a V. Each board has its own
/// tone and a fine grain running along it, and the seams are recessed.
vec3 herringboneColor(vec3 p, vec3 normal)
{
    float pixel = pixelFootprint(p);
    float fine = 1.0 - smoothstep(0.003, 0.020, pixel);

    vec2 uv = faceUv(p, normal);
    float row = floor(uv.y / 0.09);
    float direction = mod(row, 2.0) < 0.5 ? 1.0 : -1.0;
    float across = (uv.x + direction * uv.y) / 0.11;
    float board = fract(across);
    float seam = smoothstep(0.0, 0.03, board) * (1.0 - smoothstep(0.97, 1.0, board));

    float boardId = floor(across);
    float tone = hash13(vec3(boardId, 2.0, 8.0));
    vec3 face = mix(vec3(0.68, 0.49, 0.30), vec3(0.42, 0.27, 0.15), tone);
    // Grain runs along the board, with a fine tooth.
    float grain = fract(across * 12.0 + valueNoise(vec3(uv * 9.0, 3.0)) * 2.0);
    float tooth = smoothstep(0.55, 0.85, grain) * (1.0 - smoothstep(0.90, 1.0, grain));
    face *= 1.0 - 0.06 * tooth * fine;
    face *= 0.92 + 0.14 * valueNoise(p * 30.0);

    return mix(vec3(0.18, 0.11, 0.07), face, seam);
}

void main()
{
    vec3 normal = normalize(vNormal);
    if (!gl_FrontFacing) normal = -normal;

    float key = max(dot(normal, normalize(uKeyDirection)), 0.0);
    float fill = max(dot(normal, normalize(vec3(-0.55, 0.65, 0.25))), 0.0);
    float shade = 0.60 + 0.30 * key + 0.10 * fill;

    // A finished face draws its procedural material; otherwise a flat face
    // colour replaces the default grey. The codes are the FaceFinish enum.
    vec3 base = uBaseColor;
    if (vFinish > 8.5)
        base = herringboneColor(vFinishPoint, normal);
    else if (vFinish > 7.5)
        base = stripeColor(vFinishPoint, normal);
    else if (vFinish > 6.5)
        base = checkerColor(vFinishPoint, normal);
    else if (vFinish > 5.5)
        base = concreteColor(vFinishPoint);
    else if (vFinish > 4.5)
        base = brickColor(vFinishPoint, normal);
    else if (vFinish > 0.5)
        base = woodColor(vFinishPoint, normal, vFinish);
    else if (vColor.a > 0.5)
        base = vColor.rgb;
    vec3 color = base * shade;

    // Both cues are the same stipple; the colour says which one. A flat fill
    // for the selection would hide the face's own figure and swallow the
    // finishes under it, so the selection is held by the pattern instead,
    // permanently rather than only while the cursor is over the face. The
    // wash is thin on purpose: it makes the face read as cued from across the
    // room, while the dots are what stop it reading as a fill. Light faces
    // take more of it, because ink on light grey has the least contrast to
    // work with; a dark face already carries the ink and gets a quieter tint.
    if (vMark > 0.5) {
        bool selected = vMark > 1.5;
        vec3 cue = selected ? uSelectedColor : uHoverColor;
        float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
        float wash = mix(0.035, 0.05, clamp(luminance, 0.0, 1.0));
        float stipple = cueStipple(gl_FragCoord.xy / max(uDotScale, 1.0));
        color = mix(color, cue, wash);
        color = mix(color, cue * (0.72 + 0.28 * shade), stipple);
    }

    FragColor = vec4(color, uAlpha);
}
)";

const char* kEdgeVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 uViewProj;
void main()
{
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

const char* kEdgeFragmentShader = R"(#version 330 core
out vec4 FragColor;
uniform vec3 uColor;
void main()
{
    FragColor = vec4(uColor, 1.0);
}
)";

// Preview lines and snap markers carry their own colour: the rubber band turns
// red, green or blue while it is locked to an axis.
const char* kOverlayVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aColor;
uniform mat4 uViewProj;
out vec3 vColor;
void main()
{
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

const char* kOverlayFragmentShader = R"(#version 330 core
in vec3 vColor;
out vec4 FragColor;
void main()
{
    FragColor = vec4(vColor, 1.0);
}
)";

bool buildProgram(QOpenGLShaderProgram& program, const char* vertex, const char* fragment,
                  const char* name)
{
    if (!program.addShaderFromSourceCode(QOpenGLShader::Vertex, vertex)) {
        qWarning() << name << "vertex shader failed:" << program.log();
        return false;
    }
    if (!program.addShaderFromSourceCode(QOpenGLShader::Fragment, fragment)) {
        qWarning() << name << "fragment shader failed:" << program.log();
        return false;
    }
    if (!program.link()) {
        qWarning() << name << "shader link failed:" << program.log();
        return false;
    }
    return true;
}

}  // namespace

bool MeshRenderer::initialize(QOpenGLFunctions_3_3_Core* gl)
{
    if (!buildProgram(solidProgram_, kSolidVertexShader, kSolidFragmentShader, "Mesh solid"))
        return false;
    if (!buildProgram(edgeProgram_, kEdgeVertexShader, kEdgeFragmentShader, "Mesh edge"))
        return false;
    if (!buildProgram(overlayProgram_, kOverlayVertexShader, kOverlayFragmentShader, "Overlay"))
        return false;

    gl->glGenVertexArrays(1, &solidVao_);
    gl->glGenBuffers(1, &solidVbo_);
    gl->glGenBuffers(1, &markVbo_);
    gl->glBindVertexArray(solidVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, solidVbo_);
    // Position, normal, colour, finish and the finish's sample point are static:
    // fourteen floats a vertex, with the cue mark in a buffer of its own below.
    constexpr int stride = 14 * sizeof(float);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(3 * sizeof(float)));
    gl->glEnableVertexAttribArray(3);
    gl->glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(6 * sizeof(float)));
    gl->glEnableVertexAttribArray(4);
    gl->glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(10 * sizeof(float)));
    gl->glEnableVertexAttribArray(5);
    gl->glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(11 * sizeof(float)));
    gl->glBindBuffer(GL_ARRAY_BUFFER, markVbo_);
    gl->glEnableVertexAttribArray(2);
    gl->glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 0, nullptr);
    gl->glBindVertexArray(0);

    gl->glGenVertexArrays(1, &edgeVao_);
    gl->glGenBuffers(1, &edgeVbo_);
    gl->glBindVertexArray(edgeVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, edgeVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    gl->glBindVertexArray(0);

    gl->glGenVertexArrays(1, &overlayVao_);
    gl->glGenBuffers(1, &overlayVbo_);
    gl->glBindVertexArray(overlayVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                              reinterpret_cast<const void*>(3 * sizeof(float)));
    gl->glBindVertexArray(0);

    gl->glGenVertexArrays(1, &overlayFillVao_);
    gl->glGenBuffers(1, &overlayFillVbo_);
    gl->glBindVertexArray(overlayFillVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayFillVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                              reinterpret_cast<const void*>(3 * sizeof(float)));
    gl->glBindVertexArray(0);

    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void MeshRenderer::setMesh(QOpenGLFunctions_3_3_Core* gl, const wb::RenderMesh& mesh,
                           const std::vector<int>& selectedFaces,
                           const std::vector<int>& hoveredFaces,
                           const glm::dvec3& reference)
{
    reference_ = reference;
    faceIds_ = mesh.triangleFaces;

    // Interleave the static attributes for the solid pass. The cue mark is not
    // in here: it changes on every hover and lives in its own buffer.
    std::vector<float> interleaved;
    interleaved.reserve(mesh.trianglePositions.size() * 14 / 3);
    const int vertices = static_cast<int>(mesh.trianglePositions.size() / 3);
    for (int i = 0; i < vertices; ++i) {
        interleaved.push_back(static_cast<float>(mesh.trianglePositions[i * 3 + 0] - reference.x));
        interleaved.push_back(static_cast<float>(mesh.trianglePositions[i * 3 + 1] - reference.y));
        interleaved.push_back(static_cast<float>(mesh.trianglePositions[i * 3 + 2] - reference.z));
        interleaved.push_back(mesh.triangleNormals[i * 3 + 0]);
        interleaved.push_back(mesh.triangleNormals[i * 3 + 1]);
        interleaved.push_back(mesh.triangleNormals[i * 3 + 2]);
        const bool hasColor = (i * 4 + 3) < static_cast<int>(mesh.triangleColors.size());
        if (hasColor) {
            interleaved.push_back(mesh.triangleColors[i * 4 + 0]);
            interleaved.push_back(mesh.triangleColors[i * 4 + 1]);
            interleaved.push_back(mesh.triangleColors[i * 4 + 2]);
            interleaved.push_back(mesh.triangleColors[i * 4 + 3]);
        } else {
            interleaved.push_back(1.0f);
            interleaved.push_back(1.0f);
            interleaved.push_back(1.0f);
            interleaved.push_back(0.0f);
        }
        const bool hasFinish = i < static_cast<int>(mesh.triangleFinishes.size());
        interleaved.push_back(hasFinish ? mesh.triangleFinishes[i] : 0.0f);
        const bool hasFinishPoint =
            i * 3 + 2 < static_cast<int>(mesh.triangleFinishPoints.size());
        for (int axis = 0; axis < 3; ++axis)
            interleaved.push_back(hasFinishPoint ? mesh.triangleFinishPoints[i * 3 + axis] : 0.0f);
    }

    solidVertexCount_ = vertices;
    gl->glBindBuffer(GL_ARRAY_BUFFER, solidVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)),
                     interleaved.empty() ? nullptr : interleaved.data(), GL_DYNAMIC_DRAW);

    // Edges are packed around the same reference as the faces.
    std::vector<float> edges;
    edges.reserve(mesh.linePositions.size());
    for (std::size_t i = 0; i + 2 < mesh.linePositions.size(); i += 3) {
        edges.push_back(static_cast<float>(mesh.linePositions[i + 0] - reference.x));
        edges.push_back(static_cast<float>(mesh.linePositions[i + 1] - reference.y));
        edges.push_back(static_cast<float>(mesh.linePositions[i + 2] - reference.z));
    }
    edgeVertexCount_ = static_cast<int>(edges.size() / 3);
    gl->glBindBuffer(GL_ARRAY_BUFFER, edgeVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(edges.size() * sizeof(float)),
                     edges.empty() ? nullptr : edges.data(), GL_DYNAMIC_DRAW);

    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);

    setFaceMarks(gl, selectedFaces, hoveredFaces);
}

void MeshRenderer::setFaceMarks(QOpenGLFunctions_3_3_Core* gl,
                                const std::vector<int>& selectedFaces,
                                const std::vector<int>& hoveredFaces)
{
    if (solidVertexCount_ <= 0) return;

    // Each face is marked once, then looked up per vertex: 0 plain, 1 hovered,
    // 2 selected. Selection wins over hover, so a face being held keeps its
    // cue while the cursor passes over it.
    int faceSlots = 0;
    for (int face : faceIds_) faceSlots = std::max(faceSlots, face + 1);
    std::vector<unsigned char> faceMark(static_cast<std::size_t>(faceSlots), 0);
    for (int face : hoveredFaces)
        if (face >= 0 && face < faceSlots) faceMark[face] = 1;
    for (int face : selectedFaces)
        if (face >= 0 && face < faceSlots) faceMark[face] = 2;

    std::vector<float> marks(static_cast<std::size_t>(solidVertexCount_), 0.0f);
    for (int i = 0; i < solidVertexCount_; ++i) {
        const int triangle = i / 3;
        if (triangle >= static_cast<int>(faceIds_.size())) continue;
        const int face = faceIds_[triangle];
        if (face >= 0 && face < faceSlots)
            marks[static_cast<std::size_t>(i)] = static_cast<float>(faceMark[face]);
    }

    gl->glBindBuffer(GL_ARRAY_BUFFER, markVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(marks.size() * sizeof(float)), marks.data(),
                     GL_DYNAMIC_DRAW);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshRenderer::draw(QOpenGLFunctions_3_3_Core* gl, const glm::mat4& viewProjection)
{
    if (solidVertexCount_ == 0 && edgeVertexCount_ == 0) return;

    // --- Faces -------------------------------------------------------------
    if (solidVertexCount_ > 0) {
        gl->glEnable(GL_DEPTH_TEST);
        // X-ray faces are glass: they never occlude what is behind them, so
        // every edge of the model stays drawable.
        gl->glDepthMask(xray_ ? GL_FALSE : GL_TRUE);
        if (xray_) {
            gl->glEnable(GL_BLEND);
            // Keep the destination alpha at 1: the framebuffer is read back as
            // premultiplied RGBA, so writing glassy alpha into it turns every
            // covered pixel white once it is un-premultiplied for display.
            gl->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                                    GL_ONE_MINUS_SRC_ALPHA);
        } else {
            gl->glDisable(GL_BLEND);
        }
        gl->glDisable(GL_CULL_FACE);

        // Push faces away from the eye so the edge lines drawn next win the
        // depth test by a comfortable margin at any scale.
        gl->glEnable(GL_POLYGON_OFFSET_FILL);
        gl->glPolygonOffset(1.0f, 1.0f);

        solidProgram_.bind();
        gl->glUniformMatrix4fv(solidProgram_.uniformLocation("uViewProj"), 1, GL_FALSE,
                               glm::value_ptr(viewProjection));
        solidProgram_.setUniformValue("uBaseColor", QVector3D(0.91f, 0.92f, 0.94f));
        solidProgram_.setUniformValue("uKeyDirection", QVector3D(0.35f, -0.55f, 0.76f));
        solidProgram_.setUniformValue("uAlpha", xray_ ? 0.25f : 1.0f);
        solidProgram_.setUniformValue("uDotScale", pixelScale_);

        // The palette's two cue colours. The alternative pair swaps which one
        // fills a selected face: the muted teal is the strongest contrast
        // against the model, and the cyan hover keeps the stipple visible.
        const bool mutedSelected = cuePalette_ == CuePalette::Muted;
        solidProgram_.setUniformValue(
            "uSelectedColor",
            mutedSelected ? QVector3D(0.322f, 0.478f, 0.478f) : QVector3D(0.055f, 0.694f, 0.824f));
        solidProgram_.setUniformValue(
            "uHoverColor",
            mutedSelected ? QVector3D(0.055f, 0.694f, 0.824f) : QVector3D(0.322f, 0.478f, 0.478f));

        gl->glBindVertexArray(solidVao_);
        gl->glDrawArrays(GL_TRIANGLES, 0, solidVertexCount_);
        gl->glBindVertexArray(0);
        solidProgram_.release();

        gl->glDisable(GL_POLYGON_OFFSET_FILL);
    }

    // --- Edges -------------------------------------------------------------
    if (edgeVertexCount_ > 0) {
        // In x-ray the depth buffer is empty (the faces above did not write it),
        // so the far side of the model draws too; in the solid view it is tested
        // normally and the hidden lines stay hidden.
        if (xray_)
            gl->glDisable(GL_DEPTH_TEST);
        else
            gl->glEnable(GL_DEPTH_TEST);
        gl->glDepthMask(GL_FALSE);
        gl->glLineWidth(1.0f);

        edgeProgram_.bind();
        gl->glUniformMatrix4fv(edgeProgram_.uniformLocation("uViewProj"), 1, GL_FALSE,
                               glm::value_ptr(viewProjection));
        edgeProgram_.setUniformValue(
            "uColor", xray_ ? QVector3D(0.30f, 0.33f, 0.38f) : QVector3D(0.16f, 0.18f, 0.22f));

        gl->glBindVertexArray(edgeVao_);
        gl->glDrawArrays(GL_LINES, 0, edgeVertexCount_);
        gl->glBindVertexArray(0);
        edgeProgram_.release();
    }

    // Leave the context in the state expected by the next pass. In particular,
    // x-ray deliberately disables depth writes and changes the blend equation;
    // callers should not have to know which mesh pass ran to draw overlays.
    gl->glDepthMask(GL_TRUE);
    gl->glEnable(GL_DEPTH_TEST);
    gl->glDisable(GL_POLYGON_OFFSET_FILL);
    gl->glEnable(GL_BLEND);
    // Keep destination alpha at 1 for the next pass. Any later translucent
    // grid or overlay would otherwise make the widget's premultiplied back
    // buffer read back as white.
    gl->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                            GL_ONE_MINUS_SRC_ALPHA);
}

void MeshRenderer::setOverlay(QOpenGLFunctions_3_3_Core* gl, const std::vector<float>& interleaved)
{
    overlayVertexCount_ = static_cast<int>(interleaved.size() / 6);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)),
                     interleaved.empty() ? nullptr : interleaved.data(), GL_DYNAMIC_DRAW);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshRenderer::setOverlayFill(QOpenGLFunctions_3_3_Core* gl,
                                  const std::vector<float>& interleaved)
{
    overlayFillVertexCount_ = static_cast<int>(interleaved.size() / 6);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayFillVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)),
                     interleaved.empty() ? nullptr : interleaved.data(), GL_DYNAMIC_DRAW);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshRenderer::drawOverlay(QOpenGLFunctions_3_3_Core* gl,
                              const glm::mat4& viewProjection)
{
    if (overlayVertexCount_ == 0 && overlayFillVertexCount_ == 0) return;

    gl->glDisable(GL_DEPTH_TEST);
    gl->glDepthMask(GL_FALSE);
    gl->glEnable(GL_BLEND);
    gl->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                            GL_ONE_MINUS_SRC_ALPHA);

    overlayProgram_.bind();
    gl->glUniformMatrix4fv(overlayProgram_.uniformLocation("uViewProj"), 1, GL_FALSE,
                           glm::value_ptr(viewProjection));
    if (overlayFillVertexCount_ > 0) {
        gl->glBindVertexArray(overlayFillVao_);
        gl->glDrawArrays(GL_TRIANGLES, 0, overlayFillVertexCount_);
    }
    if (overlayVertexCount_ > 0) {
        gl->glBindVertexArray(overlayVao_);
        gl->glDrawArrays(GL_LINES, 0, overlayVertexCount_);
    }
    gl->glBindVertexArray(0);
    overlayProgram_.release();

    gl->glDepthMask(GL_TRUE);
    gl->glEnable(GL_DEPTH_TEST);
}

void MeshRenderer::destroy(QOpenGLFunctions_3_3_Core* gl)
{
    if (solidVbo_ != 0) gl->glDeleteBuffers(1, &solidVbo_);
    if (markVbo_ != 0) gl->glDeleteBuffers(1, &markVbo_);
    if (solidVao_ != 0) gl->glDeleteVertexArrays(1, &solidVao_);
    if (edgeVbo_ != 0) gl->glDeleteBuffers(1, &edgeVbo_);
    if (edgeVao_ != 0) gl->glDeleteVertexArrays(1, &edgeVao_);
    if (overlayVbo_ != 0) gl->glDeleteBuffers(1, &overlayVbo_);
    if (overlayVao_ != 0) gl->glDeleteVertexArrays(1, &overlayVao_);
    if (overlayFillVbo_ != 0) gl->glDeleteBuffers(1, &overlayFillVbo_);
    if (overlayFillVao_ != 0) gl->glDeleteVertexArrays(1, &overlayFillVao_);
    solidVbo_ = solidVao_ = markVbo_ = edgeVbo_ = edgeVao_ = 0;
    faceIds_.clear();
    overlayVbo_ = overlayVao_ = 0;
    overlayFillVbo_ = overlayFillVao_ = 0;
    solidVertexCount_ = 0;
    edgeVertexCount_ = 0;
    overlayVertexCount_ = 0;
    overlayFillVertexCount_ = 0;
}
