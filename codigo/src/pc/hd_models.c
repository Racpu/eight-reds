#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <PR/ultratypes.h>
#include <PR/gbi.h>

#include "sm64.h"
#include "engine/geo_layout.h"
#include "engine/graph_node.h"
#include "engine/math_util.h"
#include "object_fields.h"

#include "graphics_options.h"
#include "hd_models.h"

#define PACKS_FOLDER "personagens"
#define MAX_PACKS 16
#define MAX_SLOTS 256
#define MAX_TEXTURES 2048

extern struct GraphNodeObject *gCurGraphNodeObject;

typedef void (*GeoFunction)(void);

/* Functions that geo layouts in the files refer to by number. The order is part of the format. */

extern void geo_bits_bowser_coloring(void);
extern void geo_camera_fov(void);
extern void geo_camera_main(void);
extern void geo_cannon_circle_base(void);
extern void geo_envfx_main(void);
extern void geo_exec_cake_end_screen(void);
extern void geo_exec_flying_carpet_create(void);
extern void geo_exec_flying_carpet_timer_update(void);
extern void geo_exec_inside_castle_light(void);
extern void geo_mario_hand_foot_scaler(void);
extern void geo_mario_head_rotation(void);
extern void geo_mario_rotate_wing_cap_wings(void);
extern void geo_mario_tilt_torso(void);
extern void geo_mirror_mario_backface_culling(void);
extern void geo_mirror_mario_set_alpha(void);
extern void geo_move_mario_part_from_parent(void);
extern void geo_movtex_draw_colored(void);
extern void geo_movtex_draw_colored_2_no_update(void);
extern void geo_movtex_draw_colored_no_update(void);
extern void geo_movtex_draw_nocolor(void);
extern void geo_movtex_draw_water_regions(void);
extern void geo_movtex_pause_control(void);
extern void geo_movtex_update_horizontal(void);
extern void geo_offset_klepto_held_object(void);
extern void geo_painting_draw(void);
extern void geo_painting_update(void);
extern void geo_render_mirror_mario(void);
extern void geo_scale_bowser_key(void);
extern void geo_skybox_main(void);
extern void geo_snufit_move_mask(void);
extern void geo_snufit_scale_body(void);
extern void geo_switch_anim_state(void);
extern void geo_switch_area(void);
extern void geo_switch_bowser_eyes(void);
extern void geo_switch_mario_cap_effect(void);
extern void geo_switch_mario_cap_on_off(void);
extern void geo_switch_mario_eyes(void);
extern void geo_switch_mario_hand(void);
extern void geo_switch_mario_hand_grab_pos(void);
extern void geo_switch_mario_stand_run(void);
extern void geo_switch_peach_eyes(void);
extern void geo_switch_tuxie_mother_eyes(void);
extern void geo_update_body_rot_from_parent(void);
extern void geo_update_held_mario_pos(void);
extern void geo_update_layer_transparency(void);
extern void geo_update_projectile_pos_from_parent(void);
extern void geo_wdw_set_initial_water_level(void);

static Gfx *geo_rotate_coin(s32 callContext, struct GraphNode *node, UNUSED Mat4 mtx) {
    if (callContext == GEO_CONTEXT_RENDER && gCurGraphNodeObject != NULL) {
        struct Object *obj = (struct Object *) gCurGraphNodeObject;
        struct GraphNodeRotation *rotation = (struct GraphNodeRotation *) node->next;

        // Coins count their animation frames, which are used here as the angle
        vec3s_set(rotation->rotation, 0, obj->oAnimState * 0x800, 0);
    }
    return NULL;
}

