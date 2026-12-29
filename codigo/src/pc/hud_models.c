#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "sm64.h"
#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "game/area.h"
#include "game/game_init.h"
#include "game/geo_misc.h"
#include "game/level_update.h"
#include "game/mario_misc.h"
#include "game/memory.h"
#include "game/object_helpers.h"
#include "game/rendering_graph_node.h"
#include "model_ids.h"
#include "graphics_options.h"
#include "hd_models.h"
#include "hud_models.h"

#define SPIN 0x800    // Per update, like the stars and coins in the levels
#define JUMP_TIME 18  // Updates, when there is one more
#define HEAD_SCALE 0.068f
#define HEAD_MIDDLE 125.0f

enum Icon { ICON_STAR, ICON_COIN, ICON_RED_COIN, ICON_PLAYER, NUM_ICONS };

struct Pose {
    f32 pitch, yaw, roll; // In the units of the game, but not wrapped
    f32 scale;
    f32 x, y;
};

static struct {
    struct Pose pose; // Of the last update
    u32 time;
    s32 count;
    s32 jump;         // Updates left
    s32 hurt;
    f32 turned;       // By jumping
    Gfx *patch;       // The command with the matrix, until it was patched
    Mtx *final;
} sIcons[NUM_ICONS];

struct Drawing {
    s32 frame;       // Of flat coins
    s32 eyes;
    s32 depth;
    s32 layer;       // Whose render mode is set
};

static void place(Mtx *out, const struct Pose *pose, f32 middle) {
    Mat4 m;
    Vec3f to = { pose->x, pose->y, -2.5f }; // His nose must not reach the front of the screen
    Vec3s angles = { (s16) (s32) pose->pitch, (s16) (s32) pose->yaw, (s16) (s32) pose->roll };

    mtxf_rotate_zxy_and_translate(m, to, angles);
    for (s32 i = 0; i < 3; i++) {
        for (s32 j = 0; j < 3; j++) {
            m[i][j] *= pose->scale;
        }
    }
    for (s32 j = 0; j < 3; j++) {
        m[3][j] -= m[1][j] * middle;
    }
    mtxf_to_mtx(out, m);
}

