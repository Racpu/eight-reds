// Texture packs and materials with relief, for bgfx on all platforms
#ifdef ENABLE_BGFX

#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <strings.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "SDL.h"

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../tools/stb/stb_image.h"
#pragma GCC diagnostic pop

#include "../graphics_options.h"
#include "../ground.h"
#include "../hd_models.h"
#include "texture_names.h"
#include "texture_packs.h"

#define PACKS_FOLDER "texturas"
#define MAX_PACKS 64
#define MAX_PHOTOS 64
#define MAX_PATH_SIZE 1024
#define MAX_IMAGE_SIZE 8192
#define IMAGE_BUCKETS 1024
#define MAX_LOADERS 6
#define CACHE_BYTES (1536ull << 20)
#define BYTES_PER_FRAME (24u << 20) // What is handed to the renderer at once, or the game would stop for a moment
#define FRAMES_TO_KEEP 600

enum ImageState { IMAGE_UNLOADED, IMAGE_LOADING, IMAGE_READ, IMAGE_READY, IMAGE_FAILED };

static char sPackFolders[MAX_PACKS][TEXTURE_PACK_NAME_SIZE]; // [0] is the original textures
static char sPackNames[MAX_PACKS][TEXTURE_PACK_NAME_SIZE] = { "original" };
static int sNumPacks = 1;

static char sPackRoot[MAX_PATH_SIZE]; // Of the pack in use, or empty
static char sPackInUse[TEXTURE_PACK_NAME_SIZE];

static struct HdImage *sImages[IMAGE_BUCKETS]; // By their paths. Only added to.
static uint64_t sLoadedBytes;
static uint32_t sFrame;

// Shared with the loaders
static SDL_mutex *sMutex;
static SDL_cond *sWork;
static struct HdImage *sQueue[4096];
static unsigned int sQueueStart, sQueueEnd;
static struct HdImage *sFinished[4096];
static unsigned int sFinishedStart, sFinishedEnd;

// Never freed, because textures might still refer to those of the pack before
static struct HdMaterial **sMaterials;
static int sNumMaterials;

/* Packs */

static bool is_folder(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

static bool file_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode);
}

static int compare_names(const void *a, const void *b) {
    return strcasecmp(a, b);
}

static void find_packs(void) {
#ifdef _WIN32
    _mkdir(PACKS_FOLDER);
#else
    mkdir(PACKS_FOLDER, 0755);
#endif
    DIR *dir = opendir(PACKS_FOLDER);
    struct dirent *entry;
    while (dir != NULL && (entry = readdir(dir)) != NULL && sNumPacks < MAX_PACKS) {
        char path[MAX_PATH_SIZE];
        snprintf(path, sizeof(path), PACKS_FOLDER "/%s", entry->d_name);
        if (entry->d_name[0] != '.' && strlen(entry->d_name) < TEXTURE_PACK_NAME_SIZE && is_folder(path)) {
            strcpy(sPackFolders[sNumPacks++], entry->d_name);
        }
    }
    if (dir != NULL) {
        closedir(dir);
    }
    qsort(sPackFolders[1], sNumPacks - 1, sizeof(sPackFolders[0]), compare_names);
    for (int i = 1; i < sNumPacks; i++) {
        strcpy(sPackNames[i], sPackFolders[i]);
        for (char *c = sPackNames[i]; *c != '\0'; c++) {
            *c = *c == ' ' ? '_' : *c; // The config file can't hold spaces
        }
    }
}

int texture_packs_count(void) {
    return sNumPacks;
}

const char *texture_packs_name(int index) {
    return sPackNames[index];
}

/* Images. What follows runs in the loaders. */

static uint8_t *read_file(const char *path, uint32_t *size) {
    FILE *file = fopen(path, "rb");
    uint8_t *data = NULL;
    if (file != NULL) {
        fseek(file, 0, SEEK_END);
        const long length = ftell(file);
        rewind(file);
        data = length > 0 ? malloc(length) : NULL;
        if (data != NULL && fread(data, 1, length, file) != (size_t) length) {
            free(data);
            data = NULL;
        }
        *size = length;
        fclose(file);
    }
    return data;
}