static const GeoFunction sGeoFunctions[] = {
    (GeoFunction) geo_mirror_mario_set_alpha,
    (GeoFunction) geo_switch_mario_stand_run,
    (GeoFunction) geo_switch_mario_eyes,
    (GeoFunction) geo_mario_tilt_torso,
    (GeoFunction) geo_mario_head_rotation,
    (GeoFunction) geo_switch_mario_hand,
    (GeoFunction) geo_mario_hand_foot_scaler,
    (GeoFunction) geo_switch_mario_cap_effect,
    (GeoFunction) geo_switch_mario_cap_on_off,
    (GeoFunction) geo_mario_rotate_wing_cap_wings,
    (GeoFunction) geo_switch_mario_hand_grab_pos,
    (GeoFunction) geo_render_mirror_mario,
    (GeoFunction) geo_mirror_mario_backface_culling,
    (GeoFunction) geo_update_projectile_pos_from_parent,
    (GeoFunction) geo_update_layer_transparency,
    (GeoFunction) geo_switch_anim_state,
    (GeoFunction) geo_switch_area,
    (GeoFunction) geo_camera_main,
    (GeoFunction) geo_camera_fov,
    (GeoFunction) geo_envfx_main,
    (GeoFunction) geo_skybox_main,
    (GeoFunction) geo_wdw_set_initial_water_level,
    (GeoFunction) geo_movtex_pause_control,
    (GeoFunction) geo_movtex_draw_water_regions,
    (GeoFunction) geo_movtex_draw_nocolor,
    (GeoFunction) geo_movtex_draw_colored,
    (GeoFunction) geo_movtex_draw_colored_no_update,
    (GeoFunction) geo_movtex_draw_colored_2_no_update,
    (GeoFunction) geo_movtex_update_horizontal,
    (GeoFunction) geo_movtex_draw_colored_no_update,
    (GeoFunction) geo_painting_draw,
    (GeoFunction) geo_painting_update,
    (GeoFunction) geo_exec_inside_castle_light,
    (GeoFunction) geo_exec_flying_carpet_timer_update,
    (GeoFunction) geo_exec_flying_carpet_create,
    (GeoFunction) geo_exec_cake_end_screen,
    (GeoFunction) geo_cannon_circle_base,
    (GeoFunction) geo_move_mario_part_from_parent,
    (GeoFunction) geo_bits_bowser_coloring,
    (GeoFunction) geo_update_body_rot_from_parent,
    (GeoFunction) geo_switch_bowser_eyes,
    (GeoFunction) geo_switch_tuxie_mother_eyes,
    (GeoFunction) geo_update_held_mario_pos,
    (GeoFunction) geo_snufit_move_mask,
    (GeoFunction) geo_snufit_scale_body,
    (GeoFunction) geo_scale_bowser_key,
    (GeoFunction) geo_rotate_coin,
    (GeoFunction) geo_offset_klepto_held_object,
    (GeoFunction) geo_switch_peach_eyes,
};

/* Models that can be replaced */

