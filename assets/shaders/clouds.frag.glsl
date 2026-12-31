#version 330 core
/* Built three ways by the renderer (gfx/backend.c): CLOUDS_SMALL marches the clouds into a small picture of their own,
   CLOUDS_OVER lays it over the frame, under what stands in front of them; with neither, straight into the frame. */
uniform mat4 u_lv, u_inv;
uniform vec4 u_c;   /* centre, the planet's radius */
uniform vec4 u_r;   /* r_in, r_out, time, opacity */
uniform vec4 u_sun;
in vec2 ndc; out vec4 colour;
#ifdef CLOUDS_OVER
uniform sampler2D u_small;
#endif
float h31(vec3 p) { p = fract(p * vec3(.1031, .1030, .0973)); p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z); }
float vn(vec3 p) { vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(h31(i), h31(i + vec3(1,0,0)), f.x), mix(h31(i + vec3(0,1,0)), h31(i + vec3(1,1,0)), f.x), f.y),
               mix(mix(h31(i + vec3(0,0,1)), h31(i + vec3(1,0,1)), f.x), mix(h31(i + vec3(0,1,1)), h31(i + vec3(1,1,1)), f.x), f.y), f.z); }
float density(vec3 p) {
    vec3 d = p - u_c.xyz; float r = length(d); vec3 n = d / r;
    float h = (r - u_r.x) / (u_r.y - u_r.x);
    if (h < 0.0 || h > 1.0) return 0.0;
    float t = u_r.z;
    vec3 q = n * 20.0 + vec3(t * 0.110, 0.0, t * 0.070);
    /* The finer noise only where it can matter: nothing without cover, and no puff when all it could still add (0.45,
       then 0.17) leaves none. */
    float big = 0.6 * vn(n * 5.0 + vec3(0.0, t * 0.025, t * 0.010));
    if (big + 0.4 <= 0.53) return 0.0;
    big += 0.4 * vn(n * 11.0 - t * 0.02);
    float cover = smoothstep(0.53, 0.72, big);
    if (cover <= 0.0) return 0.0;
    float base = 0.30 * cover - 0.60 + 0.30 * (1.0 - abs(2.0 * h - 1.0)) - (1.0 - u_r.w) * 0.9;
    if (base + 1.0 <= 0.0) return 0.0;
    float puff = base + 0.55 * vn(q + vec3(0.0, t * 0.06, 0.0));
    if (puff + 0.45 <= 0.0) return 0.0;
    float b1 = 1.0 - abs(2.0 * vn(q * 2.1 + t * 0.09) - 1.0);
    puff += 0.28 * b1 * b1;
    if (puff + 0.17 <= 0.0) return 0.0;
    float b2 = 1.0 - abs(2.0 * vn(q * 4.3 - t * 0.12) - 1.0);
    puff += 0.17 * b2 * b2;
    float shape = smoothstep(0.0, 0.25, h) * smoothstep(1.0, 0.55, h);
    return clamp(puff * 4.0, 0.0, 1.0) * shape * cover;
}
bool sphere(vec3 ro, vec3 rd, float r, out float t0, out float t1) {
    vec3 o = ro - u_c.xyz; float b = dot(o, rd), c = dot(o, o) - r * r, h = b * b - c;
    if (h < 0.0) return false; h = sqrt(h); t0 = -b - h; t1 = -b + h; return true; }
void ray(vec2 at, out vec3 ro, out vec3 rd) {
    vec4 a = u_inv * vec4(at, -1.0, 1.0), b = u_inv * vec4(at, 1.0, 1.0);
    ro = a.xyz / a.w; rd = normalize(b.xyz / b.w - ro); }
#ifdef CLOUDS_OVER
/* how far past the planet's edge a ray goes by it (under 0: into it) */
float past(vec3 ro, vec3 rd) { return length(cross(ro - u_c.xyz, rd)) - u_c.w; }
/* The small picture at at. The clouds break off at the planet's edge (they end on it, and past it the whole shell is
   seen), so by it a pixel is read only from those of the four round it that are on its own side: the edge stays as
   sharp as the frame. */
