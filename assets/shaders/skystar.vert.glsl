#version 330 core
/* sky.frag.glsl's SKY_STAR (gfx/backend.c): a star's square on the screen, as wide as its light goes: 20 pixels for a
   bright one's halo and cross, else its disc and a pixel round it. Its direction from the stars' field, which turns,
   into the camera's. */
layout(location = 0) in vec4 a_star;
layout(location = 1) in vec2 a_look;
uniform vec4 uright, uup, ufwd, lens;
out vec2 uv;
flat out vec4 vstar;
flat out vec2 vlook;
void main() {
    float a = lens.z * 0.0025, ca = cos(a), sa = sin(a);
    vec3 d = vec3(ca * a_star.x - sa * a_star.z, a_star.y, sa * a_star.x + ca * a_star.z);
    vec3 v = vec3(dot(d, uright.xyz), dot(d, uup.xyz), dot(d, ufwd.xyz));
    float reach = (a_star.w > 0.5 ? (a_look.x > 0.75 ? 20.0 : 3.5) : 2.6) * lens.w;
    vec2 t = v.xy / max(v.z, 1e-3), corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    vec2 ndc = (t + corner * reach * (1.0 + dot(t, t))) / lens.xy; /* an angle is wider off the middle */
    uv = ndc * 0.5 + 0.5;
    vstar = a_star;
    vlook = a_look;
    gl_Position = v.z > 0.1 ? vec4(ndc, 0.0, 1.0) : vec4(2.0, 2.0, 2.0, 1.0); /* behind: nowhere */
}
