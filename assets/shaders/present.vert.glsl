/* The rectangle u_rect of a surface over the whole view (gfx/backend.c): v_pos its texels, for present.frag.glsl. */
uniform vec4 u_rect;
out vec2 v_pos;
void main()
{
    vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    v_pos = mix(u_rect.xy, u_rect.zw, c);
    gl_Position = vec4(c * 2.0 - 1.0, 0.0, 1.0);
}
