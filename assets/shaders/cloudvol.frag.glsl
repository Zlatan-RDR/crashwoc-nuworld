/* A volumetric cloud (gfx/cloudvol.c), marched in the cloud's own space (object space times u_shape), where the box
   is centre c, half size e. The shape is a cumulus building into a storm cell: a flat base under towers of round
   puffs, each rising and breathing on its own beat, its surface pushed in and out by the Worley billows and the
   Perlin-Worley of the noise (a signed distance in half heights), its edges eroded by finer noise, wispy under and
   billowing on top. The noise keeps its size in the world as the cutscene grows the card (u_grow), so the cloud
   builds new billows at its edges instead of swelling like a picture, and two layers of it rise at different speeds,
   so the billows churn. Light: the sun's transmittance a few steps towards it, a two-lobe Henyey-Greenstein phase
   (the bright rim against the sun), the sky's ambient by height; as the storm comes it gets thicker and heavier, its
   tops still in the sun and its base darker. Extinction is per the cloud's height, so it looks the same at any size.
   The colour is premultiplied, its highlights rolled off. */
uniform vec4 u_cam; /* the camera, object space */
uniform vec4 u_min, u_max;
uniform vec4 u_shape; /* object to cloud space; w the seed */
uniform vec4 u_sun; /* towards the sun, cloud space, unit */
uniform vec4 u_anim; /* x z the drift, y the billows' rise, w the detail's rise and the puffs' beat, in turns */
uniform vec4 u_storm; /* x how far the storm is, 0-1; y how far eroded; z how much of the cloud is left */
uniform vec4 u_grow; /* xyz how far the cutscene has grown the card since the scene placed it */
uniform sampler3D u_noise;
in vec3 v_obj;
out vec4 o_col;
const int STEPS = 64;
const float EXTINCTION = 9.0;
/* A building cumulus, grey-white, turning heavy and slate as the storm gathers */
const vec3 ALBEDO = vec3(0.70, 0.71, 0.74);
const vec3 HEAVY = vec3(0.40, 0.42, 0.47);
const vec3 SUN = vec3(2.7, 2.5, 2.25);
const vec3 SKY_HIGH = vec3(0.55, 0.63, 0.76);
const vec3 SKY_LOW = vec3(0.16, 0.18, 0.23);
/* Under the storm's deck, as the sky's own clouds are lit there: teal, as the PS2's storm sky */
const vec3 STORM_ALBEDO = vec3(0.50, 0.53, 0.52);
const vec3 STORM_LIGHT = vec3(0.75, 1.0, 0.95);
const vec3 STORM_LOW = vec3(0.10, 0.30, 0.27);
const vec3 STORM_HIGH = vec3(0.45, 0.70, 0.64);
const int PUFFS = 12;
/* x in the cloud's half width, y and the radius in its half height: a base row, then towers over its middle */
const vec3 PUFF[PUFFS] = vec3[](vec3(-0.82, -0.46, 0.38), vec3(-0.52, -0.36, 0.48), vec3(-0.18, -0.30, 0.54),
                                vec3(0.18, -0.30, 0.56), vec3(0.52, -0.38, 0.48), vec3(0.82, -0.48, 0.36),
                                vec3(-0.40, 0.06, 0.48), vec3(-0.02, 0.16, 0.60), vec3(0.36, 0.04, 0.50),
                                vec3(-0.20, 0.50, 0.42), vec3(0.16, 0.58, 0.40), vec3(0.46, 0.40, 0.32));
