/* A hero's silhouette (gfx/vu.c), under vu.vert.glsl: flat, at a quarter of the alpha. */
out vec4 o_col;
void main()
{
    o_col = vec4(1.0, 1.0, 1.0, 0.25);
}