extern const GeoLayout dAmpGeo[];
extern const GeoLayout bowser_geo_no_shadow[];
extern const Gfx cap_switch_base_seg5_dl_05003120[];
extern const GeoLayout black_bobomb_geo[];
extern const GeoLayout blargg_geo[];
extern const GeoLayout blue_coin_geo[];
extern const GeoLayout blue_coin_no_shadow_geo[];
extern const GeoLayout blue_coin_switch_geo[];
extern const GeoLayout bobomb_buddy_geo[];
extern const GeoLayout boo_castle_geo[];
extern const GeoLayout boo_geo[];
extern const GeoLayout bowling_ball_geo[];
extern const GeoLayout bowling_ball_track_geo[];
extern const GeoLayout bowser_bomb_geo[];
extern const GeoLayout bowser_geo[];
extern const GeoLayout bowser_key_cutscene_geo[];
extern const GeoLayout bowser_key_geo[];
extern const GeoLayout bub_geo[];
extern const GeoLayout bubba_geo[];
extern const GeoLayout bubbly_tree_geo[];
extern const GeoLayout bullet_bill_geo[];
extern const GeoLayout bully_boss_geo[];
extern const GeoLayout bully_geo[];
extern const GeoLayout cabin_door_geo[];
extern const GeoLayout cannon_barrel_geo[];
extern const GeoLayout cannon_base_geo[];
extern const GeoLayout cap_switch_geo[];
extern const GeoLayout castle_door_0_star_geo[];
extern const GeoLayout castle_door_1_star_geo[];
extern const GeoLayout castle_door_3_stars_geo[];
extern const GeoLayout castle_door_geo[];
extern const GeoLayout chain_chomp_geo[];
extern const GeoLayout checkerboard_platform_geo[];
extern const GeoLayout chilly_chief_big_geo[];
extern const GeoLayout chilly_chief_geo[];
extern const GeoLayout chuckya_geo[];
extern const GeoLayout clam_shell_geo[];
extern const GeoLayout dorrie_geo[];
extern const GeoLayout enemy_lakitu_geo[];
extern const GeoLayout exclamation_box_geo[];
extern const GeoLayout eyerok_left_hand_geo[];
extern const GeoLayout eyerok_right_hand_geo[];
extern const GeoLayout flyguy_geo[];
extern const GeoLayout fwoosh_geo[];
extern const GeoLayout goomba_geo[];
extern const GeoLayout haunted_chair_geo[];
extern const GeoLayout haunted_door_geo[];
extern const GeoLayout hazy_maze_door_geo[];
extern const GeoLayout heart_geo[];
extern const GeoLayout heave_ho_geo[];
extern const GeoLayout hoot_geo[];
extern const GeoLayout key_door_geo[];
extern const GeoLayout king_bobomb_geo[];
extern const GeoLayout klepto_geo[];
extern const GeoLayout koopa_shell_geo[];
extern const GeoLayout koopa_with_shell_geo[];
extern const GeoLayout koopa_without_shell_geo[];
extern const GeoLayout lakitu_geo[];
extern const GeoLayout mad_piano_geo[];
extern const GeoLayout manta_seg5_geo_05008D14[];
extern const GeoLayout mario_geo[];
extern const GeoLayout marios_cap_geo[];
extern const GeoLayout marios_metal_cap_geo[];
extern const GeoLayout marios_wing_cap_geo[];
extern const GeoLayout marios_winged_metal_cap_geo[];
extern const GeoLayout metal_door_geo[];
extern const GeoLayout metallic_ball_geo[];
extern const GeoLayout mips_geo[];
extern const GeoLayout moneybag_geo[];
extern const GeoLayout monty_mole_geo[];
extern const GeoLayout mr_blizzard_geo[];
extern const GeoLayout mr_blizzard_hidden_geo[];
extern const GeoLayout mr_i_geo[];
extern const GeoLayout mushroom_1up_geo[];
extern const GeoLayout palm_tree_geo[];
extern const GeoLayout peach_geo[];
extern const GeoLayout penguin_geo[];
extern const GeoLayout piranha_plant_geo[];
extern const GeoLayout pokey_body_part_geo[];
extern const GeoLayout pokey_head_geo[];
extern const GeoLayout purple_switch_geo[];
extern const GeoLayout red_coin_geo[];
extern const GeoLayout red_coin_no_shadow_geo[];
extern const GeoLayout scuttlebug_geo[];
extern const GeoLayout skeeter_geo[];
extern const GeoLayout snow_tree_geo[];
extern const GeoLayout snufit_geo[];
extern const GeoLayout spiky_tree_geo[];
extern const GeoLayout spindrift_geo[];
extern const GeoLayout spiny_ball_geo[];
extern const GeoLayout spiny_geo[];
extern const GeoLayout star_geo[];
extern const GeoLayout sushi_geo[];
extern const GeoLayout swoop_geo[];
extern const GeoLayout thwomp_geo[];
extern const GeoLayout toad_geo[];
extern const GeoLayout transparent_star_geo[];
extern const GeoLayout ukiki_geo[];
extern const GeoLayout unagi_geo[];
extern const GeoLayout warp_pipe_geo[];
extern const GeoLayout whomp_geo[];
extern const GeoLayout wooden_door_geo[];
extern const GeoLayout wooden_signpost_geo[];
extern const GeoLayout yellow_coin_geo[];
extern const GeoLayout yellow_coin_no_shadow_geo[];
extern const GeoLayout yoshi_geo[];

