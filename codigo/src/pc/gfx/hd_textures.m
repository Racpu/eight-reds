#if defined(__APPLE__) && defined(ENABLE_METAL)

#import <Accelerate/Accelerate.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <objc/runtime.h>

#include "../graphics_options.h"
#include "../hd_models.h"
#include "hd_textures.h"
#include "texture_names.h"
#include "../ground.h"

#define PACKS_FOLDER @"texturas"
#define CACHE_BYTES (1536ull * 1024 * 1024)

static id<MTLDevice> sDevice;
static id<MTLCommandQueue> sQueue;
static NSMutableArray<NSString *> *sPackFolders; // [0] is the original textures
static char (*sPackNames)[TEXTURE_PACK_NAME_SIZE];

static NSString *sPackRoot; // Of the pack in use
static char sPackInUse[TEXTURE_PACK_NAME_SIZE];
static NSCache<NSString *, id<MTLTexture>> *sCache; // By path
static NSMutableDictionary<NSString *, NSMutableArray *> *sWaiting; // Completions by path, while loading
static NSMutableArray *sFinished; // [path, texture] pairs. Shared with the loading threads.
static dispatch_queue_t sLoadQueue;

static void find_packs(void) {
    NSFileManager *fm = NSFileManager.defaultManager;

    [fm createDirectoryAtPath:PACKS_FOLDER withIntermediateDirectories:YES attributes:nil error:nil];
    sPackFolders = [NSMutableArray arrayWithObject:@""];
    for (NSString *name in [[fm contentsOfDirectoryAtPath:PACKS_FOLDER error:nil] sortedArrayUsingSelector:@selector(localizedStandardCompare:)]) {
        BOOL is_dir = NO;
        if (![name hasPrefix:@"."] && [fm fileExistsAtPath:[PACKS_FOLDER stringByAppendingPathComponent:name] isDirectory:&is_dir] && is_dir) {
            [sPackFolders addObject:name];
        }
    }
    sPackNames = calloc(sPackFolders.count, sizeof(*sPackNames));
    strcpy(sPackNames[0], "original");
    for (NSUInteger i = 1; i < sPackFolders.count; i++) {
        // The config file can't hold spaces
        NSString *name = [sPackFolders[i] stringByReplacingOccurrencesOfString:@" " withString:@"_"];
        strlcpy(sPackNames[i], name.UTF8String, TEXTURE_PACK_NAME_SIZE);
    }
}

int texture_packs_count(void) {
    return (int) sPackFolders.count;
}

const char *texture_packs_name(int index) {
    return sPackNames[index];
}

void hd_textures_init(id<MTLDevice> device, id<MTLCommandQueue> queue) {
    sDevice = device;
    sQueue = queue;
    sCache = [NSCache new];
    sCache.totalCostLimit = CACHE_BYTES;
    sWaiting = [NSMutableDictionary dictionary];
    sFinished = [NSMutableArray array];
    dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_CONCURRENT, QOS_CLASS_USER_INITIATED, 0);
    sLoadQueue = dispatch_queue_create("hd textures", attr);
    find_packs();
}

@implementation HdMaterial
- (BOOL)ready {
    int count = mode == 2 ? 2 : 1;
    for (int i = 0; i < count; i++) {
        if (colors[i] == nil || reliefs[i] == nil) {
            return NO;
        }
    }
    return YES;
}
@end

static NSMutableDictionary<NSString *, HdMaterial *> *sMaterials; // By name of the texture
static NSMutableArray<NSString *> *sPhotos; // Paths without extension

