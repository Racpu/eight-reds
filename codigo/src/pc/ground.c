#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "sm64.h"
#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "game/area.h"
#include "game/memory.h"
#include "ground.h"

#define MAX_TEXTURES 256
#define MAX_VERTICES 32

struct GroundTexture {
    const u8 *data;
    u8 kind;
};

struct GroundTriangle {
    f32 p[3][3];
    f32 lo[2], hi[2]; // Along x and z
    u8 texture;
    bool clear; // Can be seen through
};

static struct GroundTriangle *sTriangles;
static s32 sCount, sMax;
static struct GroundTexture sTextures[MAX_TEXTURES]; // The first one is no texture at all
static s32 sNumTextures;
static struct GraphNodeRoot *sRoot;
static s16 sLevel = -1, sArea = -1;

static struct {
    Mat4 matrix;
    Vec3f vertices[MAX_VERTICES];
    const u8 *image; // The last one that was chosen
    u8 texture;
    bool textured, clear;
} sReader;

// Everything else is hard: stone, rock, bricks, tiles, planks, carpets, metal and ice
static const struct {
    const char *name;
    enum GroundKind kind;
} sSoft[] = {
    { "textures/outside/castle_grounds_textures.03800.rgba16", GROUND_GRASS },
    { "textures/outside/castle_grounds_textures.04000.rgba16", GROUND_GRASS },
    { "textures/outside/castle_grounds_textures.04800.rgba16", GROUND_UNKNOWN }, // Both the hills and the walls
    { "textures/generic/bob_textures.05800.rgba16", GROUND_GRASS },
    { "textures/grass/wf_textures.05800.rgba16", GROUND_GRASS },
    { "textures/grass/wf_textures.05000.rgba16", GROUND_GRASS },
    { "textures/grass/wf_textures.02000.rgba16", GROUND_GRASS }, // Flowers
    { "textures/grass/wf_textures.02800.rgba16", GROUND_GRASS },
    { "levels/bob/2.rgba16", GROUND_GRASS },
    { "levels/bob/3.rgba16", GROUND_GRASS },
    { "textures/generic/bob_textures.05000.rgba16", GROUND_EARTH },
    { "textures/generic/bob_textures.09800.rgba16", GROUND_EARTH },
    { "textures/generic/bob_textures.0A000.rgba16", GROUND_EARTH },
    { "textures/mountain/ttm_textures.03800.rgba16", GROUND_EARTH },
    { "textures/mountain/ttm_textures.0B800.rgba16", GROUND_SAND },
    { "textures/outside/castle_grounds_textures.02000.rgba16", GROUND_SAND },
    { "textures/outside/castle_grounds_textures.08000.rgba16", GROUND_SAND },
    { "textures/outside/castle_grounds_textures.09800.rgba16", GROUND_SAND },
    { "textures/generic/bob_textures.08000.rgba16", GROUND_SAND },
    { "textures/water/jrb_textures.02800.rgba16", GROUND_SAND },
    { "levels/ssl/2.rgba16", GROUND_SAND },
    { "textures/snow/ccm_textures.01000.rgba16", GROUND_SNOW },
    { "textures/snow/ccm_textures.02000.rgba16", GROUND_SNOW },
    { "textures/snow/ccm_textures.03000.rgba16", GROUND_SNOW },
    { "textures/snow/ccm_textures.06000.rgba16", GROUND_SNOW },
    { "textures/snow/ccm_textures.08800.rgba16", GROUND_SNOW },
    { "levels/ccm/12.rgba16", GROUND_SNOW },
    { "levels/sl/4.rgba16", GROUND_SNOW },
    { "textures/grass/wf_textures.0A800.rgba16", GROUND_SNOW },
    { "textures/grass/wf_textures.0B800.ia16", GROUND_SNOW },
};

static bool find_soft(const char *name, u8 *kind) {
    for (u32 i = 0; i < ARRAY_COUNT(sSoft); i++) {
        if (strcmp(sSoft[i].name, name) == 0) {
            *kind = sSoft[i].kind;
            return true;
        }
    }
    return false;
}

enum GroundKind ground_of_texture(const u8 *data, size_t size) {
#ifdef ENABLE_BGFX
    const char *name;
    u8 kind = GROUND_HARD;
    // Some are in the game more than once, under different names
    for (s32 i = 0; (name = hd_textures_name(data, size, i)) != NULL && !find_soft(name, &kind); i++) {
    }
    return kind;
#else
    (void) data, (void) size;
    return GROUND_UNKNOWN;
#endif
}

