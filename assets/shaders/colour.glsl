/* Put after the #version line of every colour program's fragment shader (gfx/gl.c, nw_gl_colour_source). They all
   receive the same output boundary. A physical material can call nw_hdr_output to identify an already-linear result;
   retail shaders otherwise decode their display-space result here. */
uniform bool nw_hdr;
uniform bool nw_hdr_texture;
bool nw_hdr_written = false;
vec3 nw_hdr_decode(vec3 c) { float m=max(max(c.r,c.g),max(c.b,1.0)); return pow(max(c/m,vec3(0)),vec3(2.2))*m; }
vec3 nw_hdr_encode(vec3 c) { float m=max(max(c.r,c.g),max(c.b,1.0)); return pow(max(c/m,vec3(0)),vec3(1.0/2.2))*m; }
vec3 nw_hdr_output(vec3 c) { nw_hdr_written=true; return c; }
vec4 nw_hdr_sample(vec4 c) { if(nw_hdr_texture) c.rgb=nw_hdr_encode(c.rgb); return c; }
/* The fog a draw takes by its own depth (nw_gl_fog): the scene behind it has its fog already. */
uniform vec4 nw_fog; /* linear colour; opacity, 0: none */
uniform vec4 nw_fog_ramp; /* near, far, the frame's depth: z scale, z offset */
uniform vec4 nw_fog_how; /* model (1 cosine, 2 exponential, 3 the game's cosine), density, the clear's floor and cut
                            (0: none) */
uniform mat4 nw_fog_inv; /* exponential: clip space to the world */
uniform vec4 nw_fog_view; /* exponential: the view in the target, x y width height */
uniform int nw_fog_kind; /* how this draw blends: 0 no fog, 1 over, 2 added, 3 by its alpha alone */
float nw_fog_amount() {
  if (nw_fog.a <= 0.0) return 0.0;
  float d = gl_FragCoord.z, a;
  if (nw_fog_how.x == 2.0) {
    vec4 at = nw_fog_inv * vec4((gl_FragCoord.xy - nw_fog_view.xy) / nw_fog_view.zw * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    a = 1.0 - exp(-nw_fog_how.y * distance(at.xyz / at.w, nw_fog_inv[2].xyz / nw_fog_inv[2].w));
  } else {
    float z = nw_fog_ramp.z / max((1.0 - d) * 8388607.0 - nw_fog_ramp.w, 1e-6);
    /* The game's own curve (3) and, on an 8-bit target, its steps: pcfog.frag.glsl's pc_fog_cosine, pc_fog_steps. */
    float q = clamp((z - nw_fog_ramp.x) / (nw_fog_ramp.y - nw_fog_ramp.x), 0.0, 1.0);
    bool game = nw_fog_how.x == 3.0;
    a = 0.5 * (1.0 - cos(3.14159265358979 * q));
    if (game && !nw_hdr) a = floor(floor(a * 128.0 + 1.0 / 65536.0) * 510.0 / 256.0) / 255.0;
    if (nw_fog_how.z > 0.0) {
      if (a < 128.0 / 255.0 && z >= nw_fog_how.z) a = 128.0 / 255.0;
      else if (a >= 128.0 / 255.0 && z <= nw_fog_how.w) a = 0.0;
    }
    if (game && !nw_hdr) {
      float o = floor(nw_fog.a * 16384.0 / 255.0 + 1.0 / 64.0);
      return min(floor(o * floor(a * 255.0 + 0.5) / 128.0 + 1.0 / 1024.0), 255.0) / 128.0;
    }
  }
  return nw_fog.a * a;
}
vec3 nw_fog_colour() { return nw_hdr ? nw_fog.rgb : nw_hdr_encode(nw_fog.rgb); }
/* A colour read from the scene behind this fragment, in the target's own space, as it was before the fog between here
   and the eye: the fragment's own fog gives it back. */
vec3 nw_fog_behind(vec3 c) {
  if (nw_fog_kind == 0) return c;
  float t = 1.0 - nw_fog_amount();
  if (t >= 1.0) return c;
  vec3 f = nw_fog_colour();
  c = max(f + (c - f) / max(t, 1.0 / 64.0), vec3(0.0));
  return nw_hdr ? c : min(c, vec3(1.0));
}
vec4 nw_fog_over(vec4 c) {
  if (nw_fog_kind == 0 || nw_fog_kind == 4 || nw_fog.a <= 0.0) return c;
  float a = nw_fog_amount();
  /* Only its alpha weighs what is behind, which has its fog on it: what the weighing takes of that fog is the colour
     the blend adds (nw_gl_fog_draw). Behind kept by one less the alpha (3), or by the alpha (5). */
  if (nw_fog_kind == 3) { c.rgb = nw_fog_colour() * (a * min(c.a, 1.0)); return c; }
  if (nw_fog_kind == 5) { c.rgb = nw_fog_colour() * (a * (1.0 - min(c.a, 1.0))); return c; }
  /* The fog alone, for a blend that keeps the larger (nw_gl_fog_floor). */
  if (nw_fog_kind == 6) { c.rgb = nw_fog_colour() * a; return c; }
  if (a <= 0.0) return c;
  if (!nw_hdr) c.rgb = clamp(c.rgb, vec3(0.0), vec3(1.0));
  if (nw_fog_kind == 1) c.rgb = mix(c.rgb, nw_fog_colour(), a);
  else c.rgb *= 1.0 - a;
  return c;
}
#define main nw_colour_material
