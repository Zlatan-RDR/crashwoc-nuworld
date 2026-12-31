/* The storm (gfx/cloudvol.c) over a sky dome: its own triangles again, at their depth, each pixel the sky the way it
   looks; then a triangle over the whole screen at the far plane for the sky the dome leaves open, which only the
   clear Z passes. v_obj is a point on the pixel's ray in the dome's object space, homogeneous. */
layout(location = 0) in vec4 a_pos;
uniform mat4 u_lv;
uniform mat4 u_inv; /* lv's inverse */
uniform vec4 u_full; /* x 1: the screen's triangle */
out vec4 v_obj;
void main() {
    if (u_full.x > 0.0) {
        vec2 c = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
        v_obj = u_inv * vec4(c, 0.0, 1.0);
        gl_Position = vec4(c, 1.0, 1.0);
    } else {
        v_obj = vec4(a_pos.xyz, 1.0);
        gl_Position = u_lv * vec4(a_pos.xyz, 1.0);
    }
}
