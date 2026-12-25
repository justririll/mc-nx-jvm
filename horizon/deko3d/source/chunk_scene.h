// Deterministic synthetic Minecraft-like chunk scene shared by the deko3d demo and the host Mesa
// OpenGL visual reference. The atlas tiles are symmetric so sampling origin differences cannot alter
// the intended image; all geometry, camera and texture data are generated from the same C code.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define SCENE_W 1280
#define SCENE_H 720
#define SCENE_ATLAS_SIZE 256
#define SCENE_TILE 64
#define SCENE_MAX_VERTS 16384
#define SCENE_MAX_INDICES 49152

typedef struct {
    float pos[3];
    float uv[2];
    float shade;
} SceneVertex;

typedef struct {
    SceneVertex verts[SCENE_MAX_VERTS];
    uint16_t indices[SCENE_MAX_INDICES];
    int vertex_count;
    int index_count;
    uint8_t atlas[SCENE_ATLAS_SIZE * SCENE_ATLAS_SIZE * 4];
    float mvp[16];
} SceneData;

static void scene_mat4_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            double sum = 0.0;
            for (int k = 0; k < 4; k++) sum += (double)a[k * 4 + row] * (double)b[col * 4 + k];
            r[col * 4 + row] = (float)sum;
        }
    }
    memcpy(out, r, sizeof r);
}

static void scene_look_at(float m[16], const float eye[3], const float center[3], const float up[3]) {
    float f[3] = { center[0] - eye[0], center[1] - eye[1], center[2] - eye[2] };
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    f[0] /= fl; f[1] /= fl; f[2] /= fl;
    float s[3] = { f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0] };
    float sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    s[0] /= sl; s[1] /= sl; s[2] /= sl;
    float u[3] = { s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0] };
    memset(m, 0, 16 * sizeof(float));
    m[0] = s[0]; m[4] = s[1]; m[8] = s[2];
    m[1] = u[0]; m[5] = u[1]; m[9] = u[2];
    m[2] = -f[0]; m[6] = -f[1]; m[10] = -f[2];
    m[12] = -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]);
    m[13] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]);
    m[14] = f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2];
    m[15] = 1.0f;
}

static void scene_perspective_zo(float m[16], float fovy_rad, float aspect, float near_z, float far_z) {
    memset(m, 0, 16 * sizeof(float));
    float f = 1.0f / tanf(fovy_rad * 0.5f);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = far_z / (near_z - far_z);
    m[11] = -1.0f;
    m[14] = (near_z * far_z) / (near_z - far_z);
}

static uint32_t scene_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

static void scene_put_px(SceneData *s, int tile, int x, int y, int r, int g, int b, int a) {
    if (x < 0 || y < 0 || x >= SCENE_TILE || y >= SCENE_TILE) return;
    int col = tile & 3, row = tile >> 2;
    int px = col * SCENE_TILE + x, py = row * SCENE_TILE + y;
    uint8_t *p = &s->atlas[(py * SCENE_ATLAS_SIZE + px) * 4];
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b; p[3] = (uint8_t)a;
}

static void scene_build_atlas(SceneData *s) {
    memset(s->atlas, 0, sizeof s->atlas);
    for (int t = 0; t < 16; t++) {
        for (int y = 0; y < SCENE_TILE; y++) {
            for (int x = 0; x < SCENE_TILE; x++) {
                int sx = x < SCENE_TILE / 2 ? x : SCENE_TILE - 1 - x;
                int sy = y < SCENE_TILE / 2 ? y : SCENE_TILE - 1 - y;
                uint32_t h = scene_hash((uint32_t)(t * 1009 + sx * 37 + sy * 101));
                int n = (int)(h % 23) - 11;
                int r = 0, g = 0, b = 0, a = 255;
                switch (t) {
                case 0: r = 72 + n; g = 142 + n; b = 54 + n / 2; break;             // grass top
                case 1: r = 124 + n; g = 86 + n; b = 52 + n / 2; break;             // dirt
                case 2: r = 126 + n; g = 126 + n; b = 132 + n; break;               // stone
                case 3:                                                               // leaves cutout
                    if ((sx % 16) < 4 || (sy % 16) < 4) { r = 0; g = 0; b = 0; a = 0; }
                    else { r = 44 + n; g = 116 + n; b = 38 + n / 2; }
                    break;
                case 4: r = 202 + n; g = 186 + n; b = 122 + n / 2; break;           // sand
                case 5: r = 92 + n / 2; g = 62 + n / 2; b = 36 + n / 2; break;      // wood
                case 6: r = 62 + n / 2; g = 118 + n / 2; b = 196 + n / 2; break;    // water
                default: r = 180 + n; g = 70 + n; b = 160 + n; break;               // spare
                }
                if (r < 0) r = 0;
                if (g < 0) g = 0;
                if (b < 0) b = 0;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                scene_put_px(s, t, x, y, r, g, b, a);
            }
        }
    }
}

static void scene_add_quad(SceneData *s, const float p[4][3], const float uv[4][2], float shade) {
    if (s->vertex_count + 4 > SCENE_MAX_VERTS || s->index_count + 6 > SCENE_MAX_INDICES) return;
    uint16_t base = (uint16_t)s->vertex_count;
    for (int i = 0; i < 4; i++) {
        SceneVertex *v = &s->verts[s->vertex_count++];
        memcpy(v->pos, p[i], sizeof v->pos);
        memcpy(v->uv, uv[i], sizeof v->uv);
        v->shade = shade;
    }
    uint16_t idx[6] = { (uint16_t)(base + 0), (uint16_t)(base + 1), (uint16_t)(base + 2),
                        (uint16_t)(base + 0), (uint16_t)(base + 2), (uint16_t)(base + 3) };
    memcpy(&s->indices[s->index_count], idx, sizeof idx);
    s->index_count += 6;
}

