#version 450
// The variable rate shading's tiles (render/shading_rate.h), from the scene's own picture (linear HDR, at the scene's
// size) before the temporal anti-aliasing or the upscaler, in two passes:
//   STEP: a texel per 2 x 2 pixels of the scene: the largest step between each of them and its right and lower
//         neighbours, per channel after a tone curve like the composite's (a pass with many short fragments: one with a
//         loop over a whole tile left the GPU mostly idle, 0.8 ms on an Adreno 840).
//   else: a texel per tile of the picture: flat when no step under it (and one pixel around it), spread over the picture's
//         pixels, is above the threshold, so a 2 x 2 block shaded once stays within about that many levels of the
//         full-rate picture. Out: the frames the tile stays fine, reset to `hold` wherever it is not flat and counted down
//         by one a frame otherwise (a detail finer than the scene's pixels, a wire, a fence, shows in some of the jittered
//         frames only), so 0 means coarse.
layout(location = 0) out vec4 o_class;

layout(set = 2, binding = 0) uniform sampler2D u_src;  // STEP: the scene's picture (linear HDR); else: the steps (R16F)
layout(set = 2, binding = 1) uniform sampler2D u_prev; // the last frame's tiles (R8)

layout(set = 3, binding = 0) uniform ClassUniforms {
    vec4 map;  // x: the tile's size in the picture's pixels, y: the scene's pixels per picture pixel, z: the threshold
               // (tone mapped, 0..1, per picture pixel), w: hold (frames)
    vec4 info; // x: 1 = the last frame's tiles are valid, y: exposure guess, zw: unused
} u;

#ifdef STEP
vec3 tone(ivec2 p, ivec2 last) {
    // (Reinhard then a square root: close to the composite's curve and display gamma, steeper in the dark tones.)
    vec3 x = max(texelFetch(u_src, min(p, last), 0).rgb, vec3(0.0)) * u.info.y;
    return sqrt(x / (1.0 + x));
}

void main() {
    ivec2 last = textureSize(u_src, 0) - 1;
    ivec2 b = ivec2(gl_FragCoord.xy) * 2;
    vec3 t[9];
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) t[j * 3 + i] = tone(b + ivec2(i, j), last);
    vec3 d = vec3(0.0);
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            vec3 c = t[j * 3 + i];
            d = max(d, max(abs(c - t[j * 3 + i + 1]), abs(c - t[j * 3 + i + 3])));
        }
    o_class = vec4(max(max(d.r, d.g), d.b), 0.0, 0.0, 1.0);
}
#else
void main() {
    ivec2 t = ivec2(gl_FragCoord.xy);
    ivec2 last = textureSize(u_src, 0) - 1;
    float span = u.map.x * u.map.y * 0.5; // (step texels per tile)
    ivec2 lo = clamp(ivec2(floor(vec2(t) * span)) - 1, ivec2(0), last);
    ivec2 hi = clamp(ivec2(ceil(vec2(t + 1) * span)), ivec2(0), last);
    float step_max = 0.0;
    for (int y = lo.y; y <= hi.y; ++y)
        for (int x = lo.x; x <= hi.x; ++x) step_max = max(step_max, texelFetch(u_src, ivec2(x, y), 0).r);
    // Per pixel of the picture: the scene's step spread over 1 / (scene pixels per picture pixel) picture pixels.
    bool flat_tile = step_max * u.map.y <= u.map.z;
    float prev = u.info.x > 0.5 ? texelFetch(u_prev, t, 0).r * 255.0 : u.map.w;
    float frames = flat_tile ? max(floor(prev + 0.5) - 1.0, 0.0) : u.map.w;
    o_class = vec4(frames / 255.0, 0.0, 0.0, 1.0);
}
#endif