static u8 find_texture(const u8 *data, u32 size) {
    s32 i;
    for (i = 1; i < sNumTextures; i++) {
        if (sTextures[i].data == data) {
            return i;
        }
    }
    if (sNumTextures == MAX_TEXTURES) {
        return 0;
    }
    struct GroundTexture *t = &sTextures[sNumTextures];
    t->data = data;
    t->kind = ground_of_texture(data, size);
    return sNumTextures++;
}

static void add_triangle(u32 a, u32 b, u32 c) {
    const f32 *p[3] = { sReader.vertices[a % MAX_VERTICES], sReader.vertices[b % MAX_VERTICES], sReader.vertices[c % MAX_VERTICES] };
    f32 u[3], v[3];
    for (s32 i = 0; i < 3; i++) {
        u[i] = p[1][i] - p[0][i];
        v[i] = p[2][i] - p[0][i];
    }
    f32 nx = u[1] * v[2] - u[2] * v[1], ny = u[2] * v[0] - u[0] * v[2], nz = u[0] * v[1] - u[1] * v[0];
    if (fabsf(ny) < 0.2f * sqrtf(nx * nx + ny * ny + nz * nz) || ny == 0.0f) {
        return; // A wall
    }
    if (sCount == sMax) {
        s32 max = sMax == 0 ? 4096 : 2 * sMax;
        struct GroundTriangle *larger = realloc(sTriangles, max * sizeof(*larger));
        if (larger == NULL) {
            return;
        }
        sTriangles = larger;
        sMax = max;
    }
    struct GroundTriangle *t = &sTriangles[sCount++];
    for (s32 i = 0; i < 3; i++) {
        memcpy(t->p[i], p[i], sizeof(t->p[i]));
    }
    for (s32 i = 0; i < 2; i++) {
        t->lo[i] = MIN(p[0][2 * i], MIN(p[1][2 * i], p[2][2 * i]));
        t->hi[i] = MAX(p[0][2 * i], MAX(p[1][2 * i], p[2][2 * i]));
    }
    t->texture = sReader.textured ? sReader.texture : 0;
    t->clear = sReader.clear;
}

static void read_list(const Gfx *cmd, s32 depth) {
    if (cmd == NULL || depth > 16) {
        return;
    }
    for (;; cmd++) {
        u32 w0 = cmd->words.w0;
        uintptr_t w1 = cmd->words.w1;
        switch (w0 >> 24) {
            case (u8) G_VTX: {
                const Vtx *vertices = (const Vtx *) w1;
#ifdef F3DEX_GBI_2
                u32 count = (w0 >> 12) & 0xFF, first = ((w0 >> 1) & 0x7F) - count;
#else
                u32 count = (w0 & 0xFFFF) / sizeof(Vtx), first = (w0 >> 16) & 15;
#endif
                for (u32 i = 0; i < count && first + i < MAX_VERTICES; i++) {
                    f32 x = vertices[i].v.ob[0], y = vertices[i].v.ob[1], z = vertices[i].v.ob[2];
                    for (s32 j = 0; j < 3; j++) {
                        sReader.vertices[first + i][j] = x * sReader.matrix[0][j] + y * sReader.matrix[1][j]
                                                         + z * sReader.matrix[2][j] + sReader.matrix[3][j];
                    }
                }
                break;
            }
#ifdef F3DEX_GBI_2
            case (u8) G_TRI2:
                add_triangle(((w1 >> 16) & 0xFF) / 2, ((w1 >> 8) & 0xFF) / 2, (w1 & 0xFF) / 2);
                add_triangle(((w0 >> 16) & 0xFF) / 2, ((w0 >> 8) & 0xFF) / 2, (w0 & 0xFF) / 2);
                break;
            case (u8) G_TRI1:
                add_triangle(((w0 >> 16) & 0xFF) / 2, ((w0 >> 8) & 0xFF) / 2, (w0 & 0xFF) / 2);
                break;
#else
            case (u8) G_TRI1:
                add_triangle(((w1 >> 16) & 0xFF) / 10, ((w1 >> 8) & 0xFF) / 10, (w1 & 0xFF) / 10);
                break;
#endif
            case (u8) G_TEXTURE:
                sReader.textured = (w0 & 0xFF) != 0;
                break;
            case (u8) G_SETTIMG:
                sReader.image = (const u8 *) w1;
                break;
            case (u8) G_LOADBLOCK:
                // All of the textures of the levels have 16 bits per unit that is loaded
                sReader.texture = find_texture(sReader.image, ((u32) ((w1 >> 12) & 0xFFF) + 1) * 2);
                break;
            case (u8) G_DL:
                if (((w0 >> 16) & 1) != 0) {
                    cmd = (const Gfx *) w1 - 1;
                } else {
                    read_list((const Gfx *) w1, depth + 1);
                }
                break;
            case (u8) G_ENDDL:
                return;
        }
    }
}

