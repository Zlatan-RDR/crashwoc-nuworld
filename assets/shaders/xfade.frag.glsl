#version 330 core
/* The opening's cross-dissolve (gfx/backend.c, nw_xf_draw): the frame kept from before it, at the opacity alpha.x. */
uniform sampler2D kept;
uniform vec4 alpha;
in vec2 uv;
out vec4 colour;
void main() { colour = vec4(texture(kept, uv).rgb, alpha.x); }