#define MODEL(geo) { geo, #geo }
static const struct {
    const void *geoLayout;
    const char *name;
} sModelNames[] = {
    { dAmpGeo, "amp_geo" },
    { bowser_geo_no_shadow, "bowser2_geo" },
    { cap_switch_base_seg5_dl_05003120, "cap_switch_base_geo" },
    MODEL(black_bobomb_geo),
    MODEL(blargg_geo),
    MODEL(blue_coin_geo),
    MODEL(blue_coin_no_shadow_geo),
    MODEL(blue_coin_switch_geo),
    MODEL(bobomb_buddy_geo),
    MODEL(boo_castle_geo),
    MODEL(boo_geo),
    MODEL(bowling_ball_geo),
    MODEL(bowling_ball_track_geo),
    MODEL(bowser_bomb_geo),
    MODEL(bowser_geo),
    MODEL(bowser_key_cutscene_geo),
    MODEL(bowser_key_geo),
    MODEL(bub_geo),
    MODEL(bubba_geo),
    MODEL(bubbly_tree_geo),
    MODEL(bullet_bill_geo),
    MODEL(bully_boss_geo),
    MODEL(bully_geo),
    MODEL(cabin_door_geo),
    MODEL(cannon_barrel_geo),
    MODEL(cannon_base_geo),
    MODEL(cap_switch_geo),
    MODEL(castle_door_0_star_geo),
    MODEL(castle_door_1_star_geo),
    MODEL(castle_door_3_stars_geo),
    MODEL(castle_door_geo),
    MODEL(chain_chomp_geo),
    MODEL(checkerboard_platform_geo),
    MODEL(chilly_chief_big_geo),
    MODEL(chilly_chief_geo),
    MODEL(chuckya_geo),
    MODEL(clam_shell_geo),
    MODEL(dorrie_geo),
    MODEL(enemy_lakitu_geo),
    MODEL(exclamation_box_geo),
    MODEL(eyerok_left_hand_geo),
    MODEL(eyerok_right_hand_geo),
    MODEL(flyguy_geo),
    MODEL(fwoosh_geo),
    MODEL(goomba_geo),
    MODEL(haunted_chair_geo),
    MODEL(haunted_door_geo),
    MODEL(hazy_maze_door_geo),
    MODEL(heart_geo),
    MODEL(heave_ho_geo),
    MODEL(hoot_geo),
    MODEL(key_door_geo),
    MODEL(king_bobomb_geo),
    MODEL(klepto_geo),
    MODEL(koopa_shell_geo),
    MODEL(koopa_with_shell_geo),
    MODEL(koopa_without_shell_geo),
    MODEL(lakitu_geo),
    MODEL(mad_piano_geo),
    MODEL(manta_seg5_geo_05008D14),
    MODEL(mario_geo),
    MODEL(marios_cap_geo),
    MODEL(marios_metal_cap_geo),
    MODEL(marios_wing_cap_geo),
    MODEL(marios_winged_metal_cap_geo),
    MODEL(metal_door_geo),
    MODEL(metallic_ball_geo),
    MODEL(mips_geo),
    MODEL(moneybag_geo),
    MODEL(monty_mole_geo),
    MODEL(mr_blizzard_geo),
    MODEL(mr_blizzard_hidden_geo),
    MODEL(mr_i_geo),
    MODEL(mushroom_1up_geo),
    MODEL(palm_tree_geo),
    MODEL(peach_geo),
    MODEL(penguin_geo),
    MODEL(piranha_plant_geo),
    MODEL(pokey_body_part_geo),
    MODEL(pokey_head_geo),
    MODEL(purple_switch_geo),
    MODEL(red_coin_geo),
    MODEL(red_coin_no_shadow_geo),
    MODEL(scuttlebug_geo),
    MODEL(skeeter_geo),
    MODEL(snow_tree_geo),
    MODEL(snufit_geo),
    MODEL(spiky_tree_geo),
    MODEL(spindrift_geo),
    MODEL(spiny_ball_geo),
    MODEL(spiny_geo),
    MODEL(star_geo),
    MODEL(sushi_geo),
    MODEL(swoop_geo),
    MODEL(thwomp_geo),
    MODEL(toad_geo),
    MODEL(transparent_star_geo),
    MODEL(ukiki_geo),
    MODEL(unagi_geo),
    MODEL(warp_pipe_geo),
    MODEL(whomp_geo),
    MODEL(wooden_door_geo),
    MODEL(wooden_signpost_geo),
    MODEL(yellow_coin_geo),
    MODEL(yellow_coin_no_shadow_geo),
    MODEL(yoshi_geo),
};

#define NUM_MODELS ARRAY_COUNT(sModelNames)

static struct {
    struct GraphNode *node;
    s16 model;
} sSlots[MAX_SLOTS];

extern const GeoLayout spiky_tree1_geo[];
static struct GraphNode *sTrees[MAX_SLOTS]; // By slot
static u8 sTreeKinds[MAX_SLOTS];

static char sPacks[MAX_PACKS][TEXTURE_PACK_NAME_SIZE]; // Folder names. [0] is the original models.
static char sPackLabels[MAX_PACKS][TEXTURE_PACK_NAME_SIZE]; // Without spaces
static int sNumPacks = 1;

static struct {
    bool loaded;
    struct GraphNode *node; // NULL if there is no file
} sModels[MAX_PACKS][NUM_MODELS];

static struct ModelTexture sTextures[MAX_TEXTURES];
static int sNumTextures;

/* Loading. Sizes, names and vertex numbers in the files are checked, so a damaged one is only skipped. */

