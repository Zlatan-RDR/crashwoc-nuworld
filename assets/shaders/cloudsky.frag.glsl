/* The sky of cloudsky.vert.glsl, world space, y up. The whole sky in place of the dome's picture: a fair sky (a
   gradient, the sun's glow) and, between BASE and TOP, a layer of cumulus marched along the view. How stormy it is
   (the cutscene's time, or the dome's own weather) brings more clouds and bigger, first where the storm gathers, then
   over the sun, darker and darker until they close the sky; the sun reaches them through the deck above, as thick as
   its cover. */
uniform vec4 u_cam; /* the camera, the dome's object space */
uniform mat4 u_local; /* the dome's axes */
uniform vec4 u_camw; /* the camera, world; w how stormy, 0 a fair sky to 1 overcast */
uniform vec4 u_sun; /* towards the sun, world, unit; w its angular radius */
uniform vec4 u_front; /* towards where the storm gathers first, world, unit */
uniform vec4 u_anim; /* xz the clouds' drift, w the detail's turn, in tiles */
uniform sampler3D u_noise;
in vec4 v_obj;
out vec4 o_col;
const int STEPS = 12;
const float BASE = 22.0;
const float TOP = 44.0;
const float TILE = 90.0;
const float SIGMA = 0.24;
const vec3 ZENITH = vec3(0.13, 0.48, 0.86);
const vec3 MIDSKY = vec3(0.27, 0.71, 0.95);
const vec3 HORIZON = vec3(0.70, 0.89, 0.96);
const vec3 WARM = vec3(1.0, 0.86, 0.66);
const vec3 STORMSKY = vec3(0.11, 0.32, 0.29);
const vec3 PALE = vec3(0.56, 0.64, 0.70);
const vec3 CORE = vec3(1.0, 1.0, 0.95);
const vec3 HALO = vec3(1.0, 0.94, 0.72);
const vec3 THROUGH = vec3(0.95, 0.92, 0.82);
float cover, many;
float hg(float mu, float g) {
    return (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5);
}
/* Round Worley cells, a cloud each: the cover lowers the bar they have to clear, so more of them show and each grows,
   and the storm's smaller cells take over, so it brings more clouds rather than one big one; the bar rises with
   height, so only their cores reach the top, in domes over flat bases. */