static void draw_list(void *list, const struct GraphNode *node, struct Drawing *d) {
    s32 layer = node->flags >> 8;

    if (list == NULL) {
        return;
    }
    if (layer != d->layer) {
        d->layer = layer;
        gDPPipeSync(gDisplayListHead++);
        if (layer >= LAYER_TRANSPARENT) {
            gDPSetRenderMode(gDisplayListHead++, G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
        } else if (layer == LAYER_ALPHA) {
            gDPSetRenderMode(gDisplayListHead++, G_RM_AA_ZB_TEX_EDGE, G_RM_AA_ZB_TEX_EDGE2);
        } else {
            gDPSetRenderMode(gDisplayListHead++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
        }
    }
    gSPDisplayList(gDisplayListHead++, list);
}

static bool push(Vec3s translation, Vec3s rotation, f32 scale) {
    static Vec3s zero;
    Mtx *mtx = alloc_display_list(sizeof(*mtx));
    Vec3f to;
    Mat4 m;

    if (mtx == NULL) {
        return false;
    }
    vec3s_to_vec3f(to, translation != NULL ? translation : zero);
    mtxf_rotate_zxy_and_translate(m, to, rotation != NULL ? rotation : zero);
    for (s32 i = 0; i < 3; i++) {
        for (s32 j = 0; j < 3; j++) {
            m[i][j] *= scale;
        }
    }
    mtxf_to_mtx(mtx, m);
    gSPMatrix(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(mtx), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    return true;
}

// Only what these models consist of. The nodes keep no state, because the same ones are drawn in the level.
static void draw_nodes(struct GraphNode *first, struct Drawing *d, bool siblings) {
    struct GraphNode *node = first;

    if (node == NULL || d->depth >= 6) {
        return;
    }
    d->depth++;
    do {
        bool pushed = false;
        struct GraphNode *children = node->children;

        switch (node->type) {
            case GRAPH_NODE_TYPE_DISPLAY_LIST:
                draw_list(((struct GraphNodeDisplayList *) node)->displayList, node, d);
                break;
            case GRAPH_NODE_TYPE_SCALE: {
                struct GraphNodeScale *scale = (struct GraphNodeScale *) node;
                pushed = push(NULL, NULL, scale->scale);
                draw_list(scale->displayList, node, d);
                break;
            }
            case GRAPH_NODE_TYPE_TRANSLATION_ROTATION: {
                struct GraphNodeTranslationRotation *both = (struct GraphNodeTranslationRotation *) node;
                pushed = push(both->translation, both->rotation, 1.0f);
                draw_list(both->displayList, node, d);
                break;
            }
            case GRAPH_NODE_TYPE_TRANSLATION: {
                struct GraphNodeTranslation *translation = (struct GraphNodeTranslation *) node;
                pushed = push(translation->translation, NULL, 1.0f);
                draw_list(translation->displayList, node, d);
                break;
            }
            case GRAPH_NODE_TYPE_ROTATION:
                // The turning of coins and of his head, which comes from the pose here
                draw_list(((struct GraphNodeRotation *) node)->displayList, node, d);
                break;
            case GRAPH_NODE_TYPE_SWITCH_CASE: {
                struct GraphNodeSwitchCase *choice = (struct GraphNodeSwitchCase *) node;
                s32 wanted = choice->fnNode.func == (GraphNodeFunc) geo_switch_mario_eyes ? d->eyes
                             : choice->fnNode.func == (GraphNodeFunc) geo_switch_anim_state ? d->frame : 0;
                for (s32 i = 0; i < wanted && children != NULL; i++) {
                    children = children->next == node->children ? node->children : children->next;
                }
                draw_nodes(children, d, false);
                children = NULL;
                break;
            }
            default:
                break;
        }
        draw_nodes(children, d, true);
        if (pushed) {
            gSPPopMatrix(gDisplayListHead++, G_MTX_MODELVIEW);
        }
        node = node->next;
    } while (siblings && node != first && node != NULL);
    d->depth--;
}

// The choice between his head with the cap and without it. There are others further down, so the first one is it.
static struct GraphNode *find_head(struct GraphNode *first, s32 depth) {
    struct GraphNode *node = first, *found;

    if (node == NULL || depth > 24) {
        return NULL;
    }
    do {
        if (node->type == GRAPH_NODE_TYPE_SWITCH_CASE
            && ((struct GraphNodeSwitchCase *) node)->fnNode.func == (GraphNodeFunc) geo_switch_mario_cap_on_off) {
            return node;
        }
        found = find_head(node->children, depth + 1);
        if (found != NULL) {
            return found;
        }
        node = node->next;
    } while (node != first && node != NULL);
    return NULL;
}

static void draw_icon(enum Icon icon, struct GraphNode *model, bool siblings, const struct Pose *pose, f32 middle, s32 part, struct Drawing *d) {
    struct Pose halfway = *pose;
    Mtx *mtx = alloc_display_list(3 * sizeof(*mtx));

    if (mtx == NULL) {
        return;
    }
    if (sIcons[icon].time + 1 == gGlobalTimer) {
        const struct Pose *last = &sIcons[icon].pose;
        halfway.pitch = (last->pitch + pose->pitch) / 2;
        halfway.yaw = (last->yaw + pose->yaw) / 2;
        halfway.roll = (last->roll + pose->roll) / 2;
        halfway.scale = (last->scale + pose->scale) / 2;
        halfway.x = (last->x + pose->x) / 2;
        halfway.y = (last->y + pose->y) / 2;
    }
    place(&mtx[0], &halfway, middle);
    place(&mtx[1], pose, middle);
    sIcons[icon].pose = *pose;
    sIcons[icon].time = gGlobalTimer;

    gDPPipeSync(gDisplayListHead++);
    gDPSetCycleType(gDisplayListHead++, G_CYC_1CYCLE);
    gDPSetTextureFilter(gDisplayListHead++, G_TF_BILERP);
    gDPSetTexturePersp(gDisplayListHead++, G_TP_PERSP);
    gDPSetAlphaCompare(gDisplayListHead++, G_AC_NONE);
    gSPClearGeometryMode(gDisplayListHead++, G_FOG | G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(gDisplayListHead++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH | G_CULL_BACK | G_LIGHTING);
    if (part != BODY_PART_NONE) {
        gDPNoOpTag(gDisplayListHead++, GFX_TAG_PLAYER | part);
    }
    sIcons[icon].patch = gDisplayListHead;
    sIcons[icon].final = &mtx[1];
    gSPMatrix(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(&mtx[0]), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
    if (icon == ICON_PLAYER) {
        // The original head has the colour for the cap from the body, which is drawn before it in the level
        static const Lights1 red = gdSPDefLights1(0x7f, 0x00, 0x00, 0xff, 0x00, 0x00, 0x28, 0x28, 0x28);
        gSPNumLights(gDisplayListHead++, NUMLIGHTS_1);
        gSPLight(gDisplayListHead++, &red.l, 1);
        gSPLight(gDisplayListHead++, &red.a, 2);
        gDPSetEnvColor(gDisplayListHead++, 255, 255, 255, 255);
        // From the axes of the bone, x along it and y to the front, to the usual ones
        static const Mat4 turned = { { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 1, 0, 0, 0 }, { 0, 0, 0, 1 } };
        Mat4 m;
        memcpy(m, turned, sizeof(m));
        mtxf_to_mtx(&mtx[2], m);
        gSPMatrix(gDisplayListHead++, VIRTUAL_TO_PHYSICAL(&mtx[2]), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_NOPUSH);
    }
    d->layer = -1;
    draw_nodes(model, d, siblings);
    gSPPopMatrix(gDisplayListHead++, G_MTX_MODELVIEW);
    if (part != BODY_PART_NONE) {
        gDPNoOpTag(gDisplayListHead++, GFX_TAG_PLAYER);
    }
    gDPPipeSync(gDisplayListHead++);
    gSPClearGeometryMode(gDisplayListHead++, G_ZBUFFER);
    gDPSetRenderMode(gDisplayListHead++, G_RM_AA_XLU_SURF, G_RM_AA_XLU_SURF2);
}

void hud_models_patch_interpolated(void) {
    for (s32 i = 0; i < NUM_ICONS; i++) {
        if (sIcons[i].patch != NULL) {
            gSPMatrix(sIcons[i].patch, VIRTUAL_TO_PHYSICAL(sIcons[i].final), G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
            sIcons[i].patch = NULL;
        }
    }
}

// One more: it grows and turns faster for a moment. Returns how far it has grown.
static f32 jump(enum Icon icon, s32 count) {
    if (sIcons[icon].time + 1 != gGlobalTimer) {
        sIcons[icon].count = count; // The level has just begun
        sIcons[icon].jump = 0;
    }
    if (count > sIcons[icon].count) {
        // Many coins in a row don't start it again each time
        sIcons[icon].jump = sIcons[icon].jump > JUMP_TIME / 2 ? JUMP_TIME / 2 + 2 : JUMP_TIME;
    }
    sIcons[icon].count = count;
    if (sIcons[icon].jump == 0) {
        return 0.0f;
    }
    f32 left = sIcons[icon].jump-- / (f32) JUMP_TIME;
    sIcons[icon].turned += 0x2000 * left;
    return sinf(left * left * M_PI);
}

static bool spinning(enum Icon icon, s32 model, s32 x, s32 y, s32 count, f32 size, f32 middle, s32 part) {
    struct GraphNode *node = gLoadedGraphNodes[model], *shown = hd_models_resolve(node);
    struct Drawing d = { 0 };

    if (!configHudModels || shown == NULL) {
        return false;
    }
    f32 grown = jump(icon, count);
    f32 yaw = (f32) (gGlobalTimer % 0x10000) * SPIN + sIcons[icon].turned;
    if (sIcons[icon].turned > 0x100000) {
        sIcons[icon].turned = 0; // A whole number of turns is not needed, as nobody sees it in a jump
    }
    struct Pose pose = { 0, yaw, 0, size * (1.0f + 0.35f * grown), x + 8.0f, y + 8.0f + 1.5f * grown };
    if (shown == node && (icon == ICON_COIN || icon == ICON_RED_COIN)) {
        // The original coins are flat, with an image for each angle
        d.frame = ((s32) yaw >> 13) & 7;
        pose.yaw = 0;
    }
    draw_icon(icon, shown, true, &pose, middle, configTreasures && gSceneEffects.valid ? part : BODY_PART_NONE, &d);
    return true;
}

bool hud_model_star(s32 x, s32 y, s32 count) {
    return spinning(ICON_STAR, MODEL_STAR, x, y, count, 9.0f / 58.0f, 0.0f, BODY_PART_STAR);
}

bool hud_model_coin(s32 x, s32 y, s32 count) {
    return spinning(ICON_COIN, MODEL_YELLOW_COIN_NO_SHADOW, x, y, count, 7.8f / 32.0f, 32.0f, BODY_PART_YELLOW_COIN);
}

bool hud_model_red_coin(s32 x, s32 y, s32 count) {
    return spinning(ICON_RED_COIN, MODEL_RED_COIN_NO_SHADOW, x, y, count, 7.8f / 32.0f, 32.0f, BODY_PART_RED_COIN);
}

// Looks around, blinks, and shows how he is
bool hud_model_player(s32 x, s32 y, s32 lives, s32 wedges) {
    static s32 lastWedges;
    enum { FRONT, HALF_CLOSED, CLOSED, LOOKS_LEFT, LOOKS_RIGHT, LOOKS_UP, LOOKS_DOWN, DEAD };
    struct GraphNode *shown = hd_models_resolve(gLoadedGraphNodes[MODEL_MARIO]);
    struct Drawing d = { 0 };

    if (!configHudModels || shown == NULL) {
        return false;
    }
    // Not kept: after a return to the title, a new model can have the address of the old one, but its head another
    struct GraphNode *head = find_head(shown, 0);
    if (head == NULL) {
        return false;
    }
    bool new = sIcons[ICON_PLAYER].time + 1 != gGlobalTimer;
    f32 grown = jump(ICON_PLAYER, lives);
    if (new) {
        lastWedges = wedges;
        sIcons[ICON_PLAYER].hurt = 0;
    }
    if (wedges < lastWedges) {
        sIcons[ICON_PLAYER].hurt = 20;
    }
    lastWedges = wedges;

    s32 t = gGlobalTimer % 360;
    f32 yaw = 0x700 * sins(gGlobalTimer * 0x1A0), pitch = 0x280 * sins(gGlobalTimer * 0x2F0), roll = 0x300 * sins(gGlobalTimer * 0x130);
    // To one side and to the other now and then. The eyes go first.
    f32 glance = t >= 90 && t < 140 ? sins((t - 90) * 0x8000 / 50) : t >= 230 && t < 290 ? -sins((t - 230) * 0x8000 / 60) : 0.0f;
    yaw += 0x1400 * glance;
    d.eyes = t >= 86 && t < 118 ? LOOKS_LEFT : t >= 226 && t < 264 ? LOOKS_RIGHT : FRONT;
    s32 blink = gGlobalTimer % 97;
    if (blink < 6) {
        d.eyes = blink == 2 || blink == 3 ? CLOSED : HALF_CLOSED;
    }
    if (gMarioState->marioBodyState != NULL && (gMarioState->action & ACT_GROUP_MASK) == ACT_GROUP_STATIONARY
        && (gMarioState->action == ACT_SLEEPING || gMarioState->action == ACT_START_SLEEPING)) {
        d.eyes = gMarioState->action == ACT_SLEEPING ? CLOSED : HALF_CLOSED;
        pitch += 0x500, yaw *= 0.3f;
    } else if (wedges <= 0) {
        d.eyes = DEAD;
    } else if (sIcons[ICON_PLAYER].hurt > 0) {
        f32 left = sIcons[ICON_PLAYER].hurt-- / 20.0f;
        d.eyes = left > 0.4f ? DEAD : HALF_CLOSED;
        roll += 0x1000 * left * sins(sIcons[ICON_PLAYER].hurt * 0x3000);
    } else if (wedges <= 2 && d.eyes == FRONT) {
        d.eyes = HALF_CLOSED;
        pitch += 0x300;
    }
    struct Pose pose = { pitch, yaw, roll, HEAD_SCALE * (1.0f + 0.30f * grown), x + 8.0f, y + 8.0f + 1.5f * grown };
    draw_icon(ICON_PLAYER, head, false, &pose, HEAD_MIDDLE, BODY_PART_NONE, &d);
    return true;
}
