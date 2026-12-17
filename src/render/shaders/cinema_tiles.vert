#version 450
// A full-screen pass drawn as a grid of tiles for the variable rate shading (render/shading_rate.h): instance i is tile
// (i % across, i / across), two triangles over it (UV (0,0) top left .. (1,1) bottom right, as cinema_quad.vert). The
// pass is drawn twice, once with its full-rate pipeline and once with its 2 x 2 one; each draw keeps the tiles of its
// own rate and collapses the others to a point (no fragments). A tile is coarse where cinema_vrs_class.frag left it no
// frames to stay fine, and, with VETO, where nothing in the 3 x 3 motion blur tiles around it moves more than a
// fraction of a pixel (the blur's streaks may reach it from there: cinema_composite.frag lays them over the picture).
layout(location = 0) out vec2 v_uv;

layout(set = 0, binding = 0) uniform sampler2D u_class; // R8: the frames a tile stays fine (0: coarse)
#ifdef VETO
layout(set = 0, binding = 1) uniform sampler2D u_motion; // RG16F: the largest blur among the 3 x 3 tiles around (UV)
#endif

layout(set = 1, binding = 0) uniform TileUniforms {
    vec4 grid; // x: the tile's size in pixels, y: tiles across, z: 1 = this draw's tiles are the coarse ones, w: unused
    vec4 size; // xy: the target's size in pixels, zw: 1 / that
    vec4 veto; // xy: the target's size over the motion tiles' (UV to tiles), z: the blur (pixels) that keeps a tile fine
} u;

void main() {
    int across = int(u.grid.y);
    ivec2 t = ivec2(gl_InstanceIndex % across, gl_InstanceIndex / across);
    bool coarse = texelFetch(u_class, t, 0).r < 0.5 / 255.0;
#ifdef VETO
    if (coarse) {
        vec2 centre = (vec2(t) + 0.5) * u.grid.x * u.size.zw; // (UV)
        vec2 m = texture(u_motion, centre).xy * u.size.xy;     // (the blur in pixels)
        if (max(abs(m.x), abs(m.y)) > u.veto.z) coarse = false;
    }
#endif
    int c = gl_VertexIndex; // (0, 0) (1, 0) (1, 1) / (0, 0) (1, 1) (0, 1)
    ivec2 k = ivec2((c == 1 || c == 2 || c == 4) ? 1 : 0, (c == 2 || c == 4 || c == 5) ? 1 : 0);
    vec2 px = min(vec2(t + k) * u.grid.x, u.size.xy);
    v_uv = px * u.size.zw;
    gl_Position = coarse == (u.grid.z > 0.5) ? vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, 0.0, 1.0) : vec4(-2.0, -2.0, 0.0, 1.0);
}
