#version 450
// The spatial upscaling (GpuContext::spatial_upscale, View3D::present): a 3D picture drawn smaller than its place on screen
// (render_scale under 1, the dynamic resolution) enlarged by SDL's 2D GPU renderer straight into the frame
// (SDL_GPURenderState: vertex colour at location 0, texture coordinates at 1, the picture at set 2 binding 0), with sharper
// edges than its bilinear filter and nothing more to read or write: no pass of its own, no history.
//
// Inspired by AMD FidelityFX Super Resolution 1 (EASU's edge-directed interpolation and RCAS's no-overshoot rule; MIT
// licence, see THIRD-PARTY-NOTICES.md), made as cheap as the filter it replaces on an entry-level phone GPU: the four
// texels around the pixel (one gather of their green, the brightness's largest share) give each axis how sharp an edge
// crosses it, and the bilinear filter's weights are bent towards the nearer texel along that axis only (a smoothstep of
// the fraction, or of that, mixed in by the edge's contrast): an edge's transition steepens from about two pixels to one at 2x, flat
// areas and soft gradients keep the bilinear filter's. The colour stays a mix of the four texels (one bilinear sample at
// the bent place): no halo, no ringing, no colour the picture does not have. Seamless: an axis's sharpness comes from the
// two texel pairs across it (the quad's columns for y, its rows for x), interpolated along the other axis, so two quads
// meeting at a texel line bend that line's samples alike; and the fractions are left as they are at the texels.
//
// HALF: the half-precision build (GpuContext::half_precision_passes, Arm GPUs), the weights in mediump.
// GRADE: with the fused post grade of present_grade.frag (the 256x1 grade table at set 2 binding 1).
#ifdef HALF
precision highp int;
precision highp float;
#define HP mediump
#else
#define HP
#endif

layout(location = 0) in vec4 v_color;
layout(location = 1) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

layout(set = 2, binding = 0) uniform sampler2D u_tex;
#ifdef GRADE
layout(set = 2, binding = 1) uniform sampler2D u_table;
#endif

layout(set = 3, binding = 0) uniform PresentSpatialUniforms {
    vec4 size;   // xy: the texture's size in texels, zw: 1 / that
    vec4 last;   // xy: the last quad's top-left texel (the used corner's size - 2, at least 0); zw: unused
    vec4 sharp;  // x: the strength (0 bilinear .. 2), y: the contrast from which an edge sharpens, z: 1 / the contrast span
                 // over which it comes in fully; w: 1 = the bilinear filter alone (a measure's reference: View3D's bench)
#ifdef GRADE
    vec4 grade;  // as present_grade.frag's PresentGradeUniforms
    vec4 levels;
    vec4 diag;
    vec4 off;
#endif
} u;

#ifdef GRADE
vec3 grade_table(float i) {
    if (u.levels.y > 1.5) return floor(texelFetch(u_table, ivec2(int(i), 0), 0).rgb * 255.0 + 0.5);
    float t = (i / 255.0 - u.levels.x) * u.grade.w;
    if (i > 0.5) t = clamp(t, 0.0, 1.0);
    return floor(clamp(255.0 * (t * t + 2.0 * u.grade.rgb * t * (1.0 - t)), 0.0, 255.0));
}
#endif

vec4 upscaled() {
    if (u.sharp.w > 0.5) return texture(u_tex, v_uv);
    vec2 p = v_uv * u.size.xy - 0.5;
    vec2 b = clamp(floor(p), vec2(0.0), u.last.xy);
    HP vec2 f = clamp(p - b, 0.0, 1.0);
    // The quad's green: x (0, 1), y (1, 1), z (1, 0), w (0, 0) as (column, row).
    HP vec4 g = textureGather(u_tex, (b + 1.0) * u.size.zw, 1);
    // Each axis's contrast at the quad's two sides: x across its rows (top, bottom), y across its columns (left, right).
    HP vec4 c = abs(vec4(g.z - g.w, g.y - g.x, g.x - g.w, g.y - g.z));
    HP vec4 w = clamp((c - u.sharp.y) * u.sharp.z, 0.0, 1.0);
    HP vec2 k = u.sharp.x * vec2(mix(w.x, w.y, f.y), mix(w.z, w.w, f.x));
    // Up to 1 the smoothstep mixed in (its slope at the middle 1.5), from 1 to 2 the smoothstep of the smoothstep (2.25):
    // monotonic either way, and the fractions 0 and 1 left as they are.
    HP vec2 s = f * f * (3.0 - 2.0 * f);
    HP vec2 s2 = s * s * (3.0 - 2.0 * s);
    HP vec2 bent = mix(mix(f, s, clamp(k, 0.0, 1.0)), s2, clamp(k - 1.0, 0.0, 1.0));
    return texture(u_tex, (b + 0.5 + vec2(bent)) * u.size.zw);
}

void main() {
    vec4 c = upscaled();
#ifdef GRADE
    vec3 b = floor(clamp(c.rgb, 0.0, 1.0) * 255.0 + 0.5);
    vec3 lr = grade_table(b.r), lg = grade_table(b.g), lb = grade_table(b.b);
    vec3 r = floor(lr * vec3(u.diag.r, u.off.r, u.off.r) / 128.0);
    vec3 gg = floor(lg * vec3(u.off.g, u.diag.g, u.off.g) / 128.0);
    vec3 bb = floor(lb * vec3(u.off.b, u.off.b, u.diag.b) / 128.0);
    o_color = vec4(min(r + gg + bb, vec3(255.0)) / 255.0, v_color.a);
#else
    o_color = c * v_color;
#endif
}
