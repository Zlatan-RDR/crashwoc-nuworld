#include "gfx/cloudvol.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gfx/gl.h"
#include "gfx/pcprog.h"

#define NW_CLOUD_NOISE 64 /* the noise texture's texels across; it tiles */
#define NW_CLOUD_UNIT 9   /* its texture unit, past the ones the VU programs bind */

static struct {
    bool tried; /* made, or failed to */
    GLuint prog, vao, vbo, noise;
    GLint lv, cam, min, max, shape, sun, anim, storm, grow, tex;
    GLuint sky; /* the storm's layer over a sky dome */
    GLint sky_lv, sky_inv, sky_full, sky_cam, sky_local, sky_camw, sky_sun, sky_front, sky_anim, sky_tex;
} nw_cloud;

/* The box's corners from 0 to 1, two triangles a face; the fragment shader keeps the faces nearer the camera. */
static const float nw_cloud_box[36][3] = {
    { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 },
    { 0, 0, 1 }, { 1, 1, 1 }, { 1, 0, 1 }, { 0, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 },
    { 0, 0, 0 }, { 0, 1, 1 }, { 0, 0, 1 }, { 0, 0, 0 }, { 0, 1, 0 }, { 0, 1, 1 },
    { 1, 0, 0 }, { 1, 0, 1 }, { 1, 1, 1 }, { 1, 0, 0 }, { 1, 1, 1 }, { 1, 1, 0 },
    { 0, 0, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 0, 0, 0 }, { 1, 0, 1 }, { 1, 0, 0 },
    { 0, 1, 0 }, { 1, 1, 1 }, { 0, 1, 1 }, { 0, 1, 0 }, { 1, 1, 0 }, { 1, 1, 1 },
};

static uint32_t nw_cloud_hash(uint32_t x, uint32_t y, uint32_t z, uint32_t seed)
{
    uint32_t h = x * 0x8DA6B343u ^ y * 0xD8163841u ^ z * 0xCB1AB31Fu ^ seed * 0x165667B1u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return h;
}

static float nw_cloud_unit(uint32_t h)
{
    return (float)(h >> 8) / 16777216.0f;
}

/* Gradient noise of period cells (a power of two; x, y and z are never under 0), about -1 to 1, its lattice's gradients
   (an edge of the cube each) in grads. */
static float nw_cloud_perlin(const uint8_t *grads, int period, float x, float y, float z)
{
    static const float dirs[12][3] = { { 1, 1, 0 }, { -1, 1, 0 }, { 1, -1, 0 }, { -1, -1, 0 },
                                       { 1, 0, 1 }, { -1, 0, 1 }, { 1, 0, -1 }, { -1, 0, -1 },
                                       { 0, 1, 1 }, { 0, -1, 1 }, { 0, 1, -1 }, { 0, -1, -1 } };
    const int wrap = period - 1;
    int xi = (int)x, yi = (int)y, zi = (int)z;
    float f[3] = { x - (float)xi, y - (float)yi, z - (float)zi }, w[3];
    for (int k = 0; k < 3; k++) {
        w[k] = f[k] * f[k] * f[k] * (f[k] * (f[k] * 6.0f - 15.0f) + 10.0f);
    }
    float n[8];
    for (int k = 0; k < 8; k++) {
        int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2;
        int at = (((zi + dz) & wrap) * period + ((yi + dy) & wrap)) * period + ((xi + dx) & wrap);
        const float *g = dirs[grads[at]];
        n[k] = g[0] * (f[0] - (float)dx) + g[1] * (f[1] - (float)dy) + g[2] * (f[2] - (float)dz);
    }
    for (int k = 0; k < 4; k++) {
        n[k] = n[2 * k] + (n[2 * k + 1] - n[2 * k]) * w[0];
    }
    n[0] += (n[1] - n[0]) * w[1];
    n[2] += (n[3] - n[2]) * w[1];
    return n[0] + (n[2] - n[0]) * w[2];
}