static size_t bytes_with_mips(int width, int height, int *mips) {
    size_t size = 0;
    for (*mips = 1;; ++*mips) {
        size += (size_t) 4 * width * height;
        if (width == 1 && height == 1) {
            return size;
        }
        width = width > 1 ? width / 2 : 1;
        height = height > 1 ? height / 2 : 1;
    }
}

// Each one half as large as the one before, right after it
static void make_mips(uint8_t *pixels, int width, int height) {
    while (width > 1 || height > 1) {
        const int w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1;
        const int right = width > 1 ? 4 : 0;
        const size_t below = height > 1 ? (size_t) 4 * width : 0;
        uint8_t *next = pixels + (size_t) 4 * width * height;
        for (int y = 0; y < h; y++) {
            const uint8_t *in = pixels + (size_t) 4 * width * (height > 1 ? 2 * y : 0);
            uint8_t *out = next + (size_t) 4 * w * y;
            for (int x = 0; x < w; x++, in += 8, out += 4) {
                for (int c = 0; c < 4; c++) {
                    out[c] = (in[c] + in[c + right] + in[c + below] + in[c + right + below] + 2) / 4;
                }
            }
        }
        pixels = next, width = w, height = h;
    }
}

// Transparent pixels get the average color, or cut out shapes get dark edges when filtered
static void fill_transparent(uint8_t *pixels, size_t count) {
    uint64_t sum[4] = { 0 };
    for (size_t i = 0; i < count; i++) {
        const uint8_t *p = &pixels[4 * i];
        for (int c = 0; c < 3; c++) {
            sum[c] += p[c] * p[3];
        }
        sum[3] += p[3];
    }
    if (sum[3] == 0 || sum[3] == 255 * (uint64_t) count) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        uint8_t *p = &pixels[4 * i];
        for (int c = 0; c < 3 && p[3] == 0; c++) {
            p[c] = sum[c] / sum[3];
        }
    }
}

// The original skies are 248x248 with 32x32 tiles, each sharing its last row and column with the next. The column after the
// last one is the first again.
static uint8_t *cut_tile(uint8_t *whole, int *width, int *height, int tile) {
    const int w = *width, h = *height, size_x = w * 32 / 248, size_y = h * 32 / 248;
    const int left = w * (tile % 8) * 31 / 248, top = h * (tile / 8) * 31 / 248;
    uint8_t *pixels = size_x > 0 && size_y > 0 ? malloc((size_t) 4 * size_x * size_y) : NULL;
    for (int y = 0; pixels != NULL && y < size_y; y++) {
        for (int x = 0; x < size_x; x++) {
            const int from_y = top + y < h ? top + y : h - 1;
            memcpy(&pixels[4 * ((size_t) y * size_x + x)], &whole[4 * ((size_t) from_y * w + (left + x) % w)], 4);
        }
    }
    stbi_image_free(whole);
    *width = size_x;
    *height = size_y;
    return pixels;
}

static bool ends_with(const char *text, const char *end) {
    const size_t a = strlen(text), b = strlen(end);
    return a >= b && strcmp(text + a - b, end) == 0;
}

static void keep_shape(struct HdImage *image) {
    int width = image->width, height = image->height;
    const uint8_t *pixels = image->pixels;
    bool holes = false;

    for (int i = 1; i < image->mips && (width > HD_SHAPE_SIZE || height > HD_SHAPE_SIZE); i++) {
        pixels += (size_t) 4 * width * height;
        width = width > 1 ? width / 2 : 1;
        height = height > 1 ? height / 2 : 1;
    }
    if (image->shape != NULL || width > HD_SHAPE_SIZE || height > HD_SHAPE_SIZE) {
        return;
    }
    for (int i = 0; i < width * height && !holes; i++) {
        holes = pixels[4 * i + 3] < 128;
    }
    uint8_t *shape = holes ? malloc(width * height) : NULL;
    if (shape != NULL) {
        for (int i = 0; i < width * height; i++) {
            shape[i] = pixels[4 * i + 3];
        }
        image->shape_width = width;
        image->shape_height = height;
        image->shape = shape;
    }
}