static void read_nodes(struct GraphNode *first) {
    struct GraphNode *node = first;
    if (node == NULL) {
        return;
    }
    do {
        Mat4 saved, own;
        void *list = NULL;
        mtxf_copy(saved, sReader.matrix);
        switch (node->type) {
            case GRAPH_NODE_TYPE_OBJECT_PARENT:
            case GRAPH_NODE_TYPE_OBJECT:
            case GRAPH_NODE_TYPE_BACKGROUND:
                node = node->next;
                continue;
            case GRAPH_NODE_TYPE_DISPLAY_LIST:
                list = ((struct GraphNodeDisplayList *) node)->displayList;
                break;
            case GRAPH_NODE_TYPE_TRANSLATION_ROTATION: {
                struct GraphNodeTranslationRotation *n = (struct GraphNodeTranslationRotation *) node;
                Vec3f at;
                vec3s_to_vec3f(at, n->translation);
                mtxf_rotate_zxy_and_translate(own, at, n->rotation);
                mtxf_mul(sReader.matrix, own, saved);
                list = n->displayList;
                break;
            }
            case GRAPH_NODE_TYPE_TRANSLATION: {
                struct GraphNodeTranslation *n = (struct GraphNodeTranslation *) node;
                Vec3f at;
                vec3s_to_vec3f(at, n->translation);
                mtxf_rotate_zxy_and_translate(own, at, gVec3sZero);
                mtxf_mul(sReader.matrix, own, saved);
                list = n->displayList;
                break;
            }
            case GRAPH_NODE_TYPE_ROTATION: {
                struct GraphNodeRotation *n = (struct GraphNodeRotation *) node;
                mtxf_rotate_zxy_and_translate(own, gVec3fZero, n->rotation);
                mtxf_mul(sReader.matrix, own, saved);
                list = n->displayList;
                break;
            }
            case GRAPH_NODE_TYPE_SCALE: {
                struct GraphNodeScale *n = (struct GraphNodeScale *) node;
                Vec3f scale = { n->scale, n->scale, n->scale };
                mtxf_scale_vec3f(sReader.matrix, saved, scale);
                list = n->displayList;
                break;
            }
        }
        if (list != NULL) {
            sReader.clear = (node->flags >> 8) >= LAYER_ALPHA;
            sReader.textured = false;
            sReader.texture = 0;
            read_list(list, 0);
        }
        read_nodes(node->children);
        mtxf_copy(sReader.matrix, saved);
        node = node->next;
    } while (node != NULL && node != first);
}

static const struct GroundTriangle *find_triangle(f32 x, f32 y, f32 z) {
    const struct GroundTriangle *best = NULL;
    f32 nearest = 60.0f;
    for (s32 i = 0; i < sCount; i++) {
        const struct GroundTriangle *t = &sTriangles[i];
        if (x < t->lo[0] || x > t->hi[0] || z < t->lo[1] || z > t->hi[1]) {
            continue;
        }
        const f32 *a = t->p[0], *b = t->p[1], *c = t->p[2];
        f32 area = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]);
        f32 v = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / area;
        f32 w = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / area;
        if (!(v >= -0.001f && w >= -0.001f && v + w <= 1.001f)) {
            continue;
        }
        f32 away = fabsf(a[1] + v * (b[1] - a[1]) + w * (c[1] - a[1]) - y);
        // Edges and painted shadows that can be seen through only count where there is nothing else.
        // Of two at the same height the later one is on top.
        if (best != NULL && t->clear != best->clear ? best->clear && away < 60.0f : away < nearest + 3.0f) {
            if (best != NULL && t->clear != best->clear) {
                nearest = away;
            }
            nearest = MIN(away, nearest);
            best = t;
        }
    }
    return best;
}

enum GroundKind ground_at(float x, float y, float z) {
    struct GraphNodeRoot *root = gCurrentArea != NULL ? gCurrentArea->unk04 : NULL;
    if (root != sRoot || gCurrLevelNum != sLevel || gCurrAreaIndex != sArea) {
        sRoot = root;
        sLevel = gCurrLevelNum;
        sArea = gCurrAreaIndex;
        sCount = 0;
        sNumTextures = 1;
        sTextures[0].kind = GROUND_HARD; // Plain colors
        mtxf_identity(sReader.matrix);
        if (root != NULL) {
            read_nodes(&root->node);
        }
    }
    const struct GroundTriangle *t = find_triangle(x, y, z);
    return t != NULL ? sTextures[t->texture].kind : GROUND_UNKNOWN;
}