/* 1 at the nearest of one point a cell (points in cell units, period cells a side, a power of two), 0 a cell away or
   more. The cells no nearer than the nearest point yet are left out: least is how near each comes along an axis. */
static float nw_cloud_worley(const float (*points)[3], int period, float x, float y, float z)
{
    static const int step[3] = { 0, -1, 1 };
    const int wrap = period - 1;
    const float at[3] = { x, y, z };
    int cell[3];
    float least[3][3], best = 1.0f;
    for (int k = 0; k < 3; k++) {
        cell[k] = (int)at[k];
        float f = at[k] - (float)cell[k];
        least[k][0] = 0.0f;
        least[k][1] = f * f * 0.999f; /* a little under it, whatever the sums round to */
        least[k][2] = (1.0f - f) * (1.0f - f) * 0.999f;
    }
    for (int c = 0; c < 3; c++) {
        for (int b = 0; b < 3; b++) {
            for (int a = 0; a < 3; a++) {
                if (least[2][c] + least[1][b] + least[0][a] > best) {
                    continue;
                }
                int cx = cell[0] + step[a], cy = cell[1] + step[b], cz = cell[2] + step[c];
                const float *pt = points[((cz & wrap) * period + (cy & wrap)) * period + (cx & wrap)];
                float ex = (float)cx + pt[0] - x, ey = (float)cy + pt[1] - y, ez = (float)cz + pt[2] - z;
                float d2 = ex * ex + ey * ey + ez * ez;
                best = d2 < best ? d2 : best;
            }
        }
    }
    return 1.0f - sqrtf(best);
}

static uint8_t nw_cloud_byte(float v)
{
    return (uint8_t)(v <= 0.0f ? 0 : v >= 1.0f ? 255 : (int)(v * 255.0f + 0.5f));
}

static const int nw_cloud_cells[3] = { 4, 8, 16 }; /* a tile, by octave */

/* Some of the noise's layers, worked out by a thread. */
typedef struct NwCloudSlab {
    uint8_t *texels; /* the whole noise */
    const float (*points[3])[3];
    const uint8_t *grads[3];
    int from, to;
} NwCloudSlab;

/* RGBA: R Perlin-Worley (Perlin fbm dilated by the Worley fbm of G B A), G B A Worley at 4, 8 and 16 cells a tile. */
static int nw_cloud_slab(void *user)
{
    enum { N = NW_CLOUD_NOISE };
    const NwCloudSlab *s = user;
    uint8_t *t = s->texels + (size_t)s->from * N * N * 4;
    for (int z = s->from; z < s->to; z++) {
        for (int y = 0; y < N; y++) {
            for (int x = 0; x < N; x++, t += 4) {
                float u[3] = { ((float)x + 0.5f) / N, ((float)y + 0.5f) / N, ((float)z + 0.5f) / N };
                float w[3], pn = 0.0f;
                for (int o = 0; o < 3; o++) {
                    int cells = nw_cloud_cells[o];
                    float f = (float)cells;
                    w[o] = nw_cloud_worley(s->points[o], cells, u[0] * f, u[1] * f, u[2] * f);
                    pn += nw_cloud_perlin(s->grads[o], cells, u[0] * f, u[1] * f, u[2] * f) / (float)(1 << o);
                }
                float perlin = 0.5f + 0.5f * pn / 1.75f, fbm = w[0] * 0.625f + w[1] * 0.25f + w[2] * 0.125f;
                t[0] = nw_cloud_byte(fbm + perlin * (1.0f - fbm));
                t[1] = nw_cloud_byte(w[0]);
                t[2] = nw_cloud_byte(w[1]);
                t[3] = nw_cloud_byte(w[2]);
            }
        }
    }
    return 0;
}

