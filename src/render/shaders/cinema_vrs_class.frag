#version 450
// The variable rate shading's tiles (render/shading_rate.h): one fragment per tile of the picture, from the scene's own
// picture (linear HDR, at the scene's size) before the temporal anti-aliasing or the upscaler. A tile is flat when no
// two neighbouring pixels under it (and one pixel around it) differ by more than the threshold, measured per channel
// after a tone curve like the composite's and per pixel of the picture: a 2 x 2 block shaded once then stays within
// about that many levels of the full-rate picture. Out: the frames the tile stays fine, reset to `hold` wherever it is
// not flat and counted down by one a frame otherwise (a detail finer than the scene's pixels, a wire, a fence, shows in
// some of the jittered frames only), so 0 means coarse.
layout(location = 0) out vec4 o_class;

layout(set = 2, binding = 0) uniform sampler2D u_src;  // the scene's picture (linear HDR)
layout(set = 2, binding = 1) uniform sampler2D u_prev; // the last frame's tiles (R8)

layout(set = 3, binding = 0) uniform ClassUniforms {
    vec4 map;  // x: the tile's size in the picture's pixels, y: the scene's pixels per picture pixel, z: the threshold
               // (tone mapped, 0..1, per picture pixel), w: hold (frames)
    vec4 info; // x: 1 = the last frame's tiles are valid, y: exposure guess, zw: unused
} u;

vec3 tone(vec3 c) {
    // (Reinhard then a square root: close to the composite's curve and display gamma, steeper in the dark tones.)
    vec3 x = max(c, vec3(0.0)) * u.info.y;
    return sqrt(x / (1.0 + x));
}

void main() {
    ivec2 t = ivec2(gl_FragCoord.xy);
    ivec2 last = textureSize(u_src, 0) - 1;
    float span = u.map.x * u.map.y;
    ivec2 lo = clamp(ivec2(floor(vec2(t) * span)) - 1, ivec2(0), last);
    ivec2 hi = clamp(ivec2(ceil(vec2(t + 1) * span)), ivec2(0), last);
    // The largest step between neighbours, row by row (each pixel against the one to its right and the one below).
    float step_max = 0.0;
    for (int y = lo.y; y <= hi.y; ++y) {
        vec3 left = tone(texelFetch(u_src, ivec2(lo.x, y), 0).rgb);
        for (int x = lo.x; x <= hi.x; ++x) {
            vec3 here = x == lo.x ? left : tone(texelFetch(u_src, ivec2(x, y), 0).rgb);
            vec3 d = abs(here - left);
            if (y < hi.y) d = max(d, abs(here - tone(texelFetch(u_src, ivec2(x, y + 1), 0).rgb)));
            step_max = max(step_max, max(max(d.r, d.g), d.b));
            left = here;
        }
    }
    // Per pixel of the picture: the scene's step spread over 1 / (scene pixels per picture pixel) picture pixels.
    bool flat_tile = step_max * u.map.y <= u.map.z;
    float prev = u.info.x > 0.5 ? texelFetch(u_prev, t, 0).r * 255.0 : u.map.w;
    float frames = flat_tile ? max(floor(prev + 0.5) - 1.0, 0.0) : u.map.w;
    o_class = vec4(frames / 255.0, 0.0, 0.0, 1.0);
}