static void load_image(struct HdImage *image) {
    int width, height, channels;
    uint32_t size = image->file_size;
    uint8_t *own = image->file == NULL ? read_file(image->path, &size) : NULL;
    const uint8_t *data = image->file != NULL ? image->file : own;
    uint8_t *pixels = NULL;

    if (data != NULL && size < 1u << 30 && stbi_info_from_memory(data, size, &width, &height, &channels) && width <= MAX_IMAGE_SIZE && height <= MAX_IMAGE_SIZE) {
        pixels = stbi_load_from_memory(data, size, &width, &height, &channels, 4);
    }
    free(own);
    if (pixels != NULL && image->sky_tile >= 0) {
        pixels = cut_tile(pixels, &width, &height, image->sky_tile);
    }
    if (pixels != NULL) {
        // The four channels of a relief are not a color and its transparency
        if (!ends_with(image->path, "_relevo.png")) {
            fill_transparent(pixels, (size_t) width * height);
        }
        int mips = 1;
        if (image->sky_tile < 0) {
            uint8_t *larger = realloc(pixels, bytes_with_mips(width, height, &mips));
            if (larger != NULL) {
                pixels = larger;
                make_mips(pixels, width, height);
            } else {
                mips = 1;
            }
        }
        image->width = width;
        image->height = height;
        image->mips = mips;
    }
    image->pixels = pixels;
    if (pixels != NULL && image->sky_tile < 0 && !ends_with(image->path, "_relevo.png")) {
        keep_shape(image);
    }
}

static int run_loader(void *argument) {
    (void) argument;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (;;) {
        SDL_LockMutex(sMutex);
        while (sQueueStart == sQueueEnd) {
            SDL_CondWait(sWork, sMutex);
        }
        struct HdImage *image = sQueue[sQueueStart++ % 4096];
        SDL_UnlockMutex(sMutex);

        load_image(image);

        SDL_LockMutex(sMutex);
        sFinished[sFinishedEnd++ % 4096] = image; // Never full: what is loading at once fits in the queue
        SDL_UnlockMutex(sMutex);
    }
    return 0;
}

/* Images, in the main thread */

static int sNumLoading;

static uint64_t image_bytes(const struct HdImage *image) {
    return (uint64_t) image->width * image->height * (image->mips > 1 ? 16 : 12) / 3;
}

static struct HdImage *get_image(const char *path, const uint8_t *file, uint32_t file_size, int sky_tile) {
    uint32_t hash = 2166136261u + sky_tile;
    for (const char *c = path; *c != '\0'; c++) {
        hash = (hash ^ (uint8_t) *c) * 16777619u;
    }
    struct HdImage **bucket = &sImages[hash % IMAGE_BUCKETS];
    for (struct HdImage *image = *bucket; image != NULL; image = image->next) {
        if (image->sky_tile == sky_tile && strcmp(image->path, path) == 0) {
            return image;
        }
    }
    struct HdImage *image = calloc(1, sizeof(*image));
    image->path = strdup(path);
    image->file = file;
    image->file_size = file_size;
    image->sky_tile = sky_tile;
    image->next = *bucket;
    *bucket = image;
    return image;
}

bool hd_image_ready(struct HdImage *image) {
    image->last_used = sFrame;
    if (image->state == IMAGE_UNLOADED && sNumLoading < 4096) {
        image->state = IMAGE_LOADING;
        sNumLoading++;
        SDL_LockMutex(sMutex);
        sQueue[sQueueEnd++ % 4096] = image;
        SDL_CondSignal(sWork);
        SDL_UnlockMutex(sMutex);
    }
    return image->state == IMAGE_READY;
}

static void release_pixels(void *pixels, void *data) {
    (void) data;
    stbi_image_free(pixels);
}

// The least recently used ones, but none that might be on the screen
static void forget_old_images(void) {
    while (sLoadedBytes > CACHE_BYTES) {
        struct HdImage *oldest = NULL;
        for (int i = 0; i < IMAGE_BUCKETS; i++) {
            for (struct HdImage *image = sImages[i]; image != NULL; image = image->next) {
                if (image->state == IMAGE_READY && sFrame - image->last_used > FRAMES_TO_KEEP && (oldest == NULL || sFrame - image->last_used > sFrame - oldest->last_used)) {
                    oldest = image;
                }
            }
        }
        if (oldest == NULL) {
            return;
        }
        bgfx_destroy_texture(oldest->handle);
        oldest->state = IMAGE_UNLOADED;
        sLoadedBytes -= image_bytes(oldest);
    }
}