/* The noise, the same whatever the threads that share it. */
static uint8_t *nw_cloud_texels(void)
{
    enum { N = NW_CLOUD_NOISE, CELLS = 4 * 4 * 4 + 8 * 8 * 8 + 16 * 16 * 16, THREADS = 4 };
    uint8_t *texels = SDL_malloc((size_t)N * N * N * 4);
    float(*points)[3] = SDL_malloc(sizeof(*points) * CELLS);
    uint8_t *grads = SDL_malloc(CELLS);
    if (!texels || !points || !grads) {
        SDL_free(texels);
        SDL_free(points);
        SDL_free(grads);
        return NULL;
    }
    NwCloudSlab slab[THREADS];
    size_t at = 0;
    for (int o = 0; o < 3; o++) {
        int p = nw_cloud_cells[o];
        for (int i = 0; i < p * p * p; i++) {
            float *pt = points[at + (size_t)i];
            uint32_t h = nw_cloud_hash((uint32_t)i, (uint32_t)p, 1u, 0x5EEDu);
            pt[0] = nw_cloud_unit(h);
            pt[1] = nw_cloud_unit(nw_cloud_hash(h, 2u, (uint32_t)p, 0x5EEDu));
            pt[2] = nw_cloud_unit(nw_cloud_hash(h, 3u, (uint32_t)p, 0x5EEDu));
            grads[at + (size_t)i] = (uint8_t)(nw_cloud_hash((uint32_t)i, (uint32_t)p, 7u, 0xC10Du) % 12u);
        }
        for (int k = 0; k < THREADS; k++) {
            slab[k].points[o] = (const float(*)[3])(points + at);
            slab[k].grads[o] = grads + at;
        }
        at += (size_t)(p * p * p);
    }
    SDL_Thread *threads[THREADS] = { NULL };
    for (int k = 0; k < THREADS; k++) {
        slab[k].texels = texels;
        slab[k].from = N * k / THREADS;
        slab[k].to = N * (k + 1) / THREADS;
        if (k) {
            threads[k] = SDL_CreateThread(nw_cloud_slab, "cloud noise", &slab[k]);
        }
    }
    for (int k = 0; k < THREADS; k++) {
        if (!threads[k]) {
            nw_cloud_slab(&slab[k]); /* the first is this thread's, and any that no thread could be made for */
        }
    }
    for (int k = 0; k < THREADS; k++) {
        SDL_WaitThread(threads[k], NULL);
    }
    SDL_free(points);
    SDL_free(grads);
    return texels;
}