vec3 c, e, g;
float tile, aspect, flip, amp;
float hg(float mu, float g) {
    return (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5);
}
/* p in the cloud's space; returns 0-1 */
float density(vec3 p, bool fine) {
    vec3 m = (p - c) / e.y; /* round: units of the half height */
    m.x *= flip;
    float sd = -1.0;
    for (int i = 0; i < PUFFS; i++) {
        float beat = u_anim.w * 6.2831853 * 2.0 + float(i) * 1.7;
        vec3 pc = vec3(PUFF[i].x * aspect * 0.82, PUFF[i].y + 0.05 * sin(beat), 0.0);
        float r = PUFF[i].z * (1.0 + 0.07 * sin(beat * 1.3 + 0.5));
        sd = max(sd, r - length((m - pc) * vec3(1.0, 1.0, 1.25)));
    }
    sd = min(sd, (m.y + 0.78) * 0.8); /* the flat base */
    sd = min(sd, min(aspect - abs(m.x), min(1.0 - abs(m.y), e.z / e.y - abs(m.z))));
    if (sd < -0.4) {
        return 0.0;
    }
    /* In the world's size about the centre: as the card grows the billows stay, and more come up at its edges. */
    vec3 q = (p - c) * g / tile + u_shape.w;
    vec4 a = texture(u_noise, q + vec3(u_anim.x, -u_anim.y, u_anim.z));
    vec4 b = texture(u_noise, q * 1.37 + vec3(0.41 + u_anim.z, 0.23 - u_anim.y * 1.7, 0.67 + u_anim.x));
    float billow = mix(a.g * 0.55 + a.b * 0.30 + a.a * 0.15, b.g * 0.55 + b.b * 0.30 + b.a * 0.15, 0.45);
    float pw = mix(a.r, b.r, 0.45);
    float field = sd + ((billow - 0.55) * 0.8 + (pw - 0.75) * 0.25) * amp * smoothstep(-0.4, -0.1, sd);
    if (fine && field > -0.2 && field < 0.35) {
        vec4 hi = texture(u_noise, q * 3.1 + vec3(0.37, 0.61 - u_anim.w, 0.11));
        float h = clamp((m.y + 0.78) * 0.9, 0.0, 1.0);
        float f = hi.g * 0.65 + hi.b * 0.35;
        field -= mix(f, 1.0 - f, h) * 0.2;
    }
    return smoothstep(u_storm.y, u_storm.y + 0.2, field) * u_storm.z;
}
void main() {
    vec3 s = u_shape.xyz;
    vec3 ro = u_cam.xyz * s;
    vec3 rd = (v_obj - u_cam.xyz) * s;
    float at = length(rd);
    rd /= at;
    vec3 bmin = min(u_min.xyz * s, u_max.xyz * s), bmax = max(u_min.xyz * s, u_max.xyz * s);
    c = (bmin + bmax) * 0.5;
    e = (bmax - bmin) * 0.5;
    g = max(u_grow.xyz, vec3(0.05));
    tile = 2.4 * e.y;
    aspect = e.x / e.y;
    flip = u_shape.w > 0.2 ? -1.0 : 1.0;
    /* The billows' depth in half heights, as large in the world as the card grows: shallower against it. */
    amp = inversesqrt(max((g.x + g.y) * 0.5, 1.0));
    vec3 t0 = (bmin - ro) / rd, t1 = (bmax - ro) / rd;
    vec3 tlo = min(t0, t1), thi = max(t0, t1);
    float tin = max(max(tlo.x, tlo.y), tlo.z), tout = min(min(thi.x, thi.y), thi.z);
    /* Outside the box a face past the middle of the ray through it is a far face: the near one draws that ray. */
    if (tout <= max(tin, 0.0) || (tin > 0.0 && at > 0.5 * (tin + tout))) {
        discard;
    }
    tin = max(tin, 0.0);
    float dt = (tout - tin) / float(STEPS);
    float t = tin + dt * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float mu = dot(rd, u_sun.xyz);
    float phase = mix(hg(mu, 0.65), hg(mu, -0.2), 0.5);
    float heavy = smoothstep(0.0, 0.5, u_storm.x); /* the storm gathering in it */
    float sigma = EXTINCTION * (1.0 + 0.9 * heavy) / e.y;
    float storm = smoothstep(0.55, 0.95, u_storm.x);
    vec3 albedo = mix(mix(ALBEDO, HEAVY, heavy), STORM_ALBEDO, storm), light = mix(SUN, STORM_LIGHT, storm);
    vec3 low = mix(SKY_LOW, STORM_LOW, storm), high = mix(SKY_HIGH, STORM_HIGH, storm);
    vec3 col = vec3(0.0);
    float trans = 1.0;
    for (int i = 0; i < STEPS && trans > 0.01; i++, t += dt) {
        vec3 p = ro + rd * t;
        float d = density(p, true);
        if (d <= 0.002) {
            continue;
        }
        float od = 0.0, ls = e.y * 0.08;
        vec3 lp = p;
        for (int k = 0; k < 5; k++) {
            lp += u_sun.xyz * ls;
            od += density(lp, k < 1) * ls;
            ls *= 1.7;
        }
        /* The sun straight through, and a softer second term for the light scattered on inside, which a thick cloud
           lives on */
        float lit = (exp(-sigma * od * 0.5) + 0.3 * exp(-sigma * od * 0.12)) *
              (1.0 - 0.5 * exp(-sigma * d * e.y * 0.4));
        /* The ambient by height: the base in the cloud's own shadow, darker the heavier it is */
        float h = clamp(((p.y - c.y) / e.y + 0.78) * 0.6, 0.0, 1.0);
        vec3 amb = mix(low * (1.0 - 0.5 * heavy), high, h * h);
        vec3 lum = albedo * (light * lit * phase + amb);
        float st = exp(-sigma * d * dt);
        col += trans * lum * (1.0 - st);
        trans *= st;
    }
    if (trans > 0.997) {
        discard;
    }
    float a = 1.0 - trans;
    vec3 lin = col / a;
    float m = max(max(lin.r, lin.g), max(lin.b, 1e-4)); /* rolled off by its brightest, keeping its hue */
    col = lin * (mix(m, 1.0 - exp(-1.2 * m), smoothstep(0.45, 1.4, m)) / m) * a;
    o_col = vec4(col, a);
}