// The format is described in tools/make_texture_pack.m
static void load_materials(void) {
    struct HdMaterialPart parts[64];

    sMaterials = [NSMutableDictionary dictionary];
    sPhotos = [NSMutableArray array];
    NSString *text = [NSString stringWithContentsOfFile:[sPackRoot stringByAppendingPathComponent:@"materiais.txt"]
                                               encoding:NSUTF8StringEncoding error:nil];
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        char name[128], kind[32];
        struct HdMaterialPart p = { 0 };

        if (sscanf(line.UTF8String, "photo %127s %31s %f %f %f %f", name, kind, &p.size, &p.depth, &p.round, &p.gloss) >= 4) {
            if (sPhotos.count < 64 && strstr(name, "..") == NULL) {
                p.mapping = strcmp(kind, "natural") == 0 ? 2 : strcmp(kind, "masonry") == 0 ? 1 : 0;
                p.size = fmaxf(p.size, 1.0f);
                parts[sPhotos.count] = p;
                [sPhotos addObject:[[sPackRoot stringByAppendingPathComponent:@"materiais"] stringByAppendingPathComponent:@(name)]];
            }
            continue;
        }

        HdMaterial *m = [HdMaterial new];
        float depth, metal = 0.0f, rust = 0.0f;
        int cool = 0;
        if (sscanf(line.UTF8String, "%127s %31s %f %f %f %d", name, kind, &depth, &metal, &rust, &cool) >= 3 && (strcmp(kind, "own") == 0 || strcmp(kind, "cutout") == 0)) {
            if (strstr(name, "..") == NULL) {
                NSString *base = [sPackRoot stringByAppendingPathComponent:@(name)];
                NSString *flat = [@(name) stringByReplacingOccurrencesOfString:@"/" withString:@"_"];
                NSString *relief = [[sPackRoot stringByAppendingPathComponent:@"materiais"] stringByAppendingPathComponent:flat];
                m->mode = strcmp(kind, "own") == 0 ? 3 : 4;
                m->repeat[0] = m->repeat[1] = 1;
                m->metal = metal, m->rust = rust, m->cool = cool != 0;
                m->parts[0] = m->parts[1] = (struct HdMaterialPart) { .size = 1, .depth = depth, .tint = { 1, 1, 1 } };
                objc_setAssociatedObject(m, "photos", @[ base, relief ], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
                sMaterials[@(name)] = m;
            }
            continue;
        }

        int photo[2] = { 0, 0 };
        float t[2][3] = { { 0 } };
        int fields = sscanf(line.UTF8String, "%127s %31s %f %f %d %f %f %f %d %f %f %f", name, kind, &m->repeat[0], &m->repeat[1],
                            &photo[0], &t[0][0], &t[0][1], &t[0][2], &photo[1], &t[1][0], &t[1][1], &t[1][2]);
        m->mode = strcmp(kind, "grass") == 0 ? 2 : strcmp(kind, "detail") == 0 ? 1 : 0;
        if (fields != (m->mode == 2 ? 12 : 8)) {
            continue;
        }
        bool valid = true;
        for (int i = 0; i < 2; i++) {
            if (photo[i] < 0 || photo[i] >= (int) sPhotos.count) {
                valid = false;
                break;
            }
            m->parts[i] = parts[photo[i]];
            memcpy(m->parts[i].tint, t[i], sizeof(t[i]));
        }
        if (valid) {
            objc_setAssociatedObject(m, "photos", @[ sPhotos[photo[0]], sPhotos[photo[1]] ], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            sMaterials[@(name)] = m;
        }
    }
}

static void select_pack(void) {
    if (strcmp(sPackInUse, configTexturePack) == 0) {
        return;
    }
    strlcpy(sPackInUse, configTexturePack, sizeof(sPackInUse));
    [sCache removeAllObjects];
    sPackRoot = nil;
    for (NSUInteger i = 1; i < sPackFolders.count; i++) {
        if (strcmp(sPackNames[i], sPackInUse) == 0) {
            NSString *root = [PACKS_FOLDER stringByAppendingPathComponent:sPackFolders[i]];
            NSString *gfx = [root stringByAppendingPathComponent:@"gfx"];
            sPackRoot = [NSFileManager.defaultManager fileExistsAtPath:gfx] ? gfx : root;
        }
    }
    load_materials();
}

static id<MTLTexture> make_texture(const uint8_t *pixels, size_t width, size_t height, bool mipmaps) {
    MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                    width:width
                                                                                   height:height
                                                                                mipmapped:mipmaps];
    desc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> texture = [sDevice newTextureWithDescriptor:desc];
    [texture replaceRegion:MTLRegionMake2D(0, 0, width, height) mipmapLevel:0 withBytes:pixels bytesPerRow:4 * width];

    // In the GPU's own compressed layout, which is lossless and takes much less memory traffic
    desc.storageMode = MTLStorageModePrivate;
    id<MTLTexture> compact = [sDevice newTextureWithDescriptor:desc];
    id<MTLCommandBuffer> commands = [sQueue commandBuffer];
    id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
    if (texture.mipmapLevelCount > 1) {
        [blit generateMipmapsForTexture:texture];
    }
    [blit copyFromTexture:texture toTexture:compact];
    [blit optimizeContentsForGPUAccess:compact];
    [blit endEncoding];
    [commands commit];
    [commands waitUntilCompleted];
    return compact;
}

