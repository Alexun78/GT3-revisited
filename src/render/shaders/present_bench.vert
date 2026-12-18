#version 450
// The spatial upscaling's measure (View3D's bench, GT3R_SPATIAL_BENCH with GT3R_GPU_TIMING): a full-screen triangle with
// what SDL's 2D renderer gives present_spatial.frag, white and the picture's used corner (UV (0,0) top left .. `corner`).
layout(location = 0) out vec4 v_color;
layout(location = 1) out vec2 v_uv;

layout(set = 1, binding = 0) uniform BenchUniforms {
    vec4 corner; // xy: the used corner's far edge in texture coordinates
} u;

void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    v_color = vec4(1.0);
    v_uv = p * u.corner.xy;
    gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
}