enum { DATA_LIGHT = 1, DATA_TEXTURE, DATA_VERTEX, DATA_DISPLAY_LIST, DATA_GEO_LAYOUT, DATA_END = 8 };
#define POINTER_CODE 0x52544E50 // PNTR
#define FUNCTION_CODE 0x434E5546 // FUNC

struct Symbol {
    const char *name;
    int nameLength;
    int type;
    void *data;
    u32 count;
};

struct Reader {
    const u8 *pos;
    const u8 *end;
    struct Symbol *symbols;
    int numSymbols;
    bool failed;
};

static const void *read_bytes(struct Reader *r, size_t size) {
    static const u8 zeros[32];
    if ((size_t) (r->end - r->pos) < size) {
        r->failed = true;
        r->pos = r->end;
        return size <= sizeof(zeros) ? zeros : NULL;
    }
    r->pos += size;
    return r->pos - size;
}

static u32 read_u32(struct Reader *r) {
    u32 v;
    memcpy(&v, read_bytes(r, 4), 4);
    return v;
}

static const char *read_name(struct Reader *r, int *length) {
    *length = *(const u8 *) read_bytes(r, 1);
    return read_bytes(r, *length);
}

// Reads a value of a display list or geo layout, which might be a pointer to something read before
static uintptr_t read_value(struct Reader *r, const struct Symbol **symbol, u32 *offset) {
    u32 value = read_u32(r);

    *symbol = NULL;
    *offset = 0;
    if (value == FUNCTION_CODE) {
        u32 index = read_u32(r);
        if (index >= ARRAY_COUNT(sGeoFunctions)) {
            r->failed = true;
            return 0;
        }
        return (uintptr_t) sGeoFunctions[index];
    }
    if (value != POINTER_CODE) {
        return value;
    }

    int length;
    const char *name = read_name(r, &length);
    *offset = read_u32(r);
    for (int i = r->numSymbols - 1; i >= 0 && !r->failed; i--) {
        const struct Symbol *s = &r->symbols[i];
        if (s->nameLength == length && memcmp(s->name, name, length) == 0) {
            *symbol = s;
            switch (s->type) {
                case DATA_LIGHT: // 1: the light, 2: the ambient light
                    return (uintptr_t) (*offset == 1 ? (void *) &((Lights1 *) s->data)->l[0] : (void *) &((Lights1 *) s->data)->a);
                case DATA_VERTEX:
                    if (*offset < s->count) {
                        return (uintptr_t) ((Vtx *) s->data + *offset);
                    }
                    break;
                default:
                    return (uintptr_t) s->data;
            }
        }
    }
    r->failed = true;
    return 0;
}

static void read_display_list(struct Reader *r, struct Symbol *out) {
    Gfx *list;

    out->count = read_u32(r);
    if (out->count > (size_t) (r->end - r->pos) / 8 || (list = calloc(out->count + 1, sizeof(Gfx))) == NULL) {
        r->failed = true;
        return;
    }
    out->data = list;
    for (u32 i = 0; i < out->count && !r->failed; i++) {
        const struct Symbol *symbol;
        u32 offset;
        u32 w0 = read_u32(r);
        u8 opcode = w0 >> 24;
        int wanted = 0;

        list[i].words.w0 = w0;
        list[i].words.w1 = read_value(r, &symbol, &offset);
        if (opcode == (u8) G_VTX) {
            u32 count = (w0 >> 12) & 0xFF, end = (w0 >> 1) & 0x7F;
            wanted = DATA_VERTEX;
            if (count > end || end > 64 || symbol == NULL || offset + count > symbol->count) {
                r->failed = true;
            }
        } else if (opcode == (u8) G_TRI1 || opcode == (u8) G_TRI2) {
            u32 w1 = list[i].words.w1;
            if (((w0 | (opcode == (u8) G_TRI2 ? w1 : 0)) & 0x808080) != 0) {
                r->failed = true; // Vertex 64 or higher
            }
        } else if (opcode == (u8) G_DL) {
            wanted = DATA_DISPLAY_LIST;
        } else if (opcode == (u8) G_SETTIMG) {
            wanted = DATA_TEXTURE;
        } else if (opcode == (u8) G_MOVEMEM) {
            wanted = DATA_LIGHT;
        } else if (opcode == (u8) G_MTX || opcode == (u8) G_NOOP) {
            r->failed = true;
        }
        if (wanted != (symbol != NULL ? symbol->type : 0)) {
            r->failed = true;
        }
    }
    // One extra, in case the file doesn't end the list
    gSPEndDisplayList(&list[out->count]);
}