// The four channels of a relief are not a color and its transparency, so they must not be converted
static id<MTLTexture> load_relief(CGImageRef image) {
    size_t width = CGImageGetWidth(image), height = CGImageGetHeight(image), stride = CGImageGetBytesPerRow(image);
    CGImageAlphaInfo alpha = CGImageGetAlphaInfo(image);
    id<MTLTexture> texture = nil;

    if (CGImageGetBitsPerPixel(image) == 32 && CGImageGetBitsPerComponent(image) == 8 && alpha == kCGImageAlphaLast
        && width > 0 && height > 0 && width <= 8192 && height <= 8192) {
        NSData *data = CFBridgingRelease(CGDataProviderCopyData(CGImageGetDataProvider(image)));
        if (data.length >= stride * (height - 1) + 4 * width) {
            uint8_t *pixels = malloc(4 * width * height);
            for (size_t y = 0; y < height; y++) {
                memcpy(pixels + 4 * width * y, (const uint8_t *) data.bytes + stride * y, 4 * width);
            }
            texture = make_texture(pixels, width, height, true);
            free(pixels);
        }
    }
    return texture;
}

// From a file, or from data if given
static id<MTLTexture> load_texture(NSString *path, NSData *data, int sky_tile) {
    if (data == nil) {
        data = [NSData dataWithContentsOfFile:path];
    }
    CGImageSourceRef source = data != nil ? CGImageSourceCreateWithData((__bridge CFDataRef) data, NULL) : NULL;
    CGImageRef image = source != NULL ? CGImageSourceCreateImageAtIndex(source, 0, NULL) : NULL;
    if (source != NULL) {
        CFRelease(source);
    }
    if (image == NULL) {
        fprintf(stderr, "Could not read texture %s\n", path.UTF8String);
        return nil;
    }
    if ([path hasSuffix:@"_relevo.png"]) {
        id<MTLTexture> relief = load_relief(image);
        CGImageRelease(image);
        return relief;
    }

    CGFloat full_width = CGImageGetWidth(image), full_height = CGImageGetHeight(image);
    size_t width = full_width, height = full_height;
    CGRect rect = CGRectMake(0, 0, full_width, full_height);
    if (sky_tile >= 0) {
        // The original is 248x248 with 32x32 tiles, each sharing its last row and column with the next
        width = lround(full_width * 32 / 248);
        height = lround(full_height * 32 / 248);
        CGFloat x = full_width * (sky_tile % 8) * 31 / 248, y = full_height * (sky_tile / 8) * 31 / 248;
        rect.origin = CGPointMake(-x, y + height - full_height); // Counted from the bottom
    }
    if (width == 0 || height == 0 || width > 8192 || height > 8192) {
        CGImageRelease(image);
        return nil;
    }

    uint8_t *pixels = calloc(height, 4 * width);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(pixels, width, height, 8, 4 * width, space,
                                                 (uint32_t) kCGImageAlphaPremultipliedLast | (uint32_t) kCGBitmapByteOrder32Big);
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    if (sky_tile >= 0) {
        // The column after the last one is the first again
        for (int i = 0; i < 2; i++) {
            CGContextDrawImage(context, CGRectOffset(rect, i * full_width, 0), image);
        }
    } else {
        CGContextDrawImage(context, rect, image);
    }
    CGContextRelease(context);
    CGColorSpaceRelease(space);
    CGImageRelease(image);
    vImage_Buffer buffer = { pixels, height, width, 4 * width };
    vImageUnpremultiplyData_RGBA8888(&buffer, &buffer, kvImageNoFlags);

    // Give transparent pixels the average color, or cut out shapes get dark edges when filtered
    uint64_t sum[4] = { 0 };
    for (size_t i = 0; i < width * height; i++) {
        const uint8_t *p = &pixels[4 * i];
        for (int c = 0; c < 3; c++) {
            sum[c] += p[c] * p[3];
        }
        sum[3] += p[3];
    }
    for (size_t i = 0; sum[3] > 0 && sum[3] < 255 * width * height && i < width * height; i++) {
        uint8_t *p = &pixels[4 * i];
        for (int c = 0; c < 3 && p[3] == 0; c++) {
            p[c] = sum[c] / sum[3];
        }
    }

    id<MTLTexture> texture = make_texture(pixels, width, height, sky_tile < 0);
    free(pixels);
    return texture;
}

