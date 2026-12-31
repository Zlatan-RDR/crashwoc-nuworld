#version 330 core
/* A triangle over the whole view (gfx/backend.c, nw_be_view_program): uv from 0 to 1 across it, ndc from -1 to 1. */
out vec2 uv;
out vec2 ndc;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    ndc = p * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