void hd_textures_poll(void) {
    uint64_t bytes = 0;

    sFrame++;
    while (sNumLoading > 0 && bytes < BYTES_PER_FRAME) {
        struct HdImage *image = NULL;
        SDL_LockMutex(sMutex);
        if (sFinishedStart != sFinishedEnd) {
            image = sFinished[sFinishedStart++ % 4096];
        }
        SDL_UnlockMutex(sMutex);
        if (image == NULL) {
            break;
        }
        sNumLoading--;
        if (image->pixels == NULL) {
            fprintf(stderr, "Could not read texture %s\n", image->path);
            image->state = IMAGE_FAILED;
            continue;
        }
        int mips;
        const size_t size = image->mips > 1 ? bytes_with_mips(image->width, image->height, &mips) : (size_t) 4 * image->width * image->height;
        image->handle = bgfx_create_texture_2d(image->width, image->height, image->mips > 1, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0,
                                               bgfx_make_ref_release(image->pixels, size, release_pixels, NULL), 0);
        image->pixels = NULL; // bgfx frees them
        if (!BGFX_HANDLE_IS_VALID(image->handle)) {
            image->state = IMAGE_FAILED;
            continue;
        }
        image->state = IMAGE_READY;
        image->last_used = sFrame;
        sLoadedBytes += image_bytes(image);
        bytes += size;
    }
    if (bytes > 0) {
        forget_old_images();
    }
}

void hd_textures_init(void) {
    find_packs();
    sMutex = SDL_CreateMutex();
    sWork = SDL_CreateCond();
    int loaders = SDL_GetCPUCount() - 2;
    loaders = loaders < 1 ? 1 : loaders > MAX_LOADERS ? MAX_LOADERS : loaders;
    for (int i = 0; i < loaders; i++) {
        SDL_Thread *thread = SDL_CreateThread(run_loader, "hd textures", NULL);
        if (thread != NULL) {
            SDL_DetachThread(thread);
        }
    }
}

/* Materials */

static struct HdImage *file_image(const char *format, const char *a, const char *b) {
    char path[MAX_PATH_SIZE];
    snprintf(path, sizeof(path), format, a, b);
    return get_image(path, NULL, 0, -1);
}

static struct HdMaterial *new_material(const char *name) {
    struct HdMaterial *m = calloc(1, sizeof(*m));
    m->name = strdup(name);
    if (sNumMaterials % 64 == 0) {
        sMaterials = realloc(sMaterials, (sNumMaterials + 64) * sizeof(*sMaterials));
    }
    sMaterials[sNumMaterials++] = m;
    return m;
}

// The last one, like in a dictionary
static struct HdMaterial *find_material(const char *name) {
    for (int i = sNumMaterials - 1; i >= 0; i--) {
        if (strcmp(sMaterials[i]->name, name) == 0) {
            return sMaterials[i];
        }
    }
    return NULL;
}