vec4 small_at(vec2 at, float side, float near) {
    vec2 uv = at * 0.5 + 0.5;
    if (abs(side) > near) return texture(u_small, uv);
    vec2 size = vec2(textureSize(u_small, 0)), t = uv * size - 0.5, i = floor(t), f = t - i;
    vec4 sum = vec4(0.0); float all = 0.0;
    for (int k = 0; k < 4; k++) {
        vec2 o = vec2(k & 1, k >> 1), w = mix(1.0 - f, f, o);
        vec3 ro, rd; ray((i + o + 0.5) / size * 2.0 - 1.0, ro, rd);
        if ((past(ro, rd) < 0.0) != (side < 0.0)) continue;
        sum += w.x * w.y * texelFetch(u_small, ivec2(clamp(i + o, vec2(0.0), size - 1.0)), 0); all += w.x * w.y;
    }
    return all > 0.001 ? sum / all : texture(u_small, uv);
}
#endif
void main() {
    if (u_r.w <= 0.0) discard;
    vec3 ro, rd; ray(ndc, ro, rd);
#ifdef CLOUDS_OVER
    float side = past(ro, rd);
    vec2 pixels = 2.0 / (vec2(textureSize(u_small, 0)) * vec2(length(dFdx(ndc)), length(dFdy(ndc)))); /* of the frame, in one of the picture's */
    float near = 1.5 * (abs(dFdx(side)) * pixels.x + abs(dFdy(side)) * pixels.y);
#endif
    float o0, o1; if (!sphere(ro, rd, u_r.y, o0, o1) || o1 <= 0.0) discard;
#ifdef CLOUDS_OVER
    /* their depth here is their shell's near side: nothing else stands inside the shell */
    colour = small_at(ndc, side, near);
    if (colour.a < 0.004) discard;
    vec4 at = u_lv * vec4(ro + rd * max(o0, 0.0), 1.0);
    gl_FragDepth = clamp(at.z / at.w * 0.5 + 0.5, 0.0, 1.0);
}
#else
    float tend = o1, e0, e1;
    if (sphere(ro, rd, u_c.w, e0, e1) && e0 > 0.0) tend = e0;
    float tstart = max(o0, 0.0);
    const int N = 28; float dt = (tend - tstart) / float(N);
    vec3 sun = normalize(u_sun.xyz); vec3 acc = vec3(0.0); float alpha = 0.0, tfirst = -1.0;
    float shell = u_r.y - u_r.x;
    for (int i = 0; i < N; i++) {
        float t = tstart + (float(i) + 0.5) * dt; vec3 p = ro + rd * t;
        float d = density(p);
        if (d <= 0.001) continue;
        float sh = density(p + sun * shell * 0.35) + density(p + sun * shell * 0.8);
        float lit = exp(-sh * 1.6);
        float day = clamp(dot(normalize(p - u_c.xyz), sun) * 0.4 + 0.75, 0.45, 1.05);
        vec3 col = mix(vec3(0.70, 0.79, 0.94), vec3(1.0), lit) * day;
        float k = 1.0 - exp(-d * dt / shell * 3.5);
        acc += (1.0 - alpha) * k * col; alpha += (1.0 - alpha) * k;
        if (tfirst < 0.0 && alpha > 0.04) tfirst = t;
        if (alpha > 0.97) break;
    }
    if (alpha < 0.01 || tfirst < 0.0) discard;
#ifdef CLOUDS_SMALL
    colour = vec4(nw_hdr_output(acc), alpha) * clamp(u_r.w * 2.0, 0.0, 1.0); /* as it is, whatever the frame holds */
#else
    vec4 clip = u_lv * vec4(ro + rd * tfirst, 1.0);
    gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
    colour = vec4(acc, alpha) * clamp(u_r.w * 2.0, 0.0, 1.0);
#endif
}
#endif