float density(vec3 p, bool fine) {
    float h = (p.y - BASE) / (TOP - BASE);
    if (h <= 0.0 || h >= 1.0) {
        return 0.0;
    }
    vec3 q = vec3(p.x, p.y * 1.3, p.z) / TILE + vec3(u_anim.x, 0.0, u_anim.z);
    vec4 n = texture(u_noise, q);
    float cells = n.g * 0.55 + n.b * 0.3 + n.r * 0.15;
    if (many > 0.0) {
        vec4 s = texture(u_noise, q * 1.8 + vec3(0.43, 0.17, 0.71));
        cells = mix(cells, s.g * 0.55 + s.b * 0.3 + s.r * 0.15, many);
    }
    float th = mix(0.95, 0.25, cover) + h * mix(0.45, 0.2, cover);
    float d = smoothstep(th, th + 0.07, cells) * smoothstep(0.0, 0.08, h);
    if (fine && d > 0.0 && d < 0.95) {
        vec4 m = texture(u_noise, q * 3.4 + vec3(0.21, 0.53 - u_anim.w, 0.77));
        d = clamp(d - (m.g * 0.6 + m.b * 0.4) * 0.3 * (1.0 - d), 0.0, 1.0);
    }
    return d;
}
void main() {
    vec3 d = normalize(mat3(u_local) * (v_obj.xyz / v_obj.w - u_cam.xyz));
    vec3 cam = u_camw.xyz;
    float p = u_camw.w;
    float storm = smoothstep(0.55, 0.95, p);
    many = smoothstep(0.45, 0.9, p); /* the storm brings more clouds, smaller, rather than bigger ones */
    /* The fair sky: from the horizon to the zenith, warm low down on the sun's side; the sun a white core in a wide
       warm glow. The storm darkens it. */
    float e = d.y;
    vec3 sky = mix(HORIZON, MIDSKY, smoothstep(-0.02, 0.22, e));
    sky = mix(sky, ZENITH, smoothstep(0.22, 0.95, e));
    float side = max(dot(normalize(d.xz + vec2(1e-5, 0.0)), normalize(u_sun.xz + vec2(1e-5, 0.0))), 0.0);
    sky = mix(sky, WARM, 0.4 * side * side * (1.0 - smoothstep(0.0, 0.45, e)));
    float sa = acos(clamp(dot(d, u_sun.xyz), -1.0, 1.0)), r = u_sun.w;
    float core = 1.0 - smoothstep(r * 0.2, r * 0.38, sa);
    vec3 glow = HALO * (0.55 * exp(-pow(sa / (r * 0.7), 2.0)) + 0.18 * exp(-pow(sa / (r * 3.0), 2.0)));
    sky = mix(min(sky + glow, vec3(1.0)), CORE, core);
    sky = mix(sky, PALE, 0.4 * smoothstep(0.3, 0.8, p) * (1.0 - storm));
    sky = mix(sky, STORMSKY, 0.65 * storm);
    /* The cumulus: scattered fair-weather clouds that grow in number and size as the storm comes, first where it
       gathers, then over the sun, until they close the sky. */
    float fa = acos(clamp(dot(d, u_front.xyz), -1.0, 1.0));
    /* The front: from where the storm gathers it spreads across the sky as the storm goes on, its edge ragged with
       the noise, so the clouds roll in from that side rather than thickening everywhere at once; by the end it has
       crossed the whole sky. */
    float reach = mix(0.25, 3.3, pow(smoothstep(0.15, 1.0, p), 1.5));
    float ragged = texture(u_noise, vec3(d.x * 1.7 + u_anim.x, 0.31, d.z * 1.7 + u_anim.z)).g - 0.5;
    float front = (1.0 - smoothstep(reach - 0.6, reach + 0.1, fa + ragged * 0.5)) * smoothstep(0.08, 0.4, p);
    cover = 0.26 + 0.35 * p * p + 0.42 * front + 0.25 * smoothstep(0.6, 0.9, p) * exp(-pow(sa / 0.6, 2.0));
    cover = clamp(cover, 0.0, 1.0);
    vec3 col = vec3(0.0);
    float trans = 1.0;
    float horizon = smoothstep(0.02, 0.2, e);
    if (horizon > 0.0) {
        float t0 = (BASE - cam.y) / e, t1 = min((TOP - cam.y) / e, t0 + 45.0);
        float dt = (t1 - t0) / float(STEPS);
        float t = t0 + dt * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        float mu = dot(d, u_sun.xyz);
        float phase = mix(hg(mu, 0.5), hg(mu, -0.2), 0.5);
        float fade = exp(-t0 / 170.0) * horizon;
        /* Fair: white clouds with lavender shadows; under the storm teal, as the PS2's storm sky. */
        vec3 light = mix(vec3(2.2, 2.1, 1.9), vec3(0.75, 1.0, 0.95), storm);
        vec3 albedo = mix(vec3(0.92), vec3(0.62, 0.66, 0.64), storm);
        vec3 under = mix(vec3(0.62, 0.66, 0.86), vec3(0.10, 0.30, 0.27), storm);
        vec3 over = mix(vec3(0.80, 0.86, 0.98), vec3(0.45, 0.70, 0.64), storm);
        float shade = mix(0.45, 0.8, storm);
        for (int i = 0; i < STEPS && trans > 0.02; i++, t += dt) {
            vec3 pos = cam + d * t;
            float dens = density(pos, true) * fade;
            if (dens <= 0.002) {
                continue;
            }
            /* Towards the sun: two samples near, then the rest of the deck above as thick as its cover. */
            float od = density(pos + u_sun.xyz * 3.0, false) * 3.0 +
                       density(pos + u_sun.xyz * 8.0, false) * 5.0 +
                       cover * cover * mix(0.7, 0.35, storm) * (TOP - pos.y) / max(u_sun.y, 0.15);
            float h = (pos.y - BASE) / (TOP - BASE);
            vec3 lum = albedo * (light * exp(-SIGMA * od * shade) * phase + mix(under, over, h));
            float st = exp(-SIGMA * dens * dt);
            col += trans * lum * (1.0 - st);
            trans *= st;
        }
        float ca = 1.0 - trans;
        /* The sun through the cloud in front of it: thin cloud lit white around it, thick cloud a dull glow. */
        col += THROUGH * ca * (1.0 - 0.6 * ca) * exp(-pow(sa / (r * 1.4), 2.0)) * (1.0 - 0.6 * p);
        vec3 lin = ca > 0.0 ? col / ca : vec3(0.0);
        float m = max(max(lin.r, lin.g), max(lin.b, 1e-4)); /* rolled off by its brightest, keeping its hue */
        col = lin * (mix(m, 1.0 - exp(-1.2 * m), smoothstep(0.45, 1.4, m)) / m) * ca;
    }
    o_col = vec4(sky * trans + col, 1.0);
}