static NSString *existing_file(NSString *base) {
    for (NSString *extension in @[ @"png", @"jpg" ]) {
        NSString *path = [[sPackRoot stringByAppendingPathComponent:base] stringByAppendingPathExtension:extension];
        if ([NSFileManager.defaultManager fileExistsAtPath:path]) {
            return path;
        }
    }
    return nil;
}

// Returns the file that replaces a texture. sky_tile is set when only that tile of it is meant.
static NSString *find_file(const char *name, int *sky_tile) {
    char sky[32];
    int tile, index;

    *sky_tile = -1;
    if (sscanf(name, "sky:%31[^.].%d.%d", sky, &tile, &index) == 3) {
        // As separate tiles, or a whole image
        NSString *path = existing_file([NSString stringWithFormat:@"textures/skybox_tiles/%s.%d.rgba16", sky, index]);
        if (path == nil) {
            path = existing_file([NSString stringWithFormat:@"textures/skyboxes/%s", sky]);
            *sky_tile = tile;
        }
        return path;
    }
    return existing_file(@(name));
}

// Finds the first entry with this hash
static bool has_name(uint64_t hash, size_t *index) {
    size_t lo = 0, hi = gTextureNamesCount;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (gTextureNames[mid].hash < hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    *index = lo;
    return lo < gTextureNamesCount && gTextureNames[lo].hash == hash;
}

static void request_texture(NSString *key, NSString *path, NSData *data, int sky_tile, void (^completion)(id<MTLTexture>)) {
    id<MTLTexture> cached = [sCache objectForKey:key];
    if (cached != nil) {
        completion(cached);
        return;
    }
    NSMutableArray *waiting = sWaiting[key];
    if (waiting != nil) {
        [waiting addObject:completion];
        return;
    }
    sWaiting[key] = [NSMutableArray arrayWithObject:completion];
    dispatch_async(sLoadQueue, ^{
        @autoreleasepool {
            id<MTLTexture> texture = load_texture(path, data, sky_tile);
            @synchronized(sFinished) {
                [sFinished addObject:@[ key, texture != nil ? texture : (id) NSNull.null ]];
            }
        }
    });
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

const char *hd_textures_name(const uint8_t *data, size_t size, int i) {
    size_t first;
    if (!find_names(data, size, &first) || first + i >= gTextureNamesCount || gTextureNames[first + i].hash != gTextureNames[first].hash) {
        return NULL;
    }
    return gTextureNames[first + i].name;
}

int hd_textures_water(const uint8_t *data, size_t size) {
    static const char *const names[] = {
        "textures/segment2/segment2.11C58.rgba16", "textures/segment2/segment2.12458.rgba16", "textures/segment2/segment2.12C58.rgba16",
    };
    size_t i;
    if (hd_models_texture(data) != NULL || !find_names(data, size, &i)) {
        return 0;
    }
    for (uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        for (int k = 0; k < 3; k++) {
            if (strcmp(gTextureNames[i].name, names[k]) == 0) {
                return k + 1;
            }
        }
    }
    return 0;
}

bool hd_textures_railing(const uint8_t *data, size_t size) {
    size_t i;
    if (hd_models_texture(data) != NULL || !find_names(data, size, &i)) {
        return false;
    }
    for (uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        if (strcmp(gTextureNames[i].name, "textures/inside/inside_castle_textures.08800.rgba16") == 0) {
            return true;
        }
    }
    return false;
}

bool hd_textures_bars(const uint8_t *data, size_t size) {
    static const char *const names[] = {
        "actors/haunted_cage/bbh_cage_bars.rgba16", "levels/bbh/2.rgba16", "levels/bitfs/0.rgba16", "levels/bob/0.rgba16", "levels/castle_grounds/0.rgba16",
        "levels/ddd/1.rgba16", "levels/jrb/0.rgba16", "levels/ssl/4.rgba16", "levels/vcutm/0.rgba16", "textures/cave/hmc_textures.01000.rgba16",
        "textures/fire/lll_textures.00000.rgba16", "textures/fire/lll_textures.00800.rgba16", "textures/generic/bob_textures.00000.rgba16",
        "textures/generic/bob_textures.08800.rgba16", "textures/grass/wf_textures.00000.rgba16", "textures/machine/ttc_textures.00000.rgba16",
        "textures/outside/castle_grounds_textures.05800.rgba16", "textures/sky/rr_textures.03800.rgba16", "textures/spooky/bbh_textures.00000.rgba16",
        "textures/spooky/bbh_textures.08000.rgba16",
    };
    size_t i;
    if (hd_models_texture(data) != NULL || !find_names(data, size, &i)) {
        return false;
    }
    for (uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); k++) {
            if (strcmp(gTextureNames[i].name, names[k]) == 0) {
                return true;
            }
        }
    }
    return false;
}

