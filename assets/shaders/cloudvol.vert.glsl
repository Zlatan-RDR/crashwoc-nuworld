/* The box a volumetric cloud is marched in (gfx/cloudvol.c): its corners from 0 to 1, laid from u_min to u_max. */
layout(location = 0) in vec3 a_pos;
uniform mat4 u_lv;
uniform vec4 u_min, u_max;
out vec3 v_obj;
void main() {
    v_obj = mix(u_min.xyz, u_max.xyz, a_pos);
    gl_Position = u_lv * vec4(v_obj, 1.0);
}