static void read_geo_layout(struct Reader *r, struct Symbol *out) {
    GeoLayout *layout;

    out->count = read_u32(r);
    if (out->count > (size_t) (r->end - r->pos) / 4 || (layout = calloc(out->count + 1, sizeof(GeoLayout))) == NULL) {
        r->failed = true;
        return;
    }
    out->data = layout;
    for (u32 i = 0; i < out->count && !r->failed; i++) {
        const struct Symbol *symbol;
        u32 offset;
        layout[i] = read_value(r, &symbol, &offset);
    }
    layout[out->count] = 0x01; // GEO_END
}

static struct GraphNode *parse_model(const u8 *file, size_t size, const char *name) {
    struct Reader r = { .pos = file, .end = file + size };
    const GeoLayout *main = NULL;
    int capacity = 0;

    while (r.pos < r.end && !r.failed) {
        int type = *(const u8 *) read_bytes(&r, 1);
        if (type == DATA_END) {
            break; // Only animation data that isn't needed comes after this
        }
        if (r.numSymbols == capacity) {
            capacity = capacity * 2 + 64;
            r.symbols = realloc(r.symbols, capacity * sizeof(*r.symbols));
        }

        struct Symbol s = { .type = type };
        s.name = read_name(&r, &s.nameLength);
        if (r.failed) {
            break;
        }
        switch (type) {
            case DATA_LIGHT:
                s.data = malloc(sizeof(Lights1));
                memcpy(s.data, read_bytes(&r, 24), 24);
                break;
            case DATA_TEXTURE:
                s.count = read_u32(&r);
                const u8 *png = read_bytes(&r, s.count);
                if (png == NULL || sNumTextures == MAX_TEXTURES) {
                    r.failed = true;
                } else {
                    sTextures[sNumTextures].file = png;
                    sTextures[sNumTextures].size = s.count;
                    sTextures[sNumTextures].name = s.name;
                    sTextures[sNumTextures].name_length = s.nameLength;
                    s.data = &sTextures[sNumTextures++];
                }
                break;
            case DATA_VERTEX: {
                s.count = read_u32(&r);
                Vtx *vertices = s.count <= (size_t) (r.end - r.pos) / 16 ? calloc(s.count + 1, sizeof(Vtx)) : NULL;
                if (vertices == NULL) {
                    r.failed = true;
                    break;
                }
                for (u32 i = 0; i < s.count; i++) {
                    s16 v[6];
                    memcpy(v, read_bytes(&r, 12), 12);
                    for (int j = 0; j < 3; j++) {
                        vertices[i].v.ob[j] = v[j];
                    }
                    vertices[i].v.tc[0] = v[4];
                    vertices[i].v.tc[1] = v[5];
                    memcpy(vertices[i].v.cn, read_bytes(&r, 4), 4);
                }
                s.data = vertices;
                break;
            }
            case DATA_DISPLAY_LIST:
                read_display_list(&r, &s);
                break;
            case DATA_GEO_LAYOUT:
                read_geo_layout(&r, &s);
                if ((size_t) s.nameLength == strlen(name) && memcmp(s.name, name, s.nameLength) == 0) {
                    main = s.data;
                }
                break;
            default:
                r.failed = true;
                break;
        }
        r.symbols[r.numSymbols++] = s;
    }
    free(r.symbols);
    if (r.failed || main == NULL) {
        fprintf(stderr, "Model %s is damaged or in an unknown format\n", name);
        return NULL;
    }

    // An empty pool that is never freed. Unlike the game's own, it outlives the level.
    struct AllocOnlyPool *pool = calloc(1, 64);
    return process_geo_layout(pool, (void *) main);
}

static const Lights1 sMetallicSphereLight = gdSPDefLights1(
    0x06, 0x06, 0x08,
    0x12, 0x13, 0x17, 0x28, 0x28, 0x28
);

// Smooth procedural 3D sphere for metallic balls that have no .bin replacement (such as Chain Chomp's chain).
static struct GraphNode *build_metallic_sphere(int radius, f32 scale, u8 shadowAlpha, s16 shadowSize) {
    enum { SLICES = 24, STACKS = 14, RING = SLICES + 1 };
    const float pi = 3.14159265358979323846f;
    Vtx *verts = calloc((STACKS + 1) * RING, sizeof(Vtx));
    Gfx *list = calloc(16 + STACKS * (SLICES + 2), sizeof(Gfx));
    struct AllocOnlyPool *pool = calloc(1, 64);
    if (verts == NULL || list == NULL || pool == NULL) {
        free(verts);
        free(list);
        free(pool);
        return NULL;
    }