bool hd_textures_tree_shadow(const uint8_t *data, size_t size) {
    static const char *const names[] = { "textures/outside/castle_grounds_textures.0BC00.ia16", "textures/grass/wf_textures.0B000.ia16",
                                         "textures/generic/bob_textures.0B000.ia16", "levels/ssl/1.ia16", "levels/ccm/9.ia16" };
    size_t i;
    if (hd_models_texture(data) != NULL || !find_names(data, size, &i)) {
        return false;
    }
    for (uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        for (int k = 0; k < 5; k++) {
            if (strcmp(gTextureNames[i].name, names[k]) == 0) {
                return true;
            }
        }
    }
    return false;
}

// What a texture of a replacement model is called in a texture pack
static NSString *model_name(const struct ModelTexture *model) {
    NSString *name = [[NSString alloc] initWithBytes:model->name length:model->name_length encoding:NSASCIIStringEncoding];
    return [@"modelos/" stringByAppendingString:name != nil ? name : @""];
}

int hd_textures_lawn(const uint8_t *data, size_t size) {
    static const char *const names[] = {
        "textures/outside/castle_grounds_textures.03800.rgba16", "textures/outside/castle_grounds_textures.04000.rgba16",
        "textures/generic/bob_textures.05800.rgba16", "textures/grass/wf_textures.05800.rgba16",
        "textures/grass/wf_textures.02000.rgba16", "levels/bob/2.rgba16", // Flowers
        "textures/grass/wf_textures.02800.rgba16", "levels/bob/3.rgba16", // The sides of the flower beds
    };
    size_t i;
    if (hd_models_texture(data) != NULL || !find_names(data, size, &i)) {
        return 0;
    }
    for (uint64_t hash = gTextureNames[i].hash; i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
        for (int k = 0; k < 8; k++) {
            if (strcmp(gTextureNames[i].name, names[k]) == 0) {
                return k < 4 ? 1 : k < 6 ? 2 : 3;
            }
        }
    }
    return 0;
}