/* The programs, the box and the noise, once; false when any is missing. */
static bool nw_cloud_init(void)
{
    if (nw_cloud.tried) {
        return nw_cloud.prog && nw_cloud.sky && nw_cloud.noise;
    }
    nw_cloud.tried = true;
    uint64_t start = SDL_GetTicksNS();
    nw_cloud.prog = nw_pc_program("cloudvol.vert.glsl", "cloudvol.frag.glsl", NULL, false);
    nw_cloud.sky = nw_pc_program("cloudsky.vert.glsl", "cloudsky.frag.glsl", NULL, false);
    if (!nw_cloud.prog || !nw_cloud.sky) {
        return false;
    }
    nw_cloud.lv = glGetUniformLocation(nw_cloud.prog, "u_lv");
    nw_cloud.cam = glGetUniformLocation(nw_cloud.prog, "u_cam");
    nw_cloud.min = glGetUniformLocation(nw_cloud.prog, "u_min");
    nw_cloud.max = glGetUniformLocation(nw_cloud.prog, "u_max");
    nw_cloud.shape = glGetUniformLocation(nw_cloud.prog, "u_shape");
    nw_cloud.sun = glGetUniformLocation(nw_cloud.prog, "u_sun");
    nw_cloud.anim = glGetUniformLocation(nw_cloud.prog, "u_anim");
    nw_cloud.storm = glGetUniformLocation(nw_cloud.prog, "u_storm");
    nw_cloud.grow = glGetUniformLocation(nw_cloud.prog, "u_grow");
    nw_cloud.tex = glGetUniformLocation(nw_cloud.prog, "u_noise");
    nw_cloud.sky_lv = glGetUniformLocation(nw_cloud.sky, "u_lv");
    nw_cloud.sky_inv = glGetUniformLocation(nw_cloud.sky, "u_inv");
    nw_cloud.sky_full = glGetUniformLocation(nw_cloud.sky, "u_full");
    nw_cloud.sky_cam = glGetUniformLocation(nw_cloud.sky, "u_cam");
    nw_cloud.sky_local = glGetUniformLocation(nw_cloud.sky, "u_local");
    nw_cloud.sky_camw = glGetUniformLocation(nw_cloud.sky, "u_camw");
    nw_cloud.sky_sun = glGetUniformLocation(nw_cloud.sky, "u_sun");
    nw_cloud.sky_front = glGetUniformLocation(nw_cloud.sky, "u_front");
    nw_cloud.sky_anim = glGetUniformLocation(nw_cloud.sky, "u_anim");
    nw_cloud.sky_tex = glGetUniformLocation(nw_cloud.sky, "u_noise");

    glGenVertexArrays(1, &nw_cloud.vao);
    glGenBuffers(1, &nw_cloud.vbo);
    glBindVertexArray(nw_cloud.vao);
    glBindBuffer(GL_ARRAY_BUFFER, nw_cloud.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(nw_cloud_box), nw_cloud_box, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), NULL);
    glBindVertexArray(0);

    uint8_t *texels = nw_cloud_texels();
    if (texels) {
        glGenTextures(1, &nw_cloud.noise);
        glActiveTexture(GL_TEXTURE0 + NW_CLOUD_UNIT);
        glBindTexture(GL_TEXTURE_3D, nw_cloud.noise);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, NW_CLOUD_NOISE, NW_CLOUD_NOISE, NW_CLOUD_NOISE, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, texels);
        glActiveTexture(GL_TEXTURE0);
        SDL_free(texels);
    }
    SDL_Log("clouds: noise and programs ready in %.1f ms", (double)(SDL_GetTicksNS() - start) / 1e6);
    return nw_cloud.noise != 0;
}

bool nw_cloudvol_invert(const float m[16], float out[16])
{
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] +
             m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] -
             m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] +
             m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] -
              m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] -
             m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] +
             m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] -
             m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] +
              m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] +
             m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] -
             m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] +
              m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] -
              m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] -
             m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] +
             m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] -
              m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] +
              m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!(fabsf(det) > 1e-30f) || !isfinite(det)) {
        return false;
    }
    for (int i = 0; i < 16; i++) {
        out[i] = inv[i] / det;
    }
    return true;
}

/* The camera in lv's object space: the point lv takes to x = y = w = 0, row 2 of the inverse as a row vector times
   it is. False when lv has no inverse or no camera. */
static bool nw_cloud_camera(const float lv[16], float cam[4], float inv[16])
{
    if (!nw_cloudvol_invert(lv, inv) || !(fabsf(inv[11]) > 1e-30f)) {
        return false;
    }
    cam[0] = inv[8] / inv[11];
    cam[1] = inv[9] / inv[11];
    cam[2] = inv[10] / inv[11];
    cam[3] = 0.0f;
    return true;
}

static void nw_cloud_normalise(float v[4])
{
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int c = 0; c < 3 && len > 0.0f; c++) {
        v[c] /= len;
    }
}

static void nw_cloud_noise(void)
{
    glActiveTexture(GL_TEXTURE0 + NW_CLOUD_UNIT);
    glBindTexture(GL_TEXTURE_3D, nw_cloud.noise);
    glActiveTexture(GL_TEXTURE0);
}

bool nw_cloudvol_ready(void)
{
    return nw_cloud_init();
}

unsigned int nw_cloudvol_noise(void)
{
    return nw_cloud_init() ? nw_cloud.noise : 0;
}