    for (int i = 0; i <= STACKS; i++) {
        float phi = pi * (float) i / (float) STACKS;
        float cy = cosf(phi), sy = sinf(phi);
        for (int j = 0; j <= SLICES; j++) {
            float theta = 2.0f * pi * (float) j / (float) SLICES;
            float nx = sy * cosf(theta);
            float ny = cy;
            float nz = sy * sinf(theta);
            Vtx *v = &verts[i * RING + j];
            v->n.ob[0] = (s16) lroundf(nx * (float) radius);
            v->n.ob[1] = (s16) lroundf(ny * (float) radius);
            v->n.ob[2] = (s16) lroundf(nz * (float) radius);
            int nxi = (int) lroundf(nx * 127.0f);
            int nyi = (int) lroundf(ny * 127.0f);
            int nzi = (int) lroundf(nz * 127.0f);
            v->n.n[0] = (s8) (nxi < -127 ? -127 : nxi > 127 ? 127 : nxi);
            v->n.n[1] = (s8) (nyi < -127 ? -127 : nyi > 127 ? 127 : nyi);
            v->n.n[2] = (s8) (nzi < -127 ? -127 : nzi > 127 ? 127 : nzi);
            v->n.a = 0xFF;
        }
    }

    Gfx *dl = list;
    gDPPipeSync(dl++);
    gSPClearGeometryMode(dl++, G_TEXTURE_GEN | G_TEXTURE_GEN_LINEAR);
    gSPSetGeometryMode(dl++, G_CULL_BACK | G_LIGHTING | G_SHADING_SMOOTH);
    gDPSetCombineMode(dl++, G_CC_SHADE, G_CC_SHADE);
    gSPTexture(dl++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gSPLight(dl++, &sMetallicSphereLight.l, 1);
    gSPLight(dl++, &sMetallicSphereLight.a, 2);
    for (int i = 0; i < STACKS; i++) {
        gSPVertex(dl++, &verts[i * RING], 2 * RING, 0);
        for (int j = 0; j < SLICES; j++) {
            int a = j, b = j + 1, c = RING + j, d = RING + j + 1;
            if (i == 0) {
                gSP1Triangle(dl++, a, d, c, 0);
            } else if (i == STACKS - 1) {
                gSP1Triangle(dl++, a, b, c, 0);
            } else {
                gSP2Triangles(dl++, a, b, c, 0, b, d, c, 0);
            }
        }
    }
    gDPPipeSync(dl++);
    gSPEndDisplayList(dl++);

    struct GraphNode *dlNode = &init_graph_node_display_list(pool, NULL, LAYER_OPAQUE, list)->node;
    struct GraphNode *inner = dlNode;
    if (scale != 1.0f) {
        struct GraphNode *scaleNode = &init_graph_node_scale(pool, NULL, 0, NULL, scale)->node;
        geo_add_child(scaleNode, inner);
        inner = scaleNode;
    }
    if (shadowSize > 0) {
        // shadowType 1 = SHADOW_CIRCLE_4_VERTS
        struct GraphNode *shadowNode = &init_graph_node_shadow(pool, NULL, shadowSize, shadowAlpha, 1)->node;
        geo_add_child(shadowNode, inner);
        return shadowNode;
    }
    return inner;
}

static struct GraphNode *load_model(int pack, int model) {
    char path[256];
    struct GraphNode *node = NULL;