HdMaterial *hd_textures_material(const uint8_t *data, size_t size, bool overgrown) {
    size_t i;

    select_pack();
    if (sMaterials.count == 0) {
        return nil;
    }
    HdMaterial *m = nil;
    const struct ModelTexture *model = hd_models_texture(data);
    if (model != NULL) {
        m = overgrown ? nil : sMaterials[model_name(model)];
    } else if (find_names(data, size, &i)) {
        uint64_t hash = gTextureNames[i].hash;
        for (; m == nil && i < gTextureNamesCount && gTextureNames[i].hash == hash; i++) {
            m = sMaterials[[@(gTextureNames[i].name) stringByAppendingString:overgrown ? @"#relva" : @""]];
        }
    }
    if (m != nil && !m.ready) {
        NSArray<NSString *> *photos = objc_getAssociatedObject(m, "photos");
        if (m->mode >= 3) {
            // With the key that hd_textures_find uses, so that it's loaded only once
            NSString *color = [photos[0] stringByAppendingString:@".png"], *relief = [photos[1] stringByAppendingString:@"_relevo.png"];
            request_texture([color stringByAppendingString:@"#-1"], color, nil, -1, ^(id<MTLTexture> t) { m->colors[0] = t; });
            request_texture(relief, relief, nil, -1, ^(id<MTLTexture> t) { m->reliefs[0] = t; });
            return m;
        }
        for (int part = 0; part < (m->mode == 2 ? 2 : 1); part++) {
            NSString *color = [photos[part] stringByAppendingString:@".jpg"], *relief = [photos[part] stringByAppendingString:@"_relevo.png"];
            request_texture(color, color, nil, -1, ^(id<MTLTexture> t) { m->colors[part] = t; });
            request_texture(relief, relief, nil, -1, ^(id<MTLTexture> t) { m->reliefs[part] = t; });
        }
    }
    return m;
}

HdMaterial *hd_textures_photo(const char *name) {
    select_pack();
    if (sPackRoot == nil) {
        return nil;
    }
    NSString *key = [@"photo:" stringByAppendingString:@(name)];
    HdMaterial *m = sMaterials[key];
    if (m == nil) {
        NSString *base = [[sPackRoot stringByAppendingPathComponent:@"materiais"] stringByAppendingPathComponent:@(name)];
        m = sMaterials[key] = [HdMaterial new];
        NSString *color = [base stringByAppendingString:@".jpg"], *relief = [base stringByAppendingString:@"_relevo.png"];
        if ([NSFileManager.defaultManager fileExistsAtPath:color] && [NSFileManager.defaultManager fileExistsAtPath:relief]) {
            request_texture(color, color, nil, -1, ^(id<MTLTexture> t) { m->colors[0] = t; });
            request_texture(relief, relief, nil, -1, ^(id<MTLTexture> t) { m->reliefs[0] = t; });
        }
    }
    return m;
}

void hd_textures_find(const uint8_t *data, size_t size, void (^completion)(id<MTLTexture>)) {
    const struct ModelTexture *model = hd_models_texture(data);
    if (model != NULL) {
        NSString *key = [NSString stringWithFormat:@"model %p", model];
        NSData *file = [NSData dataWithBytesNoCopy:(void *) model->file length:model->size freeWhenDone:NO];
        request_texture(key, key, file, -1, completion);
        return;
    }
    select_pack();
    if (sPackRoot == nil) {
        return;
    }

    size_t lo;
    if (!find_names(data, size, &lo)) {
        return;
    }
    uint64_t hash = gTextureNames[lo].hash;

    // Some textures are in the game more than once, under different names
    NSString *path = nil;
    int sky_tile = -1;
    for (; path == nil && lo < gTextureNamesCount && gTextureNames[lo].hash == hash; lo++) {
        path = find_file(gTextureNames[lo].name, &sky_tile);
    }
    if (path == nil) {
        return;
    }

    NSString *key = [NSString stringWithFormat:@"%@#%d", path, sky_tile];
    request_texture(key, path, nil, sky_tile, completion);
}

void hd_textures_poll(void) {
    NSArray *finished;

    @synchronized(sFinished) {
        if (sFinished.count == 0) {
            return;
        }
        finished = [sFinished copy];
        [sFinished removeAllObjects];
    }
    for (NSArray *pair in finished) {
        NSArray *waiting = sWaiting[pair[0]];
        [sWaiting removeObjectForKey:pair[0]];
        if (pair[1] != NSNull.null) {
            id<MTLTexture> texture = pair[1];
            // 4 bytes per pixel and a third more for the mipmaps
            [sCache setObject:texture forKey:pair[0] cost:texture.width * texture.height * 16 / 3];
            for (void (^completion)(id<MTLTexture>) in waiting) {
                completion(texture);
            }
        }
    }
}

#endif