bool nw_cloudvol_draw(const NwGpuCloud *cloud, const float local[16], const float lv[16], float seconds, float storm)
{
    float cam[4], inv[16];
    if (!nw_cloud_init() || !nw_cloud_camera(lv, cam, inv)) {
        return false;
    }
    bool inside = true;
    for (int k = 0; k < 3; k++) {
        float lo = SDL_min(cloud->min[k], cloud->max[k]), hi = SDL_max(cloud->min[k], cloud->max[k]);
        float margin = (hi - lo) * 0.01f;
        inside = inside && cam[k] > lo - margin && cam[k] < hi + margin;
    }

    /* Towards the sun in the cloud's space. The scene's sun is a card in the sky, so its light comes the way the camera
       sees it, as from far off: from the camera to the card, in object space through the inverse of the cloud's axes,
       then scaled as the cloud's space is. Without a sun, from above and to the side. */
    float sun[4] = { 0.35f, 0.85f, -0.4f, 0.0f };
    float axes[16] = { local[0], local[1], local[2], 0, local[4], local[5], local[6], 0,
                       local[8], local[9], local[10], 0, 0, 0, 0, 1 }, axinv[16];
    if (cloud->sun_ok && nw_cloudvol_invert(axes, axinv)) {
        float d[3] = { cloud->sun[0] - local[12], cloud->sun[1] - local[13], cloud->sun[2] - local[14] };
        for (int c = 0; c < 3; c++) {
            sun[c] = (d[0] * axinv[c] + d[1] * axinv[4 + c] + d[2] * axinv[8 + c] - cam[c]) * cloud->shape[c];
        }
    }
    nw_cloud_normalise(sun);
    /* Speeds in tiles a second that are whole turns in the 10000 s the clock wraps at, so it wraps unseen: the drift
       along the wind, and two rises of the billows at different speeds, so they churn rather than slide. */
    const float anim[4] = { fmodf(seconds * 0.006f, 1.0f), fmodf(seconds * 0.017f, 1.0f),
                            fmodf(seconds * 0.004f, 1.0f), fmodf(seconds * 0.03f, 1.0f) };
    const float bmin[4] = { cloud->min[0], cloud->min[1], cloud->min[2], 0.0f };
    const float bmax[4] = { cloud->max[0], cloud->max[1], cloud->max[2], 0.0f };
    const float shape[4] = { cloud->shape[0], cloud->shape[1], cloud->shape[2], cloud->seed };
    /* How much the cutscene has grown the card since the scene placed it, per axis: the billows keep their size in the
       world as it grows, so new ones come up at its edges rather than the old ones swelling as a picture does. */
    float grow[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
    for (int k = 0; k < 3; k++) {
        float len = sqrtf(local[4 * k] * local[4 * k] + local[4 * k + 1] * local[4 * k + 1] +
                          local[4 * k + 2] * local[4 * k + 2]);
        grow[k] = cloud->shape[k] > 0.0f && len > 0.0f ? len / cloud->shape[k] : 1.0f;
    }
    /* As the storm's own clouds close the sky the card's cloud spreads and thins into them: its edge eats in, the thin
       parts first, and what is left fades into the deck, with no step. */
    if (storm >= 0.97f) {
        return true; /* gone into the storm's clouds */
    }
    float erode = SDL_clamp((storm - 0.62f) / 0.33f, 0.0f, 1.0f);
    float fade = 1.0f - SDL_clamp((storm - 0.8f) / 0.17f, 0.0f, 1.0f);
    const float weather[4] = { storm, erode * erode * (3.0f - 2.0f * erode) * 0.9f, fade * fade * (3.0f - 2.0f * fade),
                               0.0f };

    nw_gl_colour_use(nw_cloud.prog);
    glUniformMatrix4fv(nw_cloud.lv, 1, GL_FALSE, lv);
    glUniform4fv(nw_cloud.cam, 1, cam);
    glUniform4fv(nw_cloud.min, 1, bmin);
    glUniform4fv(nw_cloud.max, 1, bmax);
    glUniform4fv(nw_cloud.shape, 1, shape);
    glUniform4fv(nw_cloud.sun, 1, sun);
    glUniform4fv(nw_cloud.anim, 1, anim);
    glUniform4fv(nw_cloud.storm, 1, weather);
    glUniform4fv(nw_cloud.grow, 1, grow);
    glUniform1i(nw_cloud.tex, NW_CLOUD_UNIT);
    nw_cloud_noise();
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    /* From inside the near faces are behind the camera: the far ones draw, over whatever is in the box. */
    glDepthFunc(inside ? GL_ALWAYS : GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glBindVertexArray(nw_cloud.vao);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    return true;
}

bool nw_cloudvol_sky(const NwGpuMesh *dome, const float local[16], const float lv[16], float seconds,
                     const NwCloudSky *sky)
{
    float cam[4], inv[16];
    if (!dome->vao || !nw_cloud_init() || !nw_cloud_camera(lv, cam, inv)) {
        return false;
    }
    const NwGpuCloud *cloud = &dome->cloud;
    float camw[4], sun[4] = { 0.35f, 0.85f, -0.4f, 0.0f }, front[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    for (int c = 0; c < 3; c++) {
        camw[c] = cam[0] * local[c] + cam[1] * local[4 + c] + cam[2] * local[8 + c] + local[12 + c];
    }
    camw[3] = sky->storm;
    /* The sun the way the camera sees it: its card when the frame has it (as large as the card), else the scene's
       sun, as large as its card looks from the beach. */
    const float *at = sky->sun_on ? sky->sun_at : cloud->sun_ok ? cloud->sun : NULL;
    for (int c = 0; c < 3; c++) {
        if (at) {
            sun[c] = at[c] - camw[c];
        }
        front[c] = cloud->front[c] - camw[c];
    }
    float dist = sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
    nw_cloud_normalise(sun);
    nw_cloud_normalise(front);
    sun[3] = sky->sun_on && dist > 0.0f ? atanf(sky->sun_radius / dist) : 0.2f;
    const float anim[4] = { fmodf(seconds * 0.03f, 1.0f), 0.0f, fmodf(seconds * 0.012f, 1.0f),
                            fmodf(seconds * 0.02f, 1.0f) };

    static const float dome_pass[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, screen_pass[4] = { 1.0f, 0.0f, 0.0f, 0.0f };

    nw_gl_colour_use(nw_cloud.sky);
    glUniformMatrix4fv(nw_cloud.sky_lv, 1, GL_FALSE, lv);
    glUniformMatrix4fv(nw_cloud.sky_inv, 1, GL_FALSE, inv);
    glUniform4fv(nw_cloud.sky_full, 1, dome_pass);
    glUniformMatrix4fv(nw_cloud.sky_local, 1, GL_FALSE, local);
    glUniform4fv(nw_cloud.sky_cam, 1, cam);
    glUniform4fv(nw_cloud.sky_camw, 1, camw);
    glUniform4fv(nw_cloud.sky_sun, 1, sun);
    glUniform4fv(nw_cloud.sky_front, 1, front);
    glUniform4fv(nw_cloud.sky_anim, 1, anim);
    glUniform1i(nw_cloud.sky_tex, NW_CLOUD_UNIT);
    nw_cloud_noise();
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glBindVertexArray(dome->vao);
    glDrawElements(GL_TRIANGLES, (GLsizei)(dome->mesh.ntris * 3), GL_UNSIGNED_INT, NULL);
    glUniform4fv(nw_cloud.sky_full, 1, screen_pass);
    glBindVertexArray(nw_cloud.vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    return true;
}

void nw_cloudvol_shutdown(void)
{
    if (nw_cloud.prog) {
        nw_gl_colour_delete(nw_cloud.prog);
    }
    if (nw_cloud.sky) {
        nw_gl_colour_delete(nw_cloud.sky);
    }
    if (nw_cloud.vao) {
        glDeleteVertexArrays(1, &nw_cloud.vao);
        glDeleteBuffers(1, &nw_cloud.vbo);
    }
    if (nw_cloud.noise) {
        glDeleteTextures(1, &nw_cloud.noise);
    }
    memset(&nw_cloud, 0, sizeof(nw_cloud));
}