// The format is described in tools/make_texture_pack.c
static void load_materials(void) {
    struct HdMaterialPart parts[MAX_PHOTOS];
    char photos[MAX_PHOTOS][128], line[1024], path[MAX_PATH_SIZE];
    int num_photos = 0;

    sNumMaterials = 0;
    sMaterials = NULL;
    snprintf(path, sizeof(path), "%s/materiais.txt", sPackRoot);
    FILE *file = sPackRoot[0] != '\0' ? fopen(path, "r") : NULL;
    while (file != NULL && fgets(line, sizeof(line), file) != NULL) {
        char name[128], kind[32];
        struct HdMaterialPart p = { 0 };

        if (sscanf(line, "photo %127s %31s %f %f %f %f", name, kind, &p.size, &p.depth, &p.round, &p.gloss) >= 4) {
            if (num_photos < MAX_PHOTOS && strstr(name, "..") == NULL) {
                p.mapping = strcmp(kind, "natural") == 0 ? 2 : strcmp(kind, "masonry") == 0 ? 1 : 0;
                p.size = fmaxf(p.size, 1.0f);
                parts[num_photos] = p;
                strcpy(photos[num_photos++], name);
            }
            continue;
        }

        float depth, metal = 0.0f, rust = 0.0f;
        int cool = 0;
        if (sscanf(line, "%127s %31s %f %f %f %d", name, kind, &depth, &metal, &rust, &cool) >= 3 && (strcmp(kind, "own") == 0 || strcmp(kind, "cutout") == 0)) {
            if (strstr(name, "..") == NULL) {
                struct HdMaterial *m = new_material(name);
                m->mode = strcmp(kind, "own") == 0 ? 3 : 4;
                m->repeat[0] = m->repeat[1] = 1;
                m->metal = metal, m->rust = rust, m->cool = cool != 0;
                m->parts[0] = m->parts[1] = (struct HdMaterialPart) { .size = 1, .depth = depth, .tint = { 1, 1, 1 } };
                m->colors[0] = file_image("%s/%s.png", sPackRoot, name); // The same that hd_textures_find returns
                for (char *c = name; *c != '\0'; c++) {
                    *c = *c == '/' ? '_' : *c;
                }
                m->reliefs[0] = file_image("%s/materiais/%s_relevo.png", sPackRoot, name);
            }
            continue;
        }

        int photo[2] = { 0, 0 };
        float t[2][3] = { { 0 } }, repeat[2];
        const int fields = sscanf(line, "%127s %31s %f %f %d %f %f %f %d %f %f %f", name, kind, &repeat[0], &repeat[1],
                                  &photo[0], &t[0][0], &t[0][1], &t[0][2], &photo[1], &t[1][0], &t[1][1], &t[1][2]);
        if (fields < 8) {
            continue;
        }
        const int mode = strcmp(kind, "grass") == 0 ? 2 : strcmp(kind, "detail") == 0 ? 1 : 0;
        if (fields != (mode == 2 ? 12 : 8) || photo[0] < 0 || photo[0] >= num_photos || photo[1] < 0 || photo[1] >= num_photos) {
            continue;
        }
        struct HdMaterial *m = new_material(name);
        m->mode = mode;
        memcpy(m->repeat, repeat, sizeof(repeat));
        for (int i = 0; i < 2; i++) {
            m->parts[i] = parts[photo[i]];
            memcpy(m->parts[i].tint, t[i], sizeof(t[i]));
            if (i == 0 || mode == 2) {
                m->colors[i] = file_image("%s/materiais/%s.jpg", sPackRoot, photos[photo[i]]);
                m->reliefs[i] = file_image("%s/materiais/%s_relevo.png", sPackRoot, photos[photo[i]]);
            }
        }
    }
    if (file != NULL) {
        fclose(file);
    }
}

static void select_pack(void) {
    if (strcmp(sPackInUse, configTexturePack) == 0) {
        return;
    }
    snprintf(sPackInUse, sizeof(sPackInUse), "%s", configTexturePack);
    sPackRoot[0] = '\0';
    for (int i = 1; i < sNumPacks; i++) {
        if (strcmp(sPackNames[i], sPackInUse) == 0) {
            snprintf(sPackRoot, sizeof(sPackRoot), PACKS_FOLDER "/%s/gfx", sPackFolders[i]);
            if (!is_folder(sPackRoot)) {
                snprintf(sPackRoot, sizeof(sPackRoot), PACKS_FOLDER "/%s", sPackFolders[i]);
            }
        }
    }
    load_materials();
}

bool hd_material_ready(struct HdMaterial *material) {
    bool ready = true;
    for (int i = 0; i < (material->mode == 2 ? 2 : 1); i++) {
        // All of them, so that they load at the same time
        const bool color = hd_image_ready(material->colors[i]), relief = hd_image_ready(material->reliefs[i]);
        ready = ready && color && relief;
    }
    return ready;
}

/* Names of the original textures */