    snprintf(path, sizeof(path), PACKS_FOLDER "/%s/%s.bin", sPacks[pack], sModelNames[model].name);
    FILE *f = fopen(path, "rb");
    if (f != NULL) {
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        rewind(f);
        // Kept in memory, because the textures are used from there
        u8 *data = size > 0 ? malloc(size) : NULL;
        if (data != NULL && fread(data, 1, size, f) == (size_t) size) {
            node = parse_model(data, size, sModelNames[model].name);
        }
        fclose(f);
    }
    if (node == NULL) {
        const void *geo = sModelNames[model].geoLayout;
        if (geo == metallic_ball_geo) {
            node = build_metallic_sphere(26, 1.0f, 0x96, 60);
        } else if (geo == bowling_ball_geo) {
            node = build_metallic_sphere(49, 170393.0f / 65536.0f, 0xC8, 280);
        } else if (geo == bowling_ball_track_geo) {
            node = build_metallic_sphere(49, 170393.0f / 65536.0f, 0, 0);
        }
    }
    return node;
}

/* Interface */

static int compare_packs(const void *a, const void *b) {
    return strcmp(a, b);
}

static bool is_folder(const char *name) {
    char path[512];
    struct stat info;
    snprintf(path, sizeof(path), "%s/%s", PACKS_FOLDER, name);
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

void hd_models_init(void) {
#ifdef _WIN32
    mkdir(PACKS_FOLDER);
#else
    mkdir(PACKS_FOLDER, 0755);
#endif
    DIR *dir = opendir(PACKS_FOLDER);
    struct dirent *entry;
    while (dir != NULL && (entry = readdir(dir)) != NULL && sNumPacks < MAX_PACKS) {
        if (entry->d_name[0] != '.' && is_folder(entry->d_name) && strlen(entry->d_name) < TEXTURE_PACK_NAME_SIZE) {
            strcpy(sPacks[sNumPacks++], entry->d_name);
        }
    }
    if (dir != NULL) {
        closedir(dir);
    }
    qsort(sPacks[1], sNumPacks - 1, sizeof(sPacks[0]), compare_packs);
    strcpy(sPacks[0], "original");
    for (int i = 0; i < sNumPacks; i++) {
        strcpy(sPackLabels[i], sPacks[i]);
        for (char *c = sPackLabels[i]; *c != 0; c++) {
            if (*c == ' ') {
                *c = '_'; // The config file can't hold spaces
            }
        }
    }
}

int model_packs_count(void) {
    return sNumPacks;
}

const char *model_packs_name(int index) {
    return sPackLabels[index];
}

void hd_models_register(int slot, struct GraphNode *node, const void *geoLayout) {
    if (slot < 0 || slot >= MAX_SLOTS) {
        return;
    }
    // The memory of a model from the previous level might be used for a different one now
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (sSlots[i].node == node) {
            sSlots[i].node = NULL;
        }
        if (sTrees[i] == node) {
            sTrees[i] = NULL;
        }
    }
    sTreeKinds[slot] = geoLayout == NULL ? TREE_KIND_NONE : geoLayout == bubbly_tree_geo ? TREE_KIND_BROADLEAF
                       : geoLayout == spiky_tree_geo || geoLayout == spiky_tree1_geo ? TREE_KIND_FIR
                       : geoLayout == snow_tree_geo ? TREE_KIND_SNOWY_FIR : geoLayout == palm_tree_geo ? TREE_KIND_PALM : TREE_KIND_NONE;
    sTrees[slot] = sTreeKinds[slot] != TREE_KIND_NONE ? node : NULL;
    sSlots[slot].node = NULL;
    for (size_t i = 0; i < NUM_MODELS; i++) {
        if (sModelNames[i].geoLayout == geoLayout) {
            sSlots[slot].node = node;
            sSlots[slot].model = i;
        }
    }
}

int hd_models_tree(const struct GraphNode *node) {
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (sTrees[i] != NULL && sTrees[i] == node) {
            return sTreeKinds[i];
        }
    }
    return TREE_KIND_NONE;
}

struct GraphNode *hd_models_resolve(struct GraphNode *node) {
    static char lastName[TEXTURE_PACK_NAME_SIZE];
    static int pack;

    if (strcmp(lastName, configModelPack) != 0) {
        strcpy(lastName, configModelPack);
        pack = 0;
        for (int i = 1; i < sNumPacks; i++) {
            if (strcmp(sPackLabels[i], configModelPack) == 0) {
                pack = i;
            }
        }
    }
    if (pack == 0 || node == NULL) {
        return node;
    }
    for (int i = 0; i < MAX_SLOTS; i++) {
        if (sSlots[i].node == node) {
            int model = sSlots[i].model;
            if (!sModels[pack][model].loaded) {
                sModels[pack][model].loaded = true;
                sModels[pack][model].node = load_model(pack, model);
            }
            return sModels[pack][model].node != NULL ? sModels[pack][model].node : node;
        }
    }
    return node;
}

const struct ModelTexture *hd_models_texture(const void *address) {
    const struct ModelTexture *t = address;
    return t >= sTextures && t < sTextures + MAX_TEXTURES ? t : NULL;
}