static void scene_tile_uv(int tile, float uv[4][2]) {
    float col = (float)(tile & 3), row = (float)(tile >> 2);
    float eps = 0.5f / (float)SCENE_ATLAS_SIZE;
    float u0 = col / 4.0f + eps, u1 = (col + 1.0f) / 4.0f - eps;
    float v0 = row / 4.0f + eps, v1 = (row + 1.0f) / 4.0f - eps;
    uv[0][0] = u0; uv[0][1] = v1;
    uv[1][0] = u1; uv[1][1] = v1;
    uv[2][0] = u1; uv[2][1] = v0;
    uv[3][0] = u0; uv[3][1] = v0;
}

static void scene_add_cube(SceneData *s, int bx, int by, int bz, int top, int side, int bottom, int all_faces) {
    float x0 = (float)bx - 8.0f, x1 = x0 + 1.0f;
    float y0 = (float)by, y1 = y0 + 1.0f;
    float z0 = (float)bz - 8.0f, z1 = z0 + 1.0f;
    float uv[4][2];
    // +X
    { float p[4][3] = {{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}}; scene_tile_uv(side, uv); scene_add_quad(s, p, uv, 0.78f); }
    // -X
    { float p[4][3] = {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}; scene_tile_uv(side, uv); scene_add_quad(s, p, uv, 0.78f); }
    // +Y
    { float p[4][3] = {{x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0}}; scene_tile_uv(top, uv); scene_add_quad(s, p, uv, 1.0f); }
    // -Y
    if (all_faces || bottom >= 0) {
        float p[4][3] = {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}};
        scene_tile_uv(bottom >= 0 ? bottom : side, uv); scene_add_quad(s, p, uv, 0.55f);
    }
    // +Z
    { float p[4][3] = {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}; scene_tile_uv(side, uv); scene_add_quad(s, p, uv, 0.86f); }
    // -Z
    { float p[4][3] = {{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}; scene_tile_uv(side, uv); scene_add_quad(s, p, uv, 0.86f); }
}

static int scene_height(int x, int z) {
    if (x >= 11 && z >= 11) return 1;
    int a = (x * 7 + z * 13 + (x * z) % 5) % 4;
    int hill = ((x - 4) * (x - 4) + (z - 4) * (z - 4)) < 8 ? 1 : 0;
    return 1 + a + hill;
}

static void scene_build(SceneData *s) {
    memset(s, 0, sizeof *s);
    scene_build_atlas(s);
    const int N = 16;
    for (int z = 0; z < N; z++) {
        for (int x = 0; x < N; x++) {
            int h = scene_height(x, z);
            int xn = (x > 0) ? scene_height(x - 1, z) : 0;
            int xp = (x + 1 < N) ? scene_height(x + 1, z) : 0;
            int zn = (z > 0) ? scene_height(x, z - 1) : 0;
            int zp = (z + 1 < N) ? scene_height(x, z + 1) : 0;
            for (int y = 0; y < h; y++) {
                float x0 = (float)x - 8.0f, x1 = x0 + 1.0f;
                float y0 = (float)y, y1 = y0 + 1.0f;
                float z0 = (float)z - 8.0f, z1 = z0 + 1.0f;
                float uv[4][2];
                int top_tile = (y == h - 1) ? 0 : 2;
                int side_tile = (y == h - 1) ? 1 : 2;
                if (y == h - 1) {
                    float p[4][3] = {{x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0}};
                    scene_tile_uv(top_tile, uv); scene_add_quad(s, p, uv, 1.0f);
                }
                if (y >= xp) { float p[4][3] = {{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}}; scene_tile_uv(side_tile, uv); scene_add_quad(s, p, uv, 0.78f); }
                if (y >= xn) { float p[4][3] = {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}; scene_tile_uv(side_tile, uv); scene_add_quad(s, p, uv, 0.78f); }
                if (y >= zp) { float p[4][3] = {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}; scene_tile_uv(side_tile, uv); scene_add_quad(s, p, uv, 0.86f); }
                if (y >= zn) { float p[4][3] = {{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}; scene_tile_uv(side_tile, uv); scene_add_quad(s, p, uv, 0.86f); }
            }
        }
    }
    // Tree trunk and cutout leaves cluster.
    int tx = 5, tz = 5, th = scene_height(tx, tz);
    scene_add_cube(s, tx, th, tz, 5, 5, 5, 1);
    scene_add_cube(s, tx, th + 1, tz, 5, 5, 5, 1);
    for (int dy = 0; dy < 2; dy++) {
        for (int dz = -2; dz <= 2; dz++) {
            for (int dx = -2; dx <= 2; dx++) {
                if (dx * dx + dz * dz > 5) continue;
                if (dx == 0 && dz == 0 && dy == 0) continue;
                scene_add_cube(s, tx + dx, th + 2 + dy, tz + dz, 3, 3, 3, 1);
            }
        }
    }
    // A few water blocks at the edge to add another material/depth silhouette.
    for (int z = 11; z < 15; z++)
        for (int x = 11; x < 15; x++)
            scene_add_cube(s, x, scene_height(x, z), z, 6, 6, 6, 0);

    float proj[16], view[16];
    scene_perspective_zo(proj, 45.0f * 3.14159265358979323846f / 180.0f,
                         (float)SCENE_W / (float)SCENE_H, 0.1f, 100.0f);
    float eye[3] = { 11.0f, 15.0f, 17.0f };
    float center[3] = { 0.0f, 2.5f, 0.0f };
    float up[3] = { 0.0f, 1.0f, 0.0f };
    scene_look_at(view, eye, center, up);
    scene_mat4_mul(s->mvp, proj, view);
}