// Finds the first entry with this hash
static bool has_name(uint64_t hash, size_t *index) {
    size_t lo = 0, hi = gTextureNamesCount;
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (gTextureNames[mid].hash < hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    *index = lo;
    return lo < gTextureNamesCount && gTextureNames[lo].hash == hash;
}

// Finds the names of a texture. The size is an upper limit: a few models load twice the size of the texture they use.
static bool find_names(const uint8_t *data, size_t size, size_t *index) {
    uint64_t hash = 0xCBF29CE484222325;
    for (size_t i = 0; i < size; i++) {
        if (i == size / 2 && has_name(hash, index)) {
            return true;
        }
        hash = (hash ^ data[i]) * 0x100000001B3;
    }
    return has_name(hash, index);
}

// Some textures are in the game more than once, under different names
const char *hd_textures_name(const uint8_t *data, size_t size, int i) {
    size_t first;
    if (!find_names(data, size, &first) || first + i >= gTextureNamesCount || gTextureNames[first + i].hash != gTextureNames[first].hash) {
        return NULL;
    }
    return gTextureNames[first + i].name;
}

// Returns which of these a texture is, or -1
static int which_of(const uint8_t *data, size_t size, const char *const *names, int count) {
    size_t i;
    if (hd_models_texture(data) != NULL || !find_names(data, size, &i)) {
        return -1;
    }
    for (const uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        for (int k = 0; k < count; k++) {
            if (strcmp(gTextureNames[i].name, names[k]) == 0) {
                return k;
            }
        }
    }
    return -1;
}

bool hd_textures_railing(const uint8_t *data, size_t size) {
    static const char *const names[] = { "textures/inside/inside_castle_textures.08800.rgba16" };
    return which_of(data, size, names, 1) >= 0;
}

bool hd_textures_bars(const uint8_t *data, size_t size) {
    static const char *const names[] = {
        "actors/haunted_cage/bbh_cage_bars.rgba16", "levels/bbh/2.rgba16", "levels/bitfs/0.rgba16", "levels/bob/0.rgba16", "levels/castle_grounds/0.rgba16",
        "levels/ccm/0.rgba16", "levels/ccm/2.rgba16", "levels/ddd/1.rgba16", "levels/jrb/0.rgba16", "levels/ssl/4.rgba16", "levels/ttc/0.rgba16",
        "levels/vcutm/0.rgba16", "textures/cave/hmc_textures.01000.rgba16", "textures/fire/lll_textures.00000.rgba16",
        "textures/fire/lll_textures.00800.rgba16", "textures/generic/bob_textures.00000.rgba16", "textures/generic/bob_textures.08800.rgba16",
        "textures/grass/wf_textures.00000.rgba16", "textures/machine/ttc_textures.00000.rgba16", "textures/outside/castle_grounds_textures.05800.rgba16",
        "textures/sky/metal_hole.rgba16", "textures/sky/rr_textures.03800.rgba16", "textures/snow/ccm_textures.00000.rgba16", "textures/snow/ccm_textures.05800.rgba16",
        "textures/snow/ccm_textures.06800.rgba16", "textures/spooky/bbh_textures.00000.rgba16", "textures/spooky/bbh_textures.08000.rgba16",
    };
    return which_of(data, size, names, sizeof(names) / sizeof(names[0])) >= 0;
}

int hd_textures_lawn(const uint8_t *data, size_t size) {
    static const char *const names[] = {
        "textures/outside/castle_grounds_textures.03800.rgba16", "textures/outside/castle_grounds_textures.04000.rgba16",
        "textures/generic/bob_textures.05800.rgba16", "textures/grass/wf_textures.05800.rgba16",
        "textures/grass/wf_textures.02000.rgba16", "levels/bob/2.rgba16", // Flowers (2)
        "textures/grass/wf_textures.02800.rgba16", "levels/bob/3.rgba16", // The sides of the flower beds (3)
        "textures/generic/bob_textures.08000.rgba16", "levels/ssl/2.rgba16", "levels/ssl/7.rgba16", // Desert sand biome props (4)
        "textures/snow/ccm_textures.01000.rgba16", "textures/snow/ccm_textures.02000.rgba16",
        "textures/snow/ccm_textures.03000.rgba16", "textures/snow/ccm_textures.06000.rgba16",
        "textures/snow/ccm_textures.08800.rgba16", "levels/ccm/12.rgba16", "levels/sl/4.rgba16", // Snow biome props (5)
        "textures/mountain/ttm_textures.03800.rgba16", // Alpine mountain ground props (6)
    };
    const int k = which_of(data, size, names, sizeof(names) / sizeof(names[0]));
    return k < 0 ? 0 : k < 4 ? 1 : k < 6 ? 2 : k < 8 ? 3 : k < 11 ? 4 : k < 18 ? 5 : 6;
}

int hd_textures_water(const uint8_t *data, size_t size) {
    static const char *const names[] = {
        "textures/segment2/segment2.11C58.rgba16", "textures/segment2/segment2.12458.rgba16", "textures/segment2/segment2.12C58.rgba16",
    };
    return which_of(data, size, names, 3) + 1;
}

bool hd_textures_tree_shadow(const uint8_t *data, size_t size) {
    static const char *const names[] = { "textures/outside/castle_grounds_textures.0BC00.ia16", "textures/grass/wf_textures.0B000.ia16",
                                         "textures/generic/bob_textures.0B000.ia16", "levels/ssl/1.ia16", "levels/ccm/9.ia16" };
    return which_of(data, size, names, 5) >= 0;
}

/* What replaces a texture */

struct HdMaterial *hd_textures_material(const uint8_t *data, size_t size, bool overgrown) {
    char name[256];
    size_t i;

    select_pack();
    if (sNumMaterials == 0) {
        return NULL;
    }
    const struct ModelTexture *model = hd_models_texture(data);
    if (model != NULL) {
        snprintf(name, sizeof(name), "modelos/%.*s", model->name_length, model->name);
        return overgrown ? NULL : find_material(name);
    }
    if (!find_names(data, size, &i)) {
        return NULL;
    }
    for (const uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        snprintf(name, sizeof(name), "%s%s", gTextureNames[i].name, overgrown ? "#relva" : "");
        struct HdMaterial *m = find_material(name);
        if (m != NULL) {
            return m;
        }
    }
    return NULL;
}

struct HdMaterial *hd_textures_photo(const char *name) {
    char key[256], path[MAX_PATH_SIZE];

    select_pack();
    if (sPackRoot[0] == '\0') {
        return NULL;
    }
    snprintf(key, sizeof(key), "photo:%s", name);
    struct HdMaterial *m = find_material(key);
    if (m == NULL) {
        snprintf(path, sizeof(path), "%s/materiais/%s.jpg", sPackRoot, name);
        m = new_material(key);
        if (file_exists(path)) {
            m->colors[0] = file_image("%s/materiais/%s.jpg", sPackRoot, name);
            m->reliefs[0] = file_image("%s/materiais/%s_relevo.png", sPackRoot, name);
        }
    }
    return m->colors[0] != NULL ? m : NULL;
}

static bool existing_file(const char *base, char *path) {
    snprintf(path, MAX_PATH_SIZE, "%s/%s.png", sPackRoot, base);
    if (!file_exists(path)) {
        snprintf(path, MAX_PATH_SIZE, "%s/%s.jpg", sPackRoot, base);
    }
    return file_exists(path);
}

struct HdImage *hd_textures_find(const uint8_t *data, size_t size) {
    const struct ModelTexture *model = hd_models_texture(data);
    char path[MAX_PATH_SIZE], base[256], sky[32];
    size_t i;

    if (model != NULL) {
        snprintf(path, sizeof(path), "model %p", (const void *) model);
        return get_image(path, model->file, model->size, -1);
    }
    select_pack();
    if (sPackRoot[0] == '\0' || !find_names(data, size, &i)) {
        return NULL;
    }
    for (const uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        int tile, index;
        if (sscanf(gTextureNames[i].name, "sky:%31[^.].%d.%d", sky, &tile, &index) == 3) {
            // As separate tiles, or a whole image
            snprintf(base, sizeof(base), "textures/skybox_tiles/%s.%d.rgba16", sky, index);
            if (existing_file(base, path)) {
                return get_image(path, NULL, 0, -1);
            }
            snprintf(base, sizeof(base), "textures/skyboxes/%s", sky);
            if (existing_file(base, path)) {
                return get_image(path, NULL, 0, tile);
            }
        } else if (existing_file(gTextureNames[i].name, path)) {
            return get_image(path, NULL, 0, -1);
        }
    }
    return NULL;
}

#endif
