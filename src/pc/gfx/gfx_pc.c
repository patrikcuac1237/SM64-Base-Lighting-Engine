#include "config/config_world.h"
#define F3DEX_GBI_2 1
#include <stdint.h>
#include <stdio.h>
#include <windows.h>
static volatile uint32_t g_last_op = 0, g_last_w0 = 0;
static volatile uintptr_t g_last_w1 = 0;
static LONG WINAPI crash_handler(EXCEPTION_POINTERS *ep) {
    FILE *f = fopen("C:/Users/Public/Desktop/SM64-Lost-Adventure-PC/crash.txt", "w");
    if (f) {
        fprintf(f, "[CRASH] code=0x%08lX addr=%p last_op=0x%02X w0=0x%08X w1=0x%llX\n",
                ep->ExceptionRecord->ExceptionCode,
                ep->ExceptionRecord->ExceptionAddress,
                g_last_op, g_last_w0, (unsigned long long)g_last_w1);
        fflush(f);
        fclose(f);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
#include <stdio.h>
#include <stdint.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <assert.h>

#ifdef EXTERNAL_DATA
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
#endif

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif
#include <PR/gbi.h>
#ifndef F3DEX_GBI_2
#define F3DEX_GBI_2 1
#endif

#include "config.h"

#include "gfx_pc.h"
#include "gfx_cc.h"
#include "gfx_window_manager_api.h"
#include "gfx_rendering_api.h"
#include "gfx_screen_config.h"

#include "../platform.h"
#include "../configfile.h"
#include "../fs/fs.h"

#define SUPPORT_CHECK(x) assert(x)

// SCALE_M_N: upscale/downscale M-bit integer to N-bit
#define SCALE_5_8(VAL_) (((VAL_) * 0xFF) / 0x1F)
#define SCALE_8_5(VAL_) ((((VAL_) + 4) * 0x1F) / 0xFF)
#define SCALE_4_8(VAL_) ((VAL_) * 0x11)
#define SCALE_8_4(VAL_) ((VAL_) / 0x11)
#define SCALE_3_8(VAL_) ((VAL_) * 0x24)
#define SCALE_8_3(VAL_) ((VAL_) / 0x24)

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define HALF_SCREEN_WIDTH (SCREEN_WIDTH / 2)
#define HALF_SCREEN_HEIGHT (SCREEN_HEIGHT / 2)

#define RATIO_X (gfx_current_dimensions.width / (2.0f * HALF_SCREEN_WIDTH))
#define RATIO_Y (gfx_current_dimensions.height / (2.0f * HALF_SCREEN_HEIGHT))

#define MAX_BUFFERED 256
#define MAX_LIGHTS 12
#define MAX_VERTICES 64

#ifdef EXTERNAL_DATA
# define MAX_CACHED_TEXTURES 4096 // for preloading purposes
# define HASH_SHIFT 0
#else
# define MAX_CACHED_TEXTURES 512
# define HASH_SHIFT 5
#endif

#define HASHMAP_LEN (MAX_CACHED_TEXTURES * 2)
#define HASH_MASK (HASHMAP_LEN - 1)

struct RGBA {
    uint8_t r, g, b, a;
};

struct XYWidthHeight {
    uint16_t x, y, width, height;
};

struct LoadedVertex {
    float x, y, z, w;
    float u, v;
    struct RGBA color;
    uint8_t fog;
    uint8_t clip_rej;
};

struct TextureHashmapNode {
    struct TextureHashmapNode *next;
    
    const uint8_t *texture_addr;
    uint8_t fmt, siz;
    
    uint32_t texture_id;
    uint8_t cms, cmt, masks, maskt;
    bool linear_filter;
};
static struct {
    struct TextureHashmapNode *hashmap[HASHMAP_LEN];
    struct TextureHashmapNode pool[MAX_CACHED_TEXTURES];
    uint32_t pool_pos;
} gfx_texture_cache;

struct ColorCombiner {
    uint64_t cc_id;
    struct ShaderProgram *prg;
    uint8_t shader_input_mapping[2][4];
};

static struct ColorCombiner color_combiner_pool[64];
static uint8_t color_combiner_pool_size;

static struct RSP {
    float modelview_matrix_stack[11][4][4];
    uint8_t modelview_matrix_stack_size;
    
    float MP_matrix[4][4];
    float P_matrix[4][4];
    float proj_matrix_stack[11][4][4];
    uint8_t proj_matrix_stack_size;
    
    Light_t current_lights[MAX_LIGHTS + 1];
    int16_t cam_pos[3];
    LookAt_t lookat[2];
    bool point_lights_enabled;
    uint16_t ao_ambient, ao_directional, ao_point;
    int16_t attr_offset_s, attr_offset_t;
    int16_t fresnel_scale, fresnel_offset;
    float current_lights_coeffs[MAX_LIGHTS][3];
    float current_lookat_coeffs[2][3]; // lookat_x, lookat_y
    uint8_t current_num_lights; // includes ambient light
    bool lights_changed;
    
    uint32_t geometry_mode;
    int16_t fog_mul, fog_offset;
    
    struct {
        // U0.16
        uint16_t s, t;
    } texture_scaling_factor;
    
    struct LoadedVertex loaded_vertices[128];
} rsp;

static struct RDP {
    const uint8_t *palette;
    struct {
        const uint8_t *addr;
        uint8_t siz;
        uint8_t tile_number;
    } texture_to_load;
    struct {
        const uint8_t *addr;
        uint32_t size_bytes;
    } loaded_texture[2];
    struct {
        uint8_t fmt;
        uint8_t siz;
        uint8_t cms, cmt;
        uint16_t uls, ult, lrs, lrt; // U10.2
        uint32_t line_size_bytes;
        uint8_t masks, maskt;
} texture_tile;
    bool textures_changed[2];
    
    uint32_t other_mode_l, other_mode_h;
    uint64_t combine_mode;
    
    struct RGBA env_color, prim_color, fog_color, fill_color;
    struct XYWidthHeight viewport, scissor;
    bool viewport_or_scissor_changed;
    bool viewport_flip_y;
    void *z_buf_address;
    void *color_image_address;
} rdp;

static struct RenderingState {
    bool depth_test;
    bool depth_mask;
    bool decal_mode;
    bool alpha_blend;
    struct XYWidthHeight viewport, scissor;
    struct ShaderProgram *shader_program;
    struct TextureHashmapNode *textures[2];
} rendering_state;

struct GfxDimensions gfx_current_dimensions;

static bool dropped_frame;

static float buf_vbo[MAX_BUFFERED * (26 * 3)]; // 3 vertices in a triangle and 26 floats per vtx
static size_t buf_vbo_len;
static size_t buf_vbo_num_tris;

static struct GfxWindowManagerAPI *gfx_wapi;
static struct GfxRenderingAPI *gfx_rapi;

// 4x4 pink-black checkerboard texture to indicate missing textures
#define MISSING_W 4
#define MISSING_H 4
static const uint8_t missing_texture[MISSING_W * MISSING_H * 4] = {
    0xFF, 0x00, 0xFF, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,  0x00, 0x00, 0x00, 0xFF,  0x00, 0x00, 0x00, 0xFF,
    0xFF, 0x00, 0xFF, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,  0x00, 0x00, 0x00, 0xFF,  0x00, 0x00, 0x00, 0xFF,
    0x00, 0x00, 0x00, 0xFF,  0x00, 0x00, 0x00, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0xFF,  0x00, 0x00, 0x00, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,
};

#ifdef EXTERNAL_DATA
static inline size_t string_hash(const uint8_t *str) {
    size_t h = 0;
    for (const uint8_t *p = str; *p; p++)
        h = 31 * h + *p;
    return h;
}
#endif

static unsigned long get_time(void) {
    return 0;
}

static void gfx_flush(void) {
    if (buf_vbo_len > 0) {
        int num = buf_vbo_num_tris;
        unsigned long t0 = get_time();
        gfx_rapi->draw_triangles(buf_vbo, buf_vbo_len, buf_vbo_num_tris);
        buf_vbo_len = 0;
        buf_vbo_num_tris = 0;
        unsigned long t1 = get_time();
        /*if (t1 - t0 > 1000) {
            printf("f: %d %d\n", num, (int)(t1 - t0));
        }*/
    }
}

static struct ShaderProgram *gfx_lookup_or_create_shader_program(uint32_t shader_id) {
    struct ShaderProgram *prg = gfx_rapi->lookup_shader(shader_id);
    if (prg == NULL) {
        gfx_rapi->unload_shader(rendering_state.shader_program);
        prg = gfx_rapi->create_and_load_new_shader(shader_id);
        rendering_state.shader_program = prg;
    }
    return prg;
}

static void gfx_generate_cc(struct ColorCombiner *comb, uint64_t cc_id) {
    uint8_t c[2][4];
    uint32_t shader_id = (uint32_t)((cc_id >> 32) << 24);
    uint8_t shader_input_mapping[2][4] = {{0}};
    for (int i = 0; i < 4; i++) {
        c[0][i] = (cc_id >> (i * 4)) & 0xF;
        c[1][i] = (cc_id >> (16 + i * 4)) & 0xF;
    }
    for (int i = 0; i < 2; i++) {
        if (c[i][0] == c[i][1] || c[i][2] == CC_0) {
            c[i][0] = c[i][1] = c[i][2] = 0;
        }
        uint8_t input_number[16] = {0};
        uint8_t next_input_number = 1;
        for (int j = 0; j < 4; j++) {
            uint8_t val = 0;
            switch (c[i][j]) {
                case CC_0:
                    break;
                case CC_TEXEL0:
                    val = SHADER_TEXEL0;
                    break;
                case CC_TEXEL1:
                    val = SHADER_TEXEL1;
                    break;
                case CC_TEXEL0A:
                    val = SHADER_TEXEL0A;
                    break;
                case CC_PRIM:
                case CC_SHADE:
                case CC_ENV:
                case CC_LOD:
                case CC_1:
                case CC_SHADE_ALPHA:
                    if (input_number[c[i][j]] == 0) {
                        shader_input_mapping[i][next_input_number - 1] = c[i][j];
                        input_number[c[i][j]] = next_input_number++;
                    }
                    val = input_number[c[i][j]];
                    break;
            }
            shader_id |= val << (i * 12 + j * 3);
        }
    }
    if (shader_id & (1U << 30)) {
        shader_input_mapping[0][2] = CC_SHADE;
    }
    comb->cc_id = cc_id;
    comb->prg = gfx_lookup_or_create_shader_program(shader_id);
    memcpy(comb->shader_input_mapping, shader_input_mapping, sizeof(shader_input_mapping));
}

static struct ColorCombiner *gfx_lookup_or_create_color_combiner(uint64_t cc_id) {
    static struct ColorCombiner *prev_combiner;
    if (prev_combiner != NULL && prev_combiner->cc_id == cc_id) {
        return prev_combiner;
    }
    
    for (size_t i = 0; i < color_combiner_pool_size; i++) {
        if (color_combiner_pool[i].cc_id == cc_id) {
            return prev_combiner = &color_combiner_pool[i];
        }
    }
    gfx_flush();
    struct ColorCombiner *comb = &color_combiner_pool[color_combiner_pool_size++];
    gfx_generate_cc(comb, cc_id);
    return prev_combiner = comb;
}

static bool gfx_texture_cache_lookup(int tile, struct TextureHashmapNode **n, const uint8_t *orig_addr, uint32_t fmt, uint32_t siz) {
    #ifdef EXTERNAL_DATA // hash and compare the data (i.e. the texture name) itself
    size_t hash = string_hash(orig_addr);
    #define CMPADDR(x, y) (x && !sys_strcasecmp((const char *)x, (const char *)y))
    #else // hash and compare the address
    size_t hash = (uintptr_t)orig_addr;
    #define CMPADDR(x, y) x == y
    #endif

    hash = (hash >> HASH_SHIFT) & HASH_MASK;

    struct TextureHashmapNode **node = &gfx_texture_cache.hashmap[hash];
    while (*node != NULL && *node >= gfx_texture_cache.pool && *node < gfx_texture_cache.pool + gfx_texture_cache.pool_pos) {
        if (CMPADDR((*node)->texture_addr, orig_addr) && (*node)->fmt == fmt && (*node)->siz == siz) {
            gfx_rapi->select_texture(tile, (*node)->texture_id);
            *n = *node;
            return true;
        }
        node = &(*node)->next;
    }
    if (gfx_texture_cache.pool_pos == sizeof(gfx_texture_cache.pool) / sizeof(struct TextureHashmapNode)) {
        // Pool is full. We just invalidate everything and start over.
        gfx_texture_cache.pool_pos = 0;
        memset(gfx_texture_cache.hashmap, 0, sizeof(gfx_texture_cache.hashmap));
        node = &gfx_texture_cache.hashmap[hash];
        // puts("Clearing texture cache");
    }
    *node = &gfx_texture_cache.pool[gfx_texture_cache.pool_pos++];
    if ((*node)->texture_addr == NULL) {
        (*node)->texture_id = gfx_rapi->new_texture();
    }
    gfx_rapi->select_texture(tile, (*node)->texture_id);
    gfx_rapi->set_sampler_parameters(tile, false, 0, 0);
    (*node)->cms = 0;
    (*node)->cmt = 0;
    (*node)->linear_filter = false;
    (*node)->next = NULL;
    (*node)->texture_addr = orig_addr;
    (*node)->fmt = fmt;
    (*node)->siz = siz;
    *n = *node;
    return false;
    #undef CMPADDR
}

#ifndef EXTERNAL_DATA

static uint32_t s_loadtile_w = 0, s_loadtile_h = 0;
static bool s_double_texel0_shade = false;
static bool s_cycle2_mult_shade = false;
static bool s_texel_mult_sa_shade = false;
static bool s_mix_cycle2_shade = false;
static inline void resolve_tile_dimensions(uint32_t *width, uint32_t *height) {
    if (s_loadtile_w > 0 && s_loadtile_h > 0) {
        *width = s_loadtile_w;
        *height = s_loadtile_h;
        return;
    }
    uint32_t total = (*width) * (*height);
    if (total == 0) return;
    uint32_t mw = (rdp.texture_tile.masks > 0) ? (1U << rdp.texture_tile.masks) : 0;
    uint32_t mh = (rdp.texture_tile.maskt > 0) ? (1U << rdp.texture_tile.maskt) : 0;
    if (mw > 0 && mh > 0 && mw * mh == total) {
        *width = mw;
        *height = mh;
        return;
    }
    uint32_t tw = ((rdp.texture_tile.lrs - rdp.texture_tile.uls) >> 2) + 1;
    uint32_t th = ((rdp.texture_tile.lrt - rdp.texture_tile.ult) >> 2) + 1;
    if (tw > 0 && th > 0 && tw * th == total) {
        *width = tw;
        *height = th;
    } else if (total == 8192 && th >= 128) {
        *width = 64;
        *height = 128;
    }
}

static void import_texture_rgba32(int tile) {
    uint32_t width = rdp.texture_tile.line_size_bytes / 2;
    uint32_t height = (rdp.loaded_texture[tile].size_bytes / 2) / rdp.texture_tile.line_size_bytes;
    gfx_rapi->upload_texture(rdp.loaded_texture[tile].addr, width, height);
}

static void import_texture_rgba16(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes / 2; i++) {
        uint16_t col16 = (rdp.loaded_texture[tile].addr[2 * i] << 8) | rdp.loaded_texture[tile].addr[2 * i + 1];
        uint8_t a = col16 & 1;
        uint8_t r = col16 >> 11;
        uint8_t g = (col16 >> 6) & 0x1f;
        uint8_t b = (col16 >> 1) & 0x1f;
        rgba32_buf[4*i + 0] = SCALE_5_8(r);
        rgba32_buf[4*i + 1] = SCALE_5_8(g);
        rgba32_buf[4*i + 2] = SCALE_5_8(b);
        rgba32_buf[4*i + 3] = a ? 255 : 0;
    }
    
    uint32_t width = s_loadtile_w ? s_loadtile_w : (rdp.texture_tile.line_size_bytes / 2);
    uint32_t height = s_loadtile_h ? s_loadtile_h : (rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes);
    resolve_tile_dimensions(&width, &height);
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_ia4(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes * 2; i++) {
        uint8_t byte = rdp.loaded_texture[tile].addr[i / 2];
        uint8_t part = (byte >> (4 - (i % 2) * 4)) & 0xf;
        uint8_t intensity = part >> 1;
        uint8_t alpha = part & 1;
        uint8_t r = intensity;
        uint8_t g = intensity;
        uint8_t b = intensity;
        rgba32_buf[4*i + 0] = SCALE_3_8(r);
        rgba32_buf[4*i + 1] = SCALE_3_8(g);
        rgba32_buf[4*i + 2] = SCALE_3_8(b);
        rgba32_buf[4*i + 3] = alpha ? 255 : 0;
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes * 2;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    resolve_tile_dimensions(&width, &height);
    resolve_tile_dimensions(&width, &height);
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_ia8(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes; i++) {
        uint8_t intensity = rdp.loaded_texture[tile].addr[i] >> 4;
        uint8_t alpha = rdp.loaded_texture[tile].addr[i] & 0xf;
        uint8_t r = intensity;
        uint8_t g = intensity;
        uint8_t b = intensity;
        rgba32_buf[4*i + 0] = SCALE_4_8(r);
        rgba32_buf[4*i + 1] = SCALE_4_8(g);
        rgba32_buf[4*i + 2] = SCALE_4_8(b);
        rgba32_buf[4*i + 3] = SCALE_4_8(alpha);
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    resolve_tile_dimensions(&width, &height);
    resolve_tile_dimensions(&width, &height);
    uint32_t tw = ((rdp.texture_tile.lrs - rdp.texture_tile.uls) >> 2) + 1;
    uint32_t th = ((rdp.texture_tile.lrt - rdp.texture_tile.ult) >> 2) + 1;
    if (tw > 0 && th > 0 && tw * th == width * height) {
        width = tw;
        height = th;
    }
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_ia16(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes / 2; i++) {
        uint8_t intensity = rdp.loaded_texture[tile].addr[2 * i];
        uint8_t alpha = rdp.loaded_texture[tile].addr[2 * i + 1];
        uint8_t r = intensity;
        uint8_t g = intensity;
        uint8_t b = intensity;
        rgba32_buf[4*i + 0] = r;
        rgba32_buf[4*i + 1] = g;
        rgba32_buf[4*i + 2] = b;
        rgba32_buf[4*i + 3] = alpha;
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes / 2;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_i4(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes * 2; i++) {
        uint8_t byte = rdp.loaded_texture[tile].addr[i / 2];
        uint8_t intensity = (byte >> (4 - (i % 2) * 4)) & 0xf;
        rgba32_buf[4*i + 0] = SCALE_4_8(intensity);
        rgba32_buf[4*i + 1] = SCALE_4_8(intensity);
        rgba32_buf[4*i + 2] = SCALE_4_8(intensity);
        rgba32_buf[4*i + 3] = 255;
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes * 2;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_i8(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];

    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes; i++) {
        uint8_t intensity = rdp.loaded_texture[tile].addr[i];
        rgba32_buf[4*i + 0] = intensity;
        rgba32_buf[4*i + 1] = intensity;
        rgba32_buf[4*i + 2] = intensity;
        rgba32_buf[4*i + 3] = 255;
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_ci4(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes * 2; i++) {
        uint8_t byte = rdp.loaded_texture[tile].addr[i / 2];
        uint8_t idx = (byte >> (4 - (i % 2) * 4)) & 0xf;
        uint16_t col16 = (rdp.palette[idx * 2] << 8) | rdp.palette[idx * 2 + 1]; // Big endian load
        uint8_t a = col16 & 1;
        uint8_t r = col16 >> 11;
        uint8_t g = (col16 >> 6) & 0x1f;
        uint8_t b = (col16 >> 1) & 0x1f;
        rgba32_buf[4*i + 0] = SCALE_5_8(r);
        rgba32_buf[4*i + 1] = SCALE_5_8(g);
        rgba32_buf[4*i + 2] = SCALE_5_8(b);
        rgba32_buf[4*i + 3] = a ? 255 : 0;
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes * 2;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

static void import_texture_ci8(int tile) {
    static uint8_t rgba32_buf[256 * 256 * 4];
    {
        static int ci8_cnt = 0;
        if (ci8_cnt++ < 8) {
            FILE *fc = fopen("ci8_dbg.txt", "a");
            if (fc) {
                const uint8_t *p = rdp.palette;
                fprintf(fc, "CI8 tile=%d addr=%p pal=%p p0..7=%02X%02X %02X%02X %02X%02X %02X%02X idx0=%u\n",
                    tile, rdp.loaded_texture[tile].addr, p,
                    p ? p[0] : 0, p ? p[1] : 0, p ? p[2] : 0, p ? p[3] : 0,
                    p ? p[4] : 0, p ? p[5] : 0, p ? p[6] : 0, p ? p[7] : 0,
                    rdp.loaded_texture[tile].addr ? rdp.loaded_texture[tile].addr[0] : 0);
                fclose(fc);
            }
        }
    }
    
    for (uint32_t i = 0; i < rdp.loaded_texture[tile].size_bytes; i++) {
        uint8_t idx = rdp.loaded_texture[tile].addr[i];
        uint16_t col16 = (rdp.palette[idx * 2] << 8) | rdp.palette[idx * 2 + 1]; // Big endian load
        uint8_t a = col16 & 1;
        uint8_t r = col16 >> 11;
        uint8_t g = (col16 >> 6) & 0x1f;
        uint8_t b = (col16 >> 1) & 0x1f;
        rgba32_buf[4*i + 0] = SCALE_5_8(r);
        rgba32_buf[4*i + 1] = SCALE_5_8(g);
        rgba32_buf[4*i + 2] = SCALE_5_8(b);
        rgba32_buf[4*i + 3] = a ? 255 : 0;
    }
    
    uint32_t width = rdp.texture_tile.line_size_bytes;
    uint32_t height = rdp.loaded_texture[tile].size_bytes / rdp.texture_tile.line_size_bytes;
    
    gfx_rapi->upload_texture(rgba32_buf, width, height);
}

#else // EXTERNAL_DATA

static inline void load_texture(const char *fullpath) {
    int w, h;
    u64 imgsize = 0;

    u8 *imgdata = fs_load_file(fullpath, (uint64_t *)&imgsize);
    if (imgdata) {
        // TODO: implement stbi_callbacks or some shit instead of loading the whole texture
        u8 *data = stbi_load_from_memory(imgdata, imgsize, &w, &h, NULL, 4);
        free(imgdata);
        if (data) {
            gfx_rapi->upload_texture(data, w, h);
            stbi_image_free(data); // don't need this anymore
            return;
        }
    }

    fprintf(stderr, "could not load texture: `%s`\n", fullpath);
    // replace with missing texture
    gfx_rapi->upload_texture(missing_texture, MISSING_W, MISSING_H);
}


// this is taken straight from n64graphics
static bool texname_to_texformat(const char *name, u8 *fmt, u8 *siz) {
    static const struct {
        const char *name;
        const u8 format;
        const u8 size;
    } fmt_table[] = {
        { "rgba16", G_IM_FMT_RGBA, G_IM_SIZ_16b },
        { "rgba32", G_IM_FMT_RGBA, G_IM_SIZ_32b },
        { "ia1",    G_IM_FMT_IA,   G_IM_SIZ_8b  }, // uhh
        { "ia4",    G_IM_FMT_IA,   G_IM_SIZ_4b  },
        { "ia8",    G_IM_FMT_IA,   G_IM_SIZ_8b  },
        { "ia16",   G_IM_FMT_IA,   G_IM_SIZ_16b },
        { "i4",     G_IM_FMT_I,    G_IM_SIZ_4b  },
        { "i8",     G_IM_FMT_I,    G_IM_SIZ_8b  },
        { "ci8",    G_IM_FMT_I,    G_IM_SIZ_8b  },
        { "ci16",   G_IM_FMT_I,    G_IM_SIZ_16b },
    };

    char *fstr = strrchr(name, '.');
    if (!fstr) return false; // no format string?
    fstr++;

    for (unsigned i = 0; i < sizeof(fmt_table) / sizeof(fmt_table[0]); ++i) {
        if (!sys_strcasecmp(fstr, fmt_table[i].name)) {
            *fmt = fmt_table[i].format;
            *siz = fmt_table[i].size;
            return true;
        }
    }

    return false;
}

// calls import_texture() on every texture in the res folder
// we can get the format and size from the texture files
// and then cache them using gfx_texture_cache_lookup
static bool preload_texture(void *user, const char *path) {
    // strip off the extension
    char texname[SYS_MAX_PATH];
    strncpy(texname, path, sizeof(texname));
    texname[sizeof(texname)-1] = 0;
    char *dot = strrchr(texname, '.');
    if (dot) *dot = 0;

    // get the format and size from filename
    u8 fmt, siz;
    if (!texname_to_texformat(texname, &fmt, &siz)) {
        fprintf(stderr, "unknown texture format: `%s`, skipping\n", texname);
        return true; // just skip it, might be a stray skybox or something
    }

    char *actualname = texname;
    // strip off the prefix // TODO: make a fs_ function for this shit
    if (!strncmp(FS_TEXTUREDIR "/", actualname, 4)) actualname += 4;
    // this will be stored in the hashtable, so make a copy
    actualname = sys_strdup(actualname);
    assert(actualname);

    struct TextureHashmapNode *n;
    if (!gfx_texture_cache_lookup(0, &n, actualname, fmt, siz))
        load_texture(path); // new texture, load it

    return true;
}

#endif // EXTERNAL_DATA

static void import_texture(int tile) {
    if (rdp.loaded_texture[tile].addr == NULL) return;
    uint8_t fmt = rdp.texture_tile.fmt;
    uint8_t siz = rdp.texture_tile.siz;

    if (!rdp.loaded_texture[tile].addr) {
        fprintf(stderr, "NULL texture: tile %d, format %d/%d, size %d\n",
                tile, (int)fmt, (int)siz, (int)rdp.loaded_texture[tile].size_bytes);
        return;
    }

    uint64_t tex_sig = 1469598103934665603ULL;
    if (rdp.loaded_texture[tile].addr != NULL && rdp.loaded_texture[tile].size_bytes > 0) {
        uint32_t nb = rdp.loaded_texture[tile].size_bytes;
        if (nb > 8192) nb = 8192;
        for (uint32_t bi = 0; bi < nb; bi++) {
            tex_sig ^= rdp.loaded_texture[tile].addr[bi];
            tex_sig *= 1099511628211ULL;
        }
    }
    if (fmt == G_IM_FMT_CI && rdp.palette != NULL) {
        for (uint32_t pi = 0; pi < 64; pi++) {
            tex_sig ^= rdp.palette[pi];
            tex_sig *= 1099511628211ULL;
        }
    }
    uintptr_t tile_dim_sig = ((uintptr_t)rdp.texture_tile.lrs << 16) ^ (uintptr_t)rdp.texture_tile.lrt ^ ((uintptr_t)rdp.texture_tile.line_size_bytes << 8) ^ ((uintptr_t)rdp.texture_tile.masks << 4) ^ (uintptr_t)rdp.texture_tile.maskt;
    const uint8_t *cache_addr = (const uint8_t *)((uintptr_t)rdp.loaded_texture[tile].addr ^ (uintptr_t)tex_sig ^ tile_dim_sig ^ ((fmt == G_IM_FMT_CI) ? (uintptr_t)rdp.palette : 0));
    if (gfx_texture_cache_lookup(tile, &rendering_state.textures[tile], cache_addr, fmt, siz)) {
        return;
    }

#ifdef EXTERNAL_DATA
    // the "texture data" is actually a C string with the path to our texture in it
    // load it from an external image in our data path
    char texname[SYS_MAX_PATH];
    snprintf(texname, sizeof(texname), FS_TEXTUREDIR "/%s.png", (const char*)rdp.loaded_texture[tile].addr);
    load_texture(texname);
#else
    // the texture data is actual texture data
    int t0 = get_time();
    if (fmt == G_IM_FMT_RGBA) {
        if (siz == G_IM_SIZ_32b) {
            import_texture_rgba32(tile);
        }
        else if (siz == G_IM_SIZ_16b) {
            import_texture_rgba16(tile);
        } else {
            sys_fatal("unsupported RGBA texture size: %u", siz);
        }
    } else if (fmt == G_IM_FMT_IA) {
        if (siz == G_IM_SIZ_4b) {
            import_texture_ia4(tile);
        } else if (siz == G_IM_SIZ_8b) {
            import_texture_ia8(tile);
        } else if (siz == G_IM_SIZ_16b) {
            import_texture_ia16(tile);
        } else {
            sys_fatal("unsupported IA texture size: %u", siz);
        }
    } else if (fmt == G_IM_FMT_CI) {
        if (siz == G_IM_SIZ_4b) {
            import_texture_ci4(tile);
        } else if (siz == G_IM_SIZ_8b) {
            import_texture_ci8(tile);
        } else {
            sys_fatal("unsupported CI texture size: %u", siz);
        }
    } else if (fmt == G_IM_FMT_I) {
        if (siz == G_IM_SIZ_4b) {
            import_texture_i4(tile);
        } else if (siz == G_IM_SIZ_8b) {
            import_texture_i8(tile);
        } else {
            sys_fatal("unsupported I texture size: %u", siz);
        }
    } else {
        sys_fatal("unsupported texture format: %u", fmt);
    }
    int t1 = get_time();
    //printf("Time diff: %d\n", t1 - t0);
#endif
}

static void gfx_normalize_vector(float v[3]) {
    float s = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= s;
    v[1] /= s;
    v[2] /= s;
}

static void gfx_transposed_matrix_mul(float res[3], const float a[3], const float b[4][4]) {
    res[0] = a[0] * b[0][0] + a[1] * b[0][1] + a[2] * b[0][2];
    res[1] = a[0] * b[1][0] + a[1] * b[1][1] + a[2] * b[1][2];
    res[2] = a[0] * b[2][0] + a[1] * b[2][1] + a[2] * b[2][2];
}

static void calculate_normal_dir(const Light_t *light, float coeffs[3]) {
    float light_dir[3] = {
        light->dir[0] / 127.0f,
        light->dir[1] / 127.0f,
        light->dir[2] / 127.0f
    };
    gfx_transposed_matrix_mul(coeffs, light_dir, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);
    gfx_normalize_vector(coeffs);
}

static void gfx_matrix_mul(float res[4][4], const float a[4][4], const float b[4][4]) {
    float tmp[4][4];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            tmp[i][j] = a[i][0] * b[0][j] +
                        a[i][1] * b[1][j] +
                        a[i][2] * b[2][j] +
                        a[i][3] * b[3][j];
        }
    }
    memcpy(res, tmp, sizeof(tmp));
}

static void gfx_sp_matrix(uint8_t parameters, const int32_t *addr) {
    if (addr == NULL) return;
    float matrix[4][4];
#if 1
    const int16_t *sa=(const int16_t*)addr; const uint16_t *ua=(const uint16_t*)addr; for(int i=0;i<4;i++) for(int j=0;j<4;j++) matrix[i][j]=((int32_t)sa[i*4+j]*65536+(int32_t)ua[16+i*4+j])/65536.0f;
#else
    memcpy(matrix, addr, sizeof(matrix));
#endif
    
    if (rsp.modelview_matrix_stack_size == 0) {
        rsp.modelview_matrix_stack_size = 1;
        memset(rsp.modelview_matrix_stack[0], 0, sizeof(matrix));
        rsp.modelview_matrix_stack[0][0][0] = 1.0f;
        rsp.modelview_matrix_stack[0][1][1] = 1.0f;
        rsp.modelview_matrix_stack[0][2][2] = 1.0f;
        rsp.modelview_matrix_stack[0][3][3] = 1.0f;
    }
    bool is_vp = (parameters & 0x04) != 0;
    bool is_load = (parameters & 0x02) == 0;
    bool is_push = (parameters & 0x01) == 0;
    if (is_vp) { // F3DEX3 G_MTX_VIEWPROJECTION
        if (rsp.proj_matrix_stack_size == 0) {
            rsp.proj_matrix_stack_size = 1;
            memset(rsp.proj_matrix_stack[0], 0, sizeof(matrix));
            rsp.proj_matrix_stack[0][0][0] = rsp.proj_matrix_stack[0][1][1] = rsp.proj_matrix_stack[0][2][2] = rsp.proj_matrix_stack[0][3][3] = 1.0f;
        }
        if (is_push && rsp.proj_matrix_stack_size < 11) {
            ++rsp.proj_matrix_stack_size;
            memcpy(rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 1], rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 2], sizeof(matrix));
        }
        if (is_load) {
            memcpy(rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 1], matrix, sizeof(matrix));
        } else {
            gfx_matrix_mul(rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 1], matrix, rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 1]);
        }
        memcpy(rsp.P_matrix, rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 1], sizeof(matrix));
    } else { // F3DEX3 G_MTX_MODEL
        if (rsp.modelview_matrix_stack_size == 0) rsp.modelview_matrix_stack_size = 1;
        if (is_push && rsp.modelview_matrix_stack_size < 11) {
            ++rsp.modelview_matrix_stack_size;
            memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 2], sizeof(matrix));
        }
        if (is_load) {
            memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], matrix, sizeof(matrix));
        } else {
            gfx_matrix_mul(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);
        }
        rsp.lights_changed = 1;
    }
    gfx_matrix_mul(rsp.MP_matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.P_matrix);
    static int mcnt = 0; mcnt++; if (mcnt > 400 && mcnt <= 412) { if (1) {
            FILE *fm = fopen("mtx_dbg.txt", "a");
            if (fm) {
                fprintf(fm, "MTX p=0x%02X r0=(%.3f,%.3f,%.3f,%.3f) r3=(%.3f,%.3f,%.3f,%.3f)\n",
                    parameters, matrix[0][0], matrix[0][1], matrix[0][2], matrix[0][3],
                    matrix[3][0], matrix[3][1], matrix[3][2], matrix[3][3]);
                fclose(fm);
            }
        }
    }
}

static void gfx_sp_pop_matrix_stack(uint8_t mtx_type, uint32_t count) {
    while (count--) {
        if (mtx_type & 0x04) {
            if (rsp.proj_matrix_stack_size > 1) {
                --rsp.proj_matrix_stack_size;
                memcpy(rsp.P_matrix, rsp.proj_matrix_stack[rsp.proj_matrix_stack_size - 1], sizeof(rsp.P_matrix));
            }
        } else {
            if (rsp.modelview_matrix_stack_size > 1) {
                --rsp.modelview_matrix_stack_size;
                rsp.lights_changed = 1;
            }
        }
        if (rsp.modelview_matrix_stack_size > 0) {
            gfx_matrix_mul(rsp.MP_matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.P_matrix);
        }
    }
}

static float gfx_adjust_x_for_aspect_ratio(float x) {
    return x * (4.0f / 3.0f) / ((float)gfx_current_dimensions.width / (float)gfx_current_dimensions.height);
}

static int g_dbg_frame = 0, g_dbg_vtx = 0, g_dbg_tri = 0;
static void gfx_sp_vertex(size_t n_vertices, size_t dest_index, const Vtx *vertices) {
    if (g_dbg_frame == 30 && g_dbg_vtx < 5) {
        g_dbg_vtx++;
        FILE *f = fopen("gfx_dbg.txt", "a");
        if (f) {
            fprintf(f, "VTX n=%zu idx=%zu ob=(%d,%d,%d) P00=%f P23=%f P32=%f MP00=%f MP30=%f MP32=%f MP33=%f\n",
                n_vertices, dest_index, vertices[0].v.ob[0], vertices[0].v.ob[1], vertices[0].v.ob[2],
                rsp.P_matrix[0][0], rsp.P_matrix[2][3], rsp.P_matrix[3][2],
                rsp.MP_matrix[0][0], rsp.MP_matrix[3][0], rsp.MP_matrix[3][2], rsp.MP_matrix[3][3]);
            fclose(f);
        }
    }
    if (0) {
        FILE *f = NULL;
        if (f) {
            fprintf(f, "VTX n=%zu idx=%zu ob=(%d,%d,%d) MP[0][0]=%f MP[3][0]=%f MP[3][2]=%f MP[3][3]=%f\n",
                n_vertices, dest_index, vertices[0].v.ob[0], vertices[0].v.ob[1], vertices[0].v.ob[2],
                rsp.MP_matrix[0][0], rsp.MP_matrix[3][0], rsp.MP_matrix[3][2], rsp.MP_matrix[3][3]);
            fclose(f);
        }
    }
    for (size_t i = 0; i < n_vertices; i++, dest_index++) {
        const Vtx_t *v = &vertices[i].v;
        const Vtx_tn *vn = &vertices[i].n;
        struct LoadedVertex *d = &rsp.loaded_vertices[dest_index];
        
        float x = v->ob[0] * rsp.MP_matrix[0][0] + v->ob[1] * rsp.MP_matrix[1][0] + v->ob[2] * rsp.MP_matrix[2][0] + rsp.MP_matrix[3][0];
        float y = v->ob[0] * rsp.MP_matrix[0][1] + v->ob[1] * rsp.MP_matrix[1][1] + v->ob[2] * rsp.MP_matrix[2][1] + rsp.MP_matrix[3][1];
        float z = v->ob[0] * rsp.MP_matrix[0][2] + v->ob[1] * rsp.MP_matrix[1][2] + v->ob[2] * rsp.MP_matrix[2][2] + rsp.MP_matrix[3][2];
        float w = v->ob[0] * rsp.MP_matrix[0][3] + v->ob[1] * rsp.MP_matrix[1][3] + v->ob[2] * rsp.MP_matrix[2][3] + rsp.MP_matrix[3][3];
        
        x = gfx_adjust_x_for_aspect_ratio(x);
                
        short U = v->tc[0] * rsp.texture_scaling_factor.s >> 16;
        short V = v->tc[1] * rsp.texture_scaling_factor.t >> 16;
        
        if (rsp.geometry_mode & G_LIGHTING) {
            if (rsp.current_num_lights == 0) {
                d->color.r = 255;
                d->color.g = 255;
                d->color.b = 255;
            } else {
            if (rsp.lights_changed) {
                for (int i = 0; i < rsp.current_num_lights - 1; i++) {
                    calculate_normal_dir(&rsp.current_lights[i], rsp.current_lights_coeffs[i]);
                }
                static const Light_t lookat_x = {{0, 0, 0}, 0, {0, 0, 0}, 0, {127, 0, 0}, 0};
                static const Light_t lookat_y = {{0, 0, 0}, 0, {0, 0, 0}, 0, {0, 127, 0}, 0};
                calculate_normal_dir(&lookat_x, rsp.current_lookat_coeffs[0]);
                calculate_normal_dir(&lookat_y, rsp.current_lookat_coeffs[1]);
                rsp.lights_changed = false;
            }
            
            if (rsp.ao_ambient == 0 && rsp.ao_directional == 0 && rsp.ao_point == 0) { rsp.ao_ambient = 0xFFFF; rsp.ao_directional = 0xFFFF; }
    float ao_amb = 1.0f, ao_dir = 1.0f, ao_pt = 1.0f;
            if (rsp.geometry_mode & G_AMBOCCLUSION) {
                float one_minus_ao = 1.0f - (v->cn[3] / 255.0f);
                ao_amb = 1.0f - (rsp.ao_ambient / 65535.0f) * one_minus_ao;
                ao_dir = 1.0f - (rsp.ao_directional / 65535.0f) * one_minus_ao;
                ao_pt  = 1.0f - (rsp.ao_point / 65535.0f) * one_minus_ao;
            }
            int r = rsp.current_lights[rsp.current_num_lights - 1].col[0] * ao_amb;
            int g = rsp.current_lights[rsp.current_num_lights - 1].col[1] * ao_amb;
            int b = rsp.current_lights[rsp.current_num_lights - 1].col[2] * ao_amb;
            int r_pt = 0, g_pt = 0, b_pt = 0;
            
            int8_t nx = vn->n[0], ny = vn->n[1], nz = vn->n[2];
            if (rsp.geometry_mode & G_PACKED_NORMALS) {
                float ox = ((int8_t)(v->flag >> 8)) / 127.0f;
                float oy = ((int8_t)(v->flag & 0xFF)) / 127.0f;
                float oz = 1.0f - fabsf(ox) - fabsf(oy);
                if (oz < 0.0f) {
                    float tx = ox;
                    ox = (1.0f - fabsf(oy)) * (tx >= 0.0f ? 1.0f : -1.0f);
                    oy = (1.0f - fabsf(tx)) * (oy >= 0.0f ? 1.0f : -1.0f);
                }
                float len = sqrtf(ox * ox + oy * oy + oz * oz);
                if (len > 0.0001f) {
                    nx = (int8_t)((ox / len) * 127.0f);
                    ny = (int8_t)((oy / len) * 127.0f);
                    nz = (int8_t)((oz / len) * 127.0f);
                }
            }
            float (*mv)[4] = rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1];
            float (*vw)[4] = rsp.modelview_matrix_stack[0];
            float vx = v->ob[0]*mv[0][0] + v->ob[1]*mv[1][0] + v->ob[2]*mv[2][0] + mv[3][0];
            float vy = v->ob[0]*mv[0][1] + v->ob[1]*mv[1][1] + v->ob[2]*mv[2][1] + mv[3][1];
            float vz = v->ob[0]*mv[0][2] + v->ob[1]*mv[1][2] + v->ob[2]*mv[2][2] + mv[3][2];
            float mv_row_len = sqrtf(mv[0][0]*mv[0][0] + mv[0][1]*mv[0][1] + mv[0][2]*mv[0][2]);
            float v_pl_scale = (mv_row_len > 0.75f && WORLD_SCALE > 1) ? (1.0f / (float)WORLD_SCALE) : 1.0f;
            float vxp = vx * v_pl_scale, vyp = vy * v_pl_scale, vzp = vz * v_pl_scale;
            for (int i = 0; i < rsp.current_num_lights - 1; i++) {
                const Light_t *lt = &rsp.current_lights[i];
                const PointLight_t *pl = (const PointLight_t *)lt;
                if (pl->kc > 0) {
                    float dx = (float)pl->pos[0] - vxp;
                    float dy = (float)pl->pos[1] - vyp;
                    float dz = (float)pl->pos[2] - vzp;
                    float dist = sqrtf(dx*dx + dy*dy + dz*dz);
                    if (dist > 0.001f) {
                        float mx = dx*mv[0][0] + dy*mv[0][1] + dz*mv[0][2];
                        float my = dx*mv[1][0] + dy*mv[1][1] + dz*mv[1][2];
                        float mz = dx*mv[2][0] + dy*mv[2][1] + dz*mv[2][2];
                        float mlen = sqrtf(mx*mx + my*my + mz*mz);
                        float ndotl = (mlen > 0.001f) ? ((nx*mx + ny*my + nz*mz) / (127.0f * mlen)) : 0.0f;
                        if (ndotl > 0.0f) {
                            float d_rsp = dist / 18.0f;
                            float kq_f = (pl->kq == 0) ? 0.0f : ((((pl->kq & 0x1F) + 32) * 256.0f) * (float)(1 << (pl->kq >> 5))) / 16777216.0f;
                            float den = (pl->kc / 24.0f) + (pl->kl / 256.0f) * d_rsp + kq_f * d_rsp * d_rsp;
                            float att = (den > 0.0f) ? (1.0f / den) : 1.0f; if (att > 1.0f) att = 1.0f;
                            float ndotl_f3d = ndotl * 1.35f; if (ndotl_f3d > 1.0f) ndotl_f3d = 1.0f;
                            r_pt += ndotl_f3d * att * ao_pt * pl->col[0];
                            g_pt += ndotl_f3d * att * ao_pt * pl->col[1];
                            b_pt += ndotl_f3d * att * ao_pt * pl->col[2];
                        }
                    }
                } else {
                    float intensity = (nx * rsp.current_lights_coeffs[i][0] + ny * rsp.current_lights_coeffs[i][1] + nz * rsp.current_lights_coeffs[i][2]) / 127.0f;
                    if (intensity > 0.0f) {
                        r += intensity * ao_dir * lt->col[0];
                        g += intensity * ao_dir * lt->col[1];
                        b += intensity * ao_dir * lt->col[2];
                    }
                }
            }

            
            if (r == 0 && g == 0 && b == 0 && r_pt == 0 && g_pt == 0 && b_pt == 0) { r = 255; g = 255; b = 255; }
            if (rsp.geometry_mode & G_PACKED_NORMALS) {
                r = (r * v->cn[0]) / 255;
                g = (g * v->cn[1]) / 255;
                b = (b * v->cn[2]) / 255;
            }
            r += r_pt;
            g += g_pt;
            b += b_pt;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            d->color.r = r;
            d->color.g = g;
            d->color.b = b;
            }
            
            if (rsp.geometry_mode & G_TEXTURE_GEN) {
                float dotx = 0, doty = 0;
                dotx += vn->n[0] * rsp.current_lookat_coeffs[0][0];
                dotx += vn->n[1] * rsp.current_lookat_coeffs[0][1];
                dotx += vn->n[2] * rsp.current_lookat_coeffs[0][2];
                doty += vn->n[0] * rsp.current_lookat_coeffs[1][0];
                doty += vn->n[1] * rsp.current_lookat_coeffs[1][1];
                doty += vn->n[2] * rsp.current_lookat_coeffs[1][2];
                
                U = (int32_t)((dotx / 127.0f + 1.0f) / 4.0f * rsp.texture_scaling_factor.s);
                V = (int32_t)((doty / 127.0f + 1.0f) / 4.0f * rsp.texture_scaling_factor.t);
            }
        } else {
            float ao = (rsp.geometry_mode & G_AMBOCCLUSION) ? (v->cn[3] / 255.0f) : 1.0f;
            d->color.r = (uint8_t)(v->cn[0] * ao);
            d->color.g = (uint8_t)(v->cn[1] * ao);
            d->color.b = (uint8_t)(v->cn[2] * ao);
        }
        
        d->color.a = v->cn[3];
        d->u = U;
        d->v = V;
        
        // trivial clip rejection
        d->clip_rej = 0;
        if (x < -w) d->clip_rej |= 1;
        if (x > w) d->clip_rej |= 2;
        if (y < -w) d->clip_rej |= 4;
        if (y > w) d->clip_rej |= 8;
        if (z < -w) d->clip_rej |= 16;
        if (z > w) d->clip_rej |= 32;
        
        d->x = x;
        d->y = y;
        d->z = z;
        d->w = w;
        
        if (0 && (rsp.geometry_mode & G_FOG)) {
            if (fabsf(w) < 0.001f) {
                // To avoid division by zero
                w = 0.001f;
            }
            
            float winv = 1.0f / w;
            if (winv < 0.0f) {
                winv = 32767.0f;
            }
            
            float fog_z = z * winv * rsp.fog_mul + rsp.fog_offset;
            if (fog_z < 0) fog_z = 0;
            if (fog_z > 255) fog_z = 255;
            d->fog = (uint8_t)fog_z;
        } else {
            d->fog = 0;
        }
        d->color.a = v->cn[3];
    }
}

static void gfx_sp_tri1(uint8_t vtx1_idx, uint8_t vtx2_idx, uint8_t vtx3_idx) {
    if (g_dbg_frame == 30 && g_dbg_tri < 5) {
        g_dbg_tri++;
        struct LoadedVertex *v1 = &rsp.loaded_vertices[vtx1_idx];
        FILE *f = fopen("gfx_dbg.txt", "a");
        if (f) {
            fprintf(f, "TRI (%u,%u,%u) v1=(%f,%f,%f,%f) clip=0x%02X col=(%u,%u,%u,%u)\n",
                vtx1_idx, vtx2_idx, vtx3_idx, v1->x, v1->y, v1->z, v1->w, v1->clip_rej,
                v1->color.r, v1->color.g, v1->color.b, v1->color.a);
            fclose(f);
        }
    }
    struct LoadedVertex *v1 = &rsp.loaded_vertices[vtx1_idx];
    struct LoadedVertex *v2 = &rsp.loaded_vertices[vtx2_idx];
    struct LoadedVertex *v3 = &rsp.loaded_vertices[vtx3_idx];
    struct LoadedVertex *v_arr[3] = {v1, v2, v3};
    
    //if (rand()%2) return;
    
    if (v1->clip_rej & v2->clip_rej & v3->clip_rej) {
        // The whole triangle lies outside the visible area
        return;
    }
    struct LoadedVertex clip_verts[4];
    int n_out_tris = 1;
    if (v1->w < 1.0f || v2->w < 1.0f || v3->w < 1.0f) {
        const float NEAR_W = 1.0f;
        const struct LoadedVertex *in_v[3] = { v1, v2, v3 };
        int n_poly = 0;
        for (int idx = 0; idx < 3; idx++) {
            const struct LoadedVertex *curr = in_v[idx];
            const struct LoadedVertex *prev = in_v[(idx + 2) % 3];
            bool curr_in = curr->w >= NEAR_W;
            bool prev_in = prev->w >= NEAR_W;
            if (curr_in != prev_in) {
                float t = (NEAR_W - prev->w) / (curr->w - prev->w);
                struct LoadedVertex *cv = &clip_verts[n_poly++];
                cv->x = prev->x + t * (curr->x - prev->x);
                cv->y = prev->y + t * (curr->y - prev->y);
                cv->z = prev->z + t * (curr->z - prev->z);
                cv->w = NEAR_W;
                cv->u = prev->u + t * (curr->u - prev->u);
                cv->v = prev->v + t * (curr->v - prev->v);
                cv->color.r = (uint8_t)(prev->color.r + t * ((int)curr->color.r - (int)prev->color.r));
                cv->color.g = (uint8_t)(prev->color.g + t * ((int)curr->color.g - (int)prev->color.g));
                cv->color.b = (uint8_t)(prev->color.b + t * ((int)curr->color.b - (int)prev->color.b));
                cv->color.a = (uint8_t)(prev->color.a + t * ((int)curr->color.a - (int)prev->color.a));
                cv->clip_rej = 0;
            }
            if (curr_in) {
                clip_verts[n_poly++] = *curr;
            }
        }
        if (n_poly < 3) return;
        v1 = &clip_verts[0];
        v2 = &clip_verts[1];
        v3 = &clip_verts[2];
        if (n_poly == 4) n_out_tris = 2;
    }
    
    if (0 && (rsp.geometry_mode & G_CULL_BOTH) != 0) {
        float dx1 = v1->x / (v1->w) - v2->x / (v2->w);
        float dy1 = v1->y / (v1->w) - v2->y / (v2->w);
        float dx2 = v3->x / (v3->w) - v2->x / (v2->w);
        float dy2 = v3->y / (v3->w) - v2->y / (v2->w);
        float cross = dx1 * dy2 - dy1 * dx2;
        
        if ((v1->w < 0) ^ (v2->w < 0) ^ (v3->w < 0)) {
            // If one vertex lies behind the eye, negating cross will give the correct result.
            // If all vertices lie behind the eye, the triangle will be rejected anyway.
            cross = -cross;
        }
        
        switch (rsp.geometry_mode & G_CULL_BOTH) {
            case G_CULL_FRONT:
                if (cross <= 0) return;
                break;
            case G_CULL_BACK:
                if (cross >= 0) return;
                break;
            case G_CULL_BOTH:
                // Why is this even an option?
                return;
        }
    }
    
    bool depth_test = (rsp.geometry_mode & G_ZBUFFER) == G_ZBUFFER;
    if (depth_test != rendering_state.depth_test) {
        gfx_flush();
        gfx_rapi->set_depth_test(depth_test);
        rendering_state.depth_test = depth_test;
    }
    
    bool z_upd = depth_test && ((rdp.other_mode_l & Z_UPD) == Z_UPD);
    if (z_upd != rendering_state.depth_mask) {
        gfx_flush();
        gfx_rapi->set_depth_mask(z_upd);
        rendering_state.depth_mask = z_upd;
    }
    
    bool zmode_decal = ((rdp.other_mode_l & ZMODE_DEC) == ZMODE_DEC) || ((rdp.other_mode_l & ZMODE_XLU) == ZMODE_XLU);
    if (zmode_decal != rendering_state.decal_mode) {
        gfx_flush();
        gfx_rapi->set_zmode_decal(zmode_decal);
        rendering_state.decal_mode = zmode_decal;
    }
    
    if (rdp.viewport_or_scissor_changed) {
        if (memcmp(&rdp.viewport, &rendering_state.viewport, sizeof(rdp.viewport)) != 0) {
            gfx_flush();
            gfx_rapi->set_viewport(rdp.viewport.x, rdp.viewport.y, rdp.viewport.width, rdp.viewport.height);
            rendering_state.viewport = rdp.viewport;
        }
        if (memcmp(&rdp.scissor, &rendering_state.scissor, sizeof(rdp.scissor)) != 0) {
            gfx_flush();
            gfx_rapi->set_scissor(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height);
            rendering_state.scissor = rdp.scissor;
        }
        rdp.viewport_or_scissor_changed = false;
    }
    
    uint64_t cc_id = rdp.combine_mode | (s_double_texel0_shade ? (1ULL << 36) : 0ULL) | (s_mix_cycle2_shade ? (1ULL << 38) : 0ULL);
    
    bool use_alpha = ((rdp.other_mode_l & FORCE_BL) != 0) || ((rdp.other_mode_l & ZMODE_XLU) == ZMODE_XLU) || ((rdp.other_mode_l & ALPHA_CVG_SEL) == 0 && (rdp.other_mode_l & ZMODE_DEC) != 0);
    bool use_fog = (rdp.other_mode_l >> 30) == G_BL_CLR_FOG;
    bool texture_edge = (rdp.other_mode_l & CVG_X_ALPHA) == CVG_X_ALPHA;
    bool use_noise = (rdp.other_mode_l & G_AC_DITHER) == G_AC_DITHER;
    
    if (texture_edge) {
        use_alpha = true;
    }
    
    if (use_alpha) cc_id |= ((uint64_t)(SHADER_OPT_ALPHA >> 24)) << 32;
    if (use_fog) cc_id |= ((uint64_t)(SHADER_OPT_FOG >> 24)) << 32;
    if (texture_edge) cc_id |= ((uint64_t)(SHADER_OPT_TEXTURE_EDGE >> 24)) << 32;
    if (use_noise) cc_id |= ((uint64_t)(SHADER_OPT_NOISE >> 24)) << 32;
    
    if (!use_alpha) {
        cc_id &= ~0xffff0000ULL;
    }
    
    struct ColorCombiner *comb = gfx_lookup_or_create_color_combiner(cc_id);
    struct ShaderProgram *prg = comb->prg;
    if (prg != rendering_state.shader_program) {
        gfx_flush();
        gfx_rapi->unload_shader(rendering_state.shader_program);
        gfx_rapi->load_shader(prg);
        rendering_state.shader_program = prg;
    }
    if (use_alpha != rendering_state.alpha_blend) {
        gfx_flush();
        gfx_rapi->set_use_alpha(use_alpha);
        rendering_state.alpha_blend = use_alpha;
    }
    uint8_t num_inputs;
    bool used_textures[2];
    gfx_rapi->shader_get_info(prg, &num_inputs, used_textures);
    
    for (int i = 0; i < 2; i++) {
        if (used_textures[i]) {
            if (i == 1 && rdp.loaded_texture[1].addr == NULL) {
                static const uint8_t white_px[4] = {255, 255, 255, 255};
                if (rendering_state.textures[1] == NULL) {
                    gfx_flush();
                    gfx_rapi->select_texture(1, gfx_rapi->new_texture());
                    gfx_rapi->upload_texture(white_px, 1, 1);
                }
                continue;
            }
            if (rdp.textures_changed[i]) {
                gfx_flush();
                import_texture(i);
                rdp.textures_changed[i] = false;
            }
            bool linear_filter = configFiltering && ((rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT);
            if (rendering_state.textures[i] != NULL && (linear_filter != rendering_state.textures[i]->linear_filter || rdp.texture_tile.cms != rendering_state.textures[i]->cms || rdp.texture_tile.cmt != rendering_state.textures[i]->cmt)) {
                gfx_flush();
                gfx_rapi->set_sampler_parameters(i, linear_filter, rdp.texture_tile.cms, rdp.texture_tile.cmt);
                rendering_state.textures[i]->linear_filter = linear_filter;
                rendering_state.textures[i]->cms = rdp.texture_tile.cms;
                rendering_state.textures[i]->cmt = rdp.texture_tile.cmt;
            }
        }
    }
    
    bool use_texture = used_textures[0] || used_textures[1];
    {
        static uint32_t seen[64];
        static int n_seen = 0;
        bool found = false;
        for (int s = 0; s < n_seen; s++) if (seen[s] == cc_id) found = true;
        if (!found && n_seen < 64) {
            seen[n_seen++] = cc_id;
            FILE *fc = fopen("cg_dbg.txt", "a");
            if (fc) {
                fprintf(fc, "SH cc=0x%08X tex=(%d,%d) fmt=%u siz=%u prim=(%u,%u,%u) env=(%u,%u,%u) col=(%u,%u,%u)\n",
                    cc_id, used_textures[0], used_textures[1], rdp.texture_tile.fmt, rdp.texture_tile.siz,
                    rdp.prim_color.r, rdp.prim_color.g, rdp.prim_color.b,
                    rdp.env_color.r, rdp.env_color.g, rdp.env_color.b,
                    v1->color.r, v1->color.g, v1->color.b);
                fclose(fc);
            }
        }
    }
    uint32_t tex_width = (rdp.texture_tile.lrs - rdp.texture_tile.uls + 4) / 4;
    uint32_t tex_height = (rdp.texture_tile.lrt - rdp.texture_tile.ult + 4) / 4;
    if (used_textures[0] && rdp.loaded_texture[0].size_bytes > 0 && rdp.texture_tile.line_size_bytes > 0) {
        uint32_t real_w = rdp.texture_tile.line_size_bytes;
        if (rdp.texture_tile.siz == G_IM_SIZ_16b) real_w /= 2;
        else if (rdp.texture_tile.siz == G_IM_SIZ_4b) real_w *= 2;
        else if (rdp.texture_tile.siz == G_IM_SIZ_32b) real_w /= 4;
        uint32_t real_h = rdp.loaded_texture[0].size_bytes / rdp.texture_tile.line_size_bytes;
        if (real_w > 0 && real_h > 0) {
            resolve_tile_dimensions(&real_w, &real_h);
            tex_width = real_w;
            tex_height = real_h;
        }
    }
    if (g_dbg_frame == 30 && g_dbg_tri <= 5) {
        FILE *f2 = fopen("gfx_dbg.txt", "a");
        if (f2) {
            fprintf(f2, "STATE cc=0x%08X use_tex=(%d,%d) fmt=%u siz=%u addr=%p w=%u h=%u\n",
                cc_id, used_textures[0], used_textures[1], rdp.texture_tile.fmt, rdp.texture_tile.siz,
                rdp.loaded_texture[0].addr, tex_width, tex_height);
            fclose(f2);
        }
    }
    
    bool z_is_from_0_to_1 = gfx_rapi->z_is_from_0_to_1();
    for (int tri_pass = 0; tri_pass < n_out_tris; tri_pass++) {
        if (tri_pass == 1) {
            v_arr[0] = &clip_verts[0];
            v_arr[1] = &clip_verts[2];
            v_arr[2] = &clip_verts[3];
        } else {
            v_arr[0] = v1;
            v_arr[1] = v2;
            v_arr[2] = v3;
        }
    
    for (int i = 0; i < 3; i++) {
        float z = v_arr[i]->z, w = v_arr[i]->w;
        if (z_is_from_0_to_1) {
            z = (z + w) / 2.0f;
        }
        if ((rdp.other_mode_l & G_ZS_PRIM) == G_ZS_PRIM) {
            z = w * 0.9999f;
        }
        buf_vbo[buf_vbo_len++] = v_arr[i]->x;
        buf_vbo[buf_vbo_len++] = v_arr[i]->y;
        buf_vbo[buf_vbo_len++] = z;
        buf_vbo[buf_vbo_len++] = w;
        
        if (use_texture) {
            float u = (v_arr[i]->u - rdp.texture_tile.uls * 8) / 32.0f;
            float v = (v_arr[i]->v - rdp.texture_tile.ult * 8) / 32.0f;
            if ((rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT) {
                // Linear filter adds 0.5f to the coordinates
                u += 0.5f;
                v += 0.5f;
            }
            buf_vbo[buf_vbo_len++] = u / tex_width;
            buf_vbo[buf_vbo_len++] = v / tex_height;
        }
        
        if (use_fog) {
            buf_vbo[buf_vbo_len++] = rdp.fog_color.r / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.fog_color.g / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.fog_color.b / 255.0f;
            buf_vbo[buf_vbo_len++] = v_arr[i]->fog / 255.0f; // fog factor (not alpha)
        }
        
        for (int j = 0; j < num_inputs; j++) {
            struct RGBA *color;
            struct RGBA tmp;
            for (int k = 0; k < 1 + (use_alpha ? 1 : 0); k++) {
                switch (comb->shader_input_mapping[k][j]) {
                    case CC_PRIM:
                        if (s_cycle2_mult_shade && !s_mix_cycle2_shade) {
                            tmp.r = (uint8_t)((rdp.prim_color.r * v_arr[i]->color.r) / 255);
                            tmp.g = (uint8_t)((rdp.prim_color.g * v_arr[i]->color.g) / 255);
                            tmp.b = (uint8_t)((rdp.prim_color.b * v_arr[i]->color.b) / 255);
                            tmp.a = rdp.prim_color.a;
                            color = &tmp;
                        } else {
                            color = &rdp.prim_color;
                        }
                        break;
                    case CC_SHADE:
                        color = &v_arr[i]->color;
                        break;
                    case CC_ENV:
                        color = &rdp.env_color;
                        break;
                    case CC_1:
                        tmp.r = tmp.g = tmp.b = tmp.a = 255;
                        color = &tmp;
                        break;
                    case CC_SHADE_ALPHA:
                        if (s_texel_mult_sa_shade) {
                            tmp.r = (uint8_t)((v_arr[i]->color.a * v_arr[i]->color.r) / 255);
                            tmp.g = (uint8_t)((v_arr[i]->color.a * v_arr[i]->color.g) / 255);
                            tmp.b = (uint8_t)((v_arr[i]->color.a * v_arr[i]->color.b) / 255);
                            tmp.a = v_arr[i]->color.a;
                        } else {
                            tmp.r = tmp.g = tmp.b = tmp.a = v_arr[i]->color.a;
                        }
                        color = &tmp;
                        break;
                    case CC_LOD:
                    {
                        float distance_frac = (v1->w - 3000.0f) / 3000.0f;
                        if (distance_frac < 0.0f) distance_frac = 0.0f;
                        if (distance_frac > 1.0f) distance_frac = 1.0f;
                        tmp.r = tmp.g = tmp.b = tmp.a = distance_frac * 255.0f;
                        color = &tmp;
                        break;
                    }
                    default:
                        memset(&tmp, 0, sizeof(tmp));
                        color = &tmp;
                        break;
                }
                if (k == 0) {
                    buf_vbo[buf_vbo_len++] = color->r / 255.0f;
                    buf_vbo[buf_vbo_len++] = color->g / 255.0f;
                    buf_vbo[buf_vbo_len++] = color->b / 255.0f;
                } else {
                    if (use_fog && color == &v_arr[i]->color) {
                        // Shade alpha is 100% for fog
                        buf_vbo[buf_vbo_len++] = 1.0f;
                    } else {
                        buf_vbo[buf_vbo_len++] = color->a / 255.0f;
                    }
                }
            }
        }
        /*struct RGBA *color = &v_arr[i]->color;
        buf_vbo[buf_vbo_len++] = color->r / 255.0f;
        buf_vbo[buf_vbo_len++] = color->g / 255.0f;
        buf_vbo[buf_vbo_len++] = color->b / 255.0f;
        buf_vbo[buf_vbo_len++] = color->a / 255.0f;*/
    }
    if (++buf_vbo_num_tris == MAX_BUFFERED) {
        gfx_flush();
    }
    }
}

static void gfx_sp_geometry_mode(uint32_t clear, uint32_t set) {
    rsp.geometry_mode &= ~clear;
    rsp.geometry_mode |= set;
}

static void gfx_calc_and_set_viewport(const Vp_t *viewport) {
    // 2 bits fraction
    float width = 2.0f * viewport->vscale[0] / 4.0f;
    float height = 2.0f * viewport->vscale[1] / 4.0f;
    rdp.viewport_flip_y = (height < 0);
    if (width < 0) width = -width;
    if (height < 0) height = -height;
    float x = (viewport->vtrans[0] / 4.0f) - width / 2.0f;
    float y = SCREEN_HEIGHT - ((viewport->vtrans[1] / 4.0f) + height / 2.0f);
    
    width *= RATIO_X;
    height *= RATIO_Y;
    x *= RATIO_X;
    y *= RATIO_Y;
    
    rdp.viewport.x = x;
    rdp.viewport.y = y;
    rdp.viewport.width = width;
    rdp.viewport.height = height;
    
    rdp.viewport_or_scissor_changed = true;
}

static void gfx_sp_movemem(uint8_t index, uint16_t size, uint8_t offset, const void* data) {
    if (index == G_MV_VIEWPORT) { gfx_calc_and_set_viewport((const Vp_t *)data); return; }
    if (index == G_MV_LIGHT && data != NULL) {
        const uint8_t *src = (const uint8_t *)data; uint32_t rem = size, off = offset;
        if (off == 0x00 && rem >= 0x10) {
            const int16_t *cp = (const int16_t *)src;
            rsp.cam_pos[0] = cp[0]; rsp.cam_pos[1] = cp[1]; rsp.cam_pos[2] = cp[2];
            memcpy(&rsp.lookat[0], src + 8, 4); memcpy(&rsp.lookat[1], src + 12, 4);
            src += 0x10; off += 0x10; rem -= 0x10;
        }
        if (off >= 0x10 && rem > 0) {
            int idx = (off - 0x10) / 0x10, cnt = (rem + 15) / 0x10;
            for (int k = 0; k < cnt && (idx + k) <= MAX_LIGHTS; k++)
                memcpy(rsp.current_lights + idx + k, src + k * 0x10, rem >= (uint32_t)((k + 1) * 0x10) ? 0x10 : (rem - k * 0x10));
            rsp.lights_changed = 1;
        }
    }
}
static void gfx_sp_moveword(uint8_t index, uint16_t offset, uint32_t data) {
    if (index == G_MW_FX) {
        bool hw = (offset & G_MW_HALFWORD_FLAG) != 0;
        uint16_t off = offset & ~G_MW_HALFWORD_FLAG;
        if (hw) {
            uint16_t val = (uint16_t)(data & 0xFFFF);
            if (off == G_MWO_AO_AMBIENT) rsp.ao_ambient = val;
            else if (off == G_MWO_AO_DIRECTIONAL) rsp.ao_directional = val;
            else if (off == G_MWO_AO_POINT) rsp.ao_point = val;
            else if (off == G_MWO_ATTR_OFFSET_S) rsp.attr_offset_s = (int16_t)val;
            else if (off == G_MWO_ATTR_OFFSET_T) rsp.attr_offset_t = (int16_t)val;
            else if (off == G_MWO_FRESNEL_SCALE) rsp.fresnel_scale = (int16_t)val;
            else if (off == G_MWO_FRESNEL_OFFSET) rsp.fresnel_offset = (int16_t)val;
        } else {
            if (off == G_MWO_AO_AMBIENT) { rsp.ao_ambient = (uint16_t)(data >> 16); rsp.ao_directional = (uint16_t)(data & 0xFFFF); }
            else if (off == G_MWO_AO_DIRECTIONAL) { rsp.ao_directional = (uint16_t)(data >> 16); rsp.ao_point = (uint16_t)(data & 0xFFFF); }
            else if (off == G_MWO_AO_POINT) { rsp.ao_point = (uint16_t)(data >> 16); }
            else if (off == G_MWO_FRESNEL_SCALE) { rsp.fresnel_scale = (int16_t)(data >> 16); rsp.fresnel_offset = (int16_t)(data & 0xFFFF); }
            else if (off == G_MWO_ATTR_OFFSET_S) { rsp.attr_offset_s = (int16_t)(data >> 16); rsp.attr_offset_t = (int16_t)(data & 0xFFFF); }
        }
        return;
    }
    if (index == G_MW_NUMLIGHT) {
        rsp.point_lights_enabled = (data & 0x8000) != 0;
        uint32_t n = (data / 0x10) & 0x0F; if (n > MAX_LIGHTS) n = MAX_LIGHTS;
        rsp.current_num_lights = n + 1; rsp.lights_changed = 1;
    } else if (index == G_MW_LIGHTCOL) {
        int idx = (offset >= 0x10) ? ((offset - 0x10) / 0x10) : 0;
        if (idx >= 0 && idx <= MAX_LIGHTS) {
            uint8_t r = (data >> 24) & 0xFF, gr = (data >> 16) & 0xFF, b = (data >> 8) & 0xFF;
            rsp.current_lights[idx].col[0] = rsp.current_lights[idx].colc[0] = r;
            rsp.current_lights[idx].col[1] = rsp.current_lights[idx].colc[1] = gr;
            rsp.current_lights[idx].col[2] = rsp.current_lights[idx].colc[2] = b;
            rsp.lights_changed = 1;
        }
    } else if (index == G_MW_FOG) { rsp.fog_mul = (int16_t)(data >> 16); rsp.fog_offset = (int16_t)data; }
}
static void gfx_sp_texture(uint16_t sc, uint16_t tc, uint8_t level, uint8_t tile, uint8_t on) {
    rsp.texture_scaling_factor.s = sc;
    rsp.texture_scaling_factor.t = tc;
}

static void gfx_dp_set_scissor(uint32_t mode, uint32_t ulx, uint32_t uly, uint32_t lrx, uint32_t lry) {
    float x = ulx / 4.0f * RATIO_X;
    float y = (SCREEN_HEIGHT - lry / 4.0f) * RATIO_Y;
    float width = (lrx - ulx) / 4.0f * RATIO_X;
    float height = (lry - uly) / 4.0f * RATIO_Y;
    
    rdp.scissor.x = x;
    rdp.scissor.y = y;
    rdp.scissor.width = width;
    rdp.scissor.height = height;
    
    rdp.viewport_or_scissor_changed = true;
}

static uint32_t s_tex_img_width = 0;
static void gfx_dp_set_texture_image(uint32_t format, uint32_t size, uint32_t width, const void* addr) {
    (void)format;
    rdp.texture_to_load.addr = addr;
    rdp.texture_to_load.siz = size;
    s_tex_img_width = width + 1;
    s_loadtile_w = 0;
    s_loadtile_h = 0;
}

static void gfx_dp_set_tile(uint8_t fmt, uint32_t siz, uint32_t line, uint32_t tmem, uint8_t tile, uint32_t palette, uint32_t cmt, uint32_t maskt, uint32_t shiftt, uint32_t cms, uint32_t masks, uint32_t shifts) {
    
    if (tile == G_TX_RENDERTILE) {
        SUPPORT_CHECK(palette == 0); // palette should set upper 4 bits of color index in 4b mode
        rdp.texture_tile.fmt = fmt;
        rdp.texture_tile.siz = siz;
        rdp.texture_tile.cms = s_loadtile_w ? (cms | G_TX_CLAMP) : cms;
        rdp.texture_tile.cmt = s_loadtile_h ? (cmt | G_TX_CLAMP) : cmt;
        rdp.texture_tile.masks = masks;
        rdp.texture_tile.maskt = maskt;
        rdp.texture_tile.line_size_bytes = line * 8;
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    
    if (tile == G_TX_LOADTILE || tile == 6 || tile == 5) {
        rdp.texture_to_load.tile_number = (tile == 6 || tmem >= 256) ? 1 : 0;
    }
}

static void gfx_dp_set_tile_size(uint8_t tile, uint16_t uls, uint16_t ult, uint16_t lrs, uint16_t lrt) {
    if (tile == G_TX_RENDERTILE) {
        rdp.texture_tile.uls = uls;
        rdp.texture_tile.ult = ult;
        rdp.texture_tile.lrs = lrs;
        rdp.texture_tile.lrt = lrt;
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
}

static void gfx_dp_load_tlut(uint8_t tile, uint32_t high_index) {
    (void)tile;
    (void)high_index;
    if (rdp.texture_to_load.addr != NULL) {
        rdp.palette = rdp.texture_to_load.addr;
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
}

static void gfx_dp_load_block(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t dxt) {
    if (tile == 1) return;
    SUPPORT_CHECK(tile == G_TX_LOADTILE || tile == 6);
    if (tile == 6 && rdp.texture_tile.fmt != G_IM_FMT_CI) rdp.texture_to_load.tile_number = 1; else rdp.texture_to_load.tile_number = 0;
    SUPPORT_CHECK(uls == 0);
    SUPPORT_CHECK(ult == 0);
    
    // The lrs field rather seems to be number of pixels to load
    uint32_t word_size_shift = 0;
    switch (rdp.texture_to_load.siz) {
        case G_IM_SIZ_4b:
            word_size_shift = 0; // Or -1? It's unused in SM64 anyway.
            break;
        case G_IM_SIZ_8b:
            word_size_shift = 0;
            break;
        case G_IM_SIZ_16b:
            word_size_shift = 1;
            break;
        case G_IM_SIZ_32b:
            word_size_shift = 2;
            break;
    }
    s_loadtile_w = 0; s_loadtile_h = 0;
    uint32_t size_bytes = (lrs + 1) << word_size_shift;
    rdp.loaded_texture[rdp.texture_to_load.tile_number].size_bytes = size_bytes;
    rdp.loaded_texture[rdp.texture_to_load.tile_number].addr = rdp.texture_to_load.addr;
    
    rdp.textures_changed[rdp.texture_to_load.tile_number] = true;
}

static void gfx_dp_load_tile(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt) {
    if (tile == 1) return;
    SUPPORT_CHECK(tile == G_TX_LOADTILE || tile == 6);
    if (tile == 6) rdp.texture_to_load.tile_number = 1; else rdp.texture_to_load.tile_number = 0;

    uint32_t word_size_shift = 0;
    switch (rdp.texture_to_load.siz) {
        case G_IM_SIZ_4b:
            word_size_shift = 0; // Or -1? It's unused in SM64 anyway.
            break;
        case G_IM_SIZ_8b:
            word_size_shift = 0;
            break;
        case G_IM_SIZ_16b:
            word_size_shift = 1;
            break;
        case G_IM_SIZ_32b:
            word_size_shift = 2;
            break;
    }

    uint32_t x0 = (uls >> G_TEXTURE_IMAGE_FRAC);
    uint32_t y0 = (ult >> G_TEXTURE_IMAGE_FRAC);
    uint32_t w_texels = (((lrs - uls) >> G_TEXTURE_IMAGE_FRAC) + 1);
    uint32_t h_texels = (((lrt - ult) >> G_TEXTURE_IMAGE_FRAC) + 1);
    uint32_t size_bytes = (w_texels * h_texels) << word_size_shift;
    rdp.loaded_texture[rdp.texture_to_load.tile_number].size_bytes = size_bytes;

    if (rdp.texture_to_load.addr != NULL && s_tex_img_width > w_texels && size_bytes <= 16384) {
        static uint8_t s_tile_extract_buf[4][16384];
        static int s_tile_buf_idx = 0;
        uint8_t *dst = s_tile_extract_buf[s_tile_buf_idx];
        s_tile_buf_idx = (s_tile_buf_idx + 1) & 3;
        const uint8_t *src = (const uint8_t *)rdp.texture_to_load.addr;
        uint32_t row_bytes = w_texels << word_size_shift;
        uint32_t stride_bytes = s_tex_img_width << word_size_shift;
        for (uint32_t row = 0; row < h_texels; row++) {
            memcpy(dst + row * row_bytes, src + (y0 + row) * stride_bytes + (x0 << word_size_shift), row_bytes);
        }
        rdp.loaded_texture[rdp.texture_to_load.tile_number].addr = dst;
        s_loadtile_w = w_texels;
        s_loadtile_h = h_texels;
        rdp.texture_tile.cms |= G_TX_CLAMP;
        rdp.texture_tile.cmt |= G_TX_CLAMP;
    } else {
        rdp.loaded_texture[rdp.texture_to_load.tile_number].addr = rdp.texture_to_load.addr;
    }
    rdp.texture_tile.uls = uls;
    rdp.texture_tile.ult = ult;
    rdp.texture_tile.lrs = lrs;
    rdp.texture_tile.lrt = lrt;

    rdp.textures_changed[rdp.texture_to_load.tile_number] = true;
}

static uint8_t color_comb_component(uint32_t v) {
    switch (v) {
        case G_CCMUX_TEXEL0:
            return CC_TEXEL0;
        case G_CCMUX_TEXEL1:
            return CC_TEXEL1;
        case G_CCMUX_PRIMITIVE:
            return CC_PRIM;
        case G_CCMUX_SHADE:
            return CC_SHADE;
        case G_CCMUX_ENVIRONMENT:
            return CC_ENV;
        case G_CCMUX_TEXEL0_ALPHA:
            return CC_TEXEL0A;
        case G_CCMUX_LOD_FRACTION:
            return CC_LOD;
        case 6: // G_CCMUX_1 / G_ACMUX_1
            return CC_1;
        case 11: // G_CCMUX_SHADE_ALPHA
            return CC_SHADE_ALPHA;
        default:
            return CC_0;
    }
}

static inline uint32_t color_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return color_comb_component(a) |
           (color_comb_component(b) << 4) |
           (color_comb_component(c) << 8) |
           (color_comb_component(d) << 12);
}

static uint8_t alpha_comb_component(uint32_t v) {
    switch (v) {
        case 1: // G_ACMUX_TEXEL0
            return CC_TEXEL0A;
        case 2: // G_ACMUX_TEXEL1
            return CC_TEXEL1;
        case 3: // G_ACMUX_PRIMITIVE
            return CC_PRIM;
        case 4: // G_ACMUX_SHADE
            return CC_SHADE_ALPHA;
        case 5: // G_ACMUX_ENVIRONMENT
            return CC_ENV;
        case 6: // G_ACMUX_1
            return CC_1;
        default:
            return CC_0;
    }
}

static inline uint32_t alpha_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return alpha_comb_component(a) |
           (alpha_comb_component(b) << 4) |
           (alpha_comb_component(c) << 8) |
           (alpha_comb_component(d) << 12);
}

static void gfx_dp_set_combine_mode(uint32_t rgb, uint32_t alpha) {
    rdp.combine_mode = (uint64_t)rgb | ((uint64_t)alpha << 16);
}

static void gfx_dp_set_env_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rdp.env_color.r != r || rdp.env_color.g != g || rdp.env_color.b != b || rdp.env_color.a != a) {
        gfx_flush();
        rdp.env_color.r = r;
        rdp.env_color.g = g;
        rdp.env_color.b = b;
        rdp.env_color.a = a;
    }
}

static void gfx_dp_set_prim_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rdp.prim_color.r != r || rdp.prim_color.g != g || rdp.prim_color.b != b || rdp.prim_color.a != a) {
        gfx_flush();
        rdp.prim_color.r = r;
        rdp.prim_color.g = g;
        rdp.prim_color.b = b;
        rdp.prim_color.a = a;
    }
}

static void gfx_dp_set_fog_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.fog_color.r = r;
    rdp.fog_color.g = g;
    rdp.fog_color.b = b;
    rdp.fog_color.a = a;
}

static void gfx_dp_set_fill_color(uint32_t packed_color) {
    uint16_t col16 = (uint16_t)packed_color;
    uint32_t r = col16 >> 11;
    uint32_t g = (col16 >> 6) & 0x1f;
    uint32_t b = (col16 >> 1) & 0x1f;
    uint32_t a = col16 & 1;
    rdp.fill_color.r = SCALE_5_8(r);
    rdp.fill_color.g = SCALE_5_8(g);
    rdp.fill_color.b = SCALE_5_8(b);
    rdp.fill_color.a = a * 255;
}

static void gfx_draw_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    uint32_t saved_other_mode_h = rdp.other_mode_h;
    uint32_t cycle_type = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE));
    
    if (cycle_type == G_CYC_COPY) {
        rdp.other_mode_h = (rdp.other_mode_h & ~(3U << G_MDSFT_TEXTFILT)) | G_TF_POINT;
    }
    
    // U10.2 coordinates
    float ulxf = ulx;
    float ulyf = uly;
    float lrxf = lrx;
    float lryf = lry;
    
    ulxf = ulxf / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
    ulyf = -(ulyf / (4.0f * HALF_SCREEN_HEIGHT)) + 1.0f;
    lrxf = lrxf / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
    lryf = -(lryf / (4.0f * HALF_SCREEN_HEIGHT)) + 1.0f;
    
    ulxf = gfx_adjust_x_for_aspect_ratio(ulxf);
    lrxf = gfx_adjust_x_for_aspect_ratio(lrxf);
    
    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    
    ul->x = ulxf;
    ul->y = ulyf;
    ul->z = -1.0f;
    ul->w = 1.0f;
    
    ll->x = ulxf;
    ll->y = lryf;
    ll->z = -1.0f;
    ll->w = 1.0f;
    
    lr->x = lrxf;
    lr->y = lryf;
    lr->z = -1.0f;
    lr->w = 1.0f;
    
    ur->x = lrxf;
    ur->y = ulyf;
    ur->z = -1.0f;
    ur->w = 1.0f;
    
    // The coordinates for texture rectangle shall bypass the viewport setting
    struct XYWidthHeight default_viewport = {0, 0, gfx_current_dimensions.width, gfx_current_dimensions.height};
    struct XYWidthHeight viewport_saved = rdp.viewport;
    uint32_t geometry_mode_saved = rsp.geometry_mode;
    
    rdp.viewport = default_viewport;
    rdp.viewport_or_scissor_changed = true;
    rsp.geometry_mode = 0;
    
    gfx_sp_tri1(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 3);
    gfx_sp_tri1(MAX_VERTICES + 1, MAX_VERTICES + 2, MAX_VERTICES + 3);
    
    rsp.geometry_mode = geometry_mode_saved;
    rdp.viewport = viewport_saved;
    rdp.viewport_or_scissor_changed = true;
    
    if (cycle_type == G_CYC_COPY) {
        rdp.other_mode_h = saved_other_mode_h;
    }
}

static void gfx_dp_texture_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls, int16_t ult, int16_t dsdx, int16_t dtdy, bool flip) {
    uint32_t saved_combine_mode = rdp.combine_mode;
    if ((rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_COPY) {
        // Per RDP Command Summary Set Tile's shift s and this dsdx should be set to 4 texels
        // Divide by 4 to get 1 instead
        dsdx >>= 2;
        
        // Color combiner is turned off in copy mode
        gfx_dp_set_combine_mode(color_comb(0, 0, 0, G_CCMUX_TEXEL0), color_comb(0, 0, 0, G_ACMUX_TEXEL0));
        
        // Per documentation one extra pixel is added in this modes to each edge
        lrx += 1 << 2;
        lry += 1 << 2;
    }
    
    // uls and ult are S10.5
    // dsdx and dtdy are S5.10
    // lrx, lry, ulx, uly are U10.2
    // lrs, lrt are S10.5
    if (flip) {
        dsdx = -dsdx;
        dtdy = -dtdy;
    }
    int16_t width = !flip ? lrx - ulx : lry - uly;
    int16_t height = !flip ? lry - uly : lrx - ulx;
    float lrs = ((uls << 7) + dsdx * width) >> 7;
    float lrt = ((ult << 7) + dtdy * height) >> 7;
    
    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    ul->u = uls;
    ul->v = ult;
    lr->u = lrs;
    lr->v = lrt;
    if (!flip) {
        ll->u = uls;
        ll->v = lrt;
        ur->u = lrs;
        ur->v = ult;
    } else {
        ll->u = lrs;
        ll->v = ult;
        ur->u = uls;
        ur->v = lrt;
    }
    
    gfx_draw_rectangle(ulx, uly, lrx, lry);
    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_fill_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    if (rdp.color_image_address == rdp.z_buf_address) {
        // Don't clear Z buffer here since we already did it with glClear
        return;
    }
    uint32_t mode = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE));
    
    if (mode == G_CYC_COPY || mode == G_CYC_FILL) {
        // Per documentation one extra pixel is added in this modes to each edge
        lrx += 1 << 2;
        lry += 1 << 2;
    }
    
    for (int i = MAX_VERTICES; i < MAX_VERTICES + 4; i++) {
        struct LoadedVertex* v = &rsp.loaded_vertices[i];
        v->color = rdp.fill_color;
    }
    
    uint32_t saved_combine_mode = rdp.combine_mode;
    gfx_dp_set_combine_mode(color_comb(0, 0, 0, G_CCMUX_SHADE), color_comb(0, 0, 0, G_ACMUX_SHADE));
    gfx_draw_rectangle(ulx, uly, lrx, lry);
    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_set_z_image(void *z_buf_address) {
    rdp.z_buf_address = z_buf_address;
}

static void gfx_dp_set_color_image(uint32_t format, uint32_t size, uint32_t width, void* address) {
    rdp.color_image_address = address;
}

static void gfx_sp_set_other_mode(uint32_t shift, uint32_t num_bits, uint64_t mode) {
    uint64_t mask = (((uint64_t)1 << num_bits) - 1) << shift;
    uint64_t om = rdp.other_mode_l | ((uint64_t)rdp.other_mode_h << 32);
    om = (om & ~mask) | mode;
    rdp.other_mode_l = (uint32_t)om;
    rdp.other_mode_h = (uint32_t)(om >> 32);
}

extern void *segmented_to_virtual(const void *addr);
extern uintptr_t set_segment_base_addr(int segment, void *addr);
static inline void *seg_addr(uintptr_t w1) {
    if (w1 == 0) return NULL;
    return segmented_to_virtual((const void *) w1);
}

#define C0(pos, width) ((cmd->words.w0 >> (pos)) & ((1U << width) - 1))
#define C1(pos, width) ((cmd->words.w1 >> (pos)) & ((1U << width) - 1))

static void gfx_run_dl(Gfx* cmd) {
    int dummy = 0;
    for (;;) {
        uint32_t opcode = cmd->words.w0 >> 24;
        static int g_dl_dbg_cnt = 0;
        if (g_dbg_frame == 30 && g_dl_dbg_cnt < 40 && (opcode == 0xDE || opcode == 0xDF || opcode == 0x01 || opcode == 0x05 || opcode == 0x06 || opcode == 0xDA)) {
            g_dl_dbg_cnt++;
            FILE *fd = fopen("dl30.txt", "a");
            if (fd) { fprintf(fd, "OP 0x%02X w0=0x%08X w1=0x%llX\n", opcode, cmd->words.w0, (unsigned long long)cmd->words.w1); fclose(fd); }
        }
        if (g_dbg_frame == 30 && g_dbg_vtx > 0 && g_dbg_tri < 25) {
            static int op_cnt = 0;
            if (op_cnt++ < 60) {
                FILE *f3 = fopen("gfx_ops.txt", "a");
                if (f3) { fprintf(f3, "OP 0x%02X w0=0x%08X w1=0x%llX\n", opcode, cmd->words.w0, (unsigned long long)cmd->words.w1); fclose(f3); }
            }
        }
        
        g_last_op = opcode; g_last_w0 = cmd->words.w0; g_last_w1 = cmd->words.w1;
        switch (opcode) {
            // RSP commands:
            case G_MTX:
#ifdef F3DEX_GBI_3
                gfx_sp_matrix(C0(0, 8), (const int32_t *) seg_addr(cmd->words.w1));
#elif defined(F3DEX_GBI_2)
                gfx_sp_matrix(C0(0, 8), (const int32_t *) seg_addr(cmd->words.w1));
#else
                gfx_sp_matrix(C0(16, 8), (const int32_t *) seg_addr(cmd->words.w1));
#endif
                break;
            case (uint8_t)G_POPMTX:
#ifdef F3DEX_GBI_2
                {
                    uint32_t pop_n = (cmd->words.w1 != 0) ? (cmd->words.w1 / 64) : (C0(0, 16) / 64);
                    uint8_t pop_mtx = (cmd->words.w1 != 0) ? C0(0, 8) : C0(16, 8);
                    if (pop_n < 1) pop_n = 1;
                    gfx_sp_pop_matrix_stack(pop_mtx, pop_n);
                }
#else
                gfx_sp_pop_matrix(1);
#endif
                break;
            case G_MOVEMEM:
#ifdef F3DEX_GBI_2
                gfx_sp_movemem(C0(0, 8), ((C0(16, 8) >> 3) + 1) * 8, C0(8, 8) * 8, seg_addr(cmd->words.w1));
#else
                gfx_sp_movemem(C0(16, 8), 0, seg_addr(cmd->words.w1));
#endif
                break;
            case (uint8_t)G_MOVEWORD:
#ifdef F3DEX_GBI_2
                gfx_sp_moveword(C0(16, 8), C0(0, 16), cmd->words.w1);
#else
                gfx_sp_moveword(C0(0, 8), C0(8, 16), cmd->words.w1);
#endif
                break;
            case (uint8_t)G_TEXTURE:
#ifdef F3DEX_GBI_2
                gfx_sp_texture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(1, 7));
#else
                gfx_sp_texture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(0, 8));
#endif
                break;
            case G_VTX:
#ifdef F3DEX_GBI_2
                gfx_sp_vertex(C0(12, 8), C0(1, 7) - C0(12, 8), seg_addr(cmd->words.w1));
#elif defined(F3DEX_GBI) || defined(F3DLP_GBI)
                gfx_sp_vertex(C0(10, 6), C0(16, 8) / 2, seg_addr(cmd->words.w1));
#else
                gfx_sp_vertex((C0(0, 16)) / sizeof(Vtx), C0(16, 4), seg_addr(cmd->words.w1));
#endif
                break;
            case G_DL:
                if (C0(16, 1) == 0) {
                    // Push return address
                    gfx_run_dl((Gfx *)seg_addr(cmd->words.w1));
                } else {
                    cmd = (Gfx *)seg_addr(cmd->words.w1);
                    --cmd; // increase after break
                }
                break;
            case (uint8_t)G_ENDDL:
                return;
#ifdef F3DEX_GBI_2
            case G_GEOMETRYMODE:
                gfx_sp_geometry_mode(~C0(0, 24), cmd->words.w1);
                break;
#else
            case (uint8_t)G_SETGEOMETRYMODE:
                gfx_sp_geometry_mode(0, cmd->words.w1);
                break;
            case (uint8_t)G_CLEARGEOMETRYMODE:
                gfx_sp_geometry_mode(cmd->words.w1, 0);
                break;
#endif
            case (uint8_t)G_TRI1:
#ifdef F3DEX_GBI_2
                gfx_sp_tri1(C0(16, 8) / 2, C0(8, 8) / 2, C0(0, 8) / 2);
#elif defined(F3DEX_GBI) || defined(F3DLP_GBI)
                gfx_sp_tri1(C1(16, 8) / 2, C1(8, 8) / 2, C1(0, 8) / 2);
#else
                gfx_sp_tri1(C1(16, 8) / 10, C1(8, 8) / 10, C1(0, 8) / 10);
#endif
                break;
            case (uint8_t)G_TRI2:
            case (uint8_t)G_QUAD:
                gfx_sp_tri1(C0(16, 8) / 2, C0(8, 8) / 2, C0(0, 8) / 2);
                gfx_sp_tri1(C1(16, 8) / 2, C1(8, 8) / 2, C1(0, 8) / 2);
                break;
            case (uint8_t)G_TRISNAKE: {
                uint8_t raw0 = C0(0, 8);
                uint8_t A = (raw0 & 0x7E) / 2;
                uint8_t B = C0(8, 8) / 2;
                uint8_t C = C0(16, 8) / 2;
                bool last = (raw0 & 0x80) != 0;
                gfx_sp_tri1(A, B, C);
                for (int sh = 24; sh >= 0; sh -= 8) {
                    if (last) break;
                    uint8_t raw = (cmd->words.w1 >> sh) & 0xFF;
                    if (raw == 0 || (raw & 0xFE) == 0x80) break;
                    if ((raw & 1) == 0) B = A; else C = A;
                    A = (raw & 0x7E) / 2;
                    last = (raw & 0x80) != 0;
                    gfx_sp_tri1(A, B, C);
                }
                break;
            }
            case (uint8_t)G_LIGHTTORDP: {
                uint8_t l_from_end = C0(8, 8) / 0x10;
                uint8_t alpha = C0(0, 8);
                int idx = (int)rsp.current_num_lights - 1 - (int)l_from_end;
                if (idx < 0) idx = 0;
                uint8_t r = 255, gr = 255, b = 255;
                if (idx >= 0 && idx <= MAX_LIGHTS) {
                    r = rsp.current_lights[idx].col[0];
                    gr = rsp.current_lights[idx].col[1];
                    b = rsp.current_lights[idx].col[2];
                }
                uint8_t rdp_op = (cmd->words.w1 >> 24) & 0xFF;
                if (rdp_op == (uint8_t)G_SETPRIMCOLOR) {
                    gfx_dp_set_prim_color(r, gr, b, alpha);
                } else if (rdp_op == (uint8_t)G_SETENVCOLOR) {
                    gfx_dp_set_env_color(r, gr, b, alpha);
                } else if (rdp_op == (uint8_t)G_SETFOGCOLOR) {
                    gfx_dp_set_fog_color(r, gr, b, alpha);
                }
                break;
            }
            case (uint8_t)G_RELSEGMENT: {
                uint8_t seg = (C0(0, 12) / 4) & 0x0F;
                set_segment_base_addr(seg, seg_addr(cmd->words.w1));
                break;
            }
            case (uint8_t)G_SETOTHERMODE_L:
#ifdef F3DEX_GBI_2
                gfx_sp_set_other_mode(31 - C0(8, 8) - C0(0, 8), C0(0, 8) + 1, cmd->words.w1);
#else
                gfx_sp_set_other_mode(C0(8, 8), C0(0, 8), cmd->words.w1);
#endif
                break;
            case (uint8_t)G_SETOTHERMODE_H:
#ifdef F3DEX_GBI_2
                gfx_sp_set_other_mode(63 - C0(8, 8) - C0(0, 8), C0(0, 8) + 1, (uint64_t) cmd->words.w1 << 32);
#else
                gfx_sp_set_other_mode(C0(8, 8) + 32, C0(0, 8), (uint64_t) cmd->words.w1 << 32);
#endif
                break;
            
            // RDP Commands:
            case G_SETTIMG:
                gfx_dp_set_texture_image(C0(21, 3), C0(19, 2), C0(0, 10), seg_addr(cmd->words.w1));
                break;
            case G_LOADBLOCK:
                gfx_dp_load_block(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTILE:
                gfx_dp_load_tile(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_SETTILE:
                gfx_dp_set_tile(C0(21, 3), C0(19, 2), C0(9, 9), C0(0, 9), C1(24, 3), C1(20, 4), C1(18, 2), C1(14, 4), C1(10, 4), C1(8, 2), C1(4, 4), C1(0, 4));
                break;
            case G_SETTILESIZE:
                gfx_dp_set_tile_size(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTLUT:
                gfx_dp_load_tlut(C1(24, 3), C1(14, 10));
                break;
            case G_SETENVCOLOR:
                gfx_dp_set_env_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETPRIMCOLOR:
                gfx_dp_set_prim_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETFOGCOLOR:
                gfx_dp_set_fog_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETPRIMDEPTH:
                break;
            case G_SETFILLCOLOR:
                gfx_dp_set_fill_color(cmd->words.w1);
                break;
            case G_SETCOMBINE: {
                uint32_t a0 = C0(20, 4), b0 = C1(28, 4), c0 = C0(15, 5), d0 = C1(15, 3);
                uint32_t a1 = C0(5, 4),  b1 = C1(24, 4), c1 = C0(0, 5),  d1 = C1(6, 3);
                uint32_t Aa0 = C0(12, 3), Ab0 = C1(12, 3), Ac0 = C0(9, 3), Ad0 = C1(9, 3);
                uint32_t Aa1 = C1(21, 3), Ab1 = C1(3, 3),  Ac1 = C1(18, 3), Ad1 = C1(0, 3);
                bool is_2cyc = (a0 != a1 || b0 != b1 || c0 != c1 || d0 != d1 ||
                                Aa0 != Aa1 || Ab0 != Ab1 || Ac0 != Ac1 || Ad0 != Ad1);
                s_double_texel0_shade = false;
                uint32_t rgb_final = color_comb(a0, b0, c0, d0);
                uint32_t alp_final = color_comb(Aa0, Ab0, Ac0, Ad0);
                if (is_2cyc) {
                    s_cycle2_mult_shade = (a1 == 0 && b1 == 15 && c1 == 4 && d1 == 7);
                    s_texel_mult_sa_shade = ((a0 == 1 || a0 == 4) && b0 == 15 && c0 == 11 && d0 == 7 && a1 == 0 && b1 == 15 && (c1 == 4 || c1 == 2) && d1 == 7);
                    s_mix_cycle2_shade = (a0 == 1 && b0 == 3 && c0 == 11 && d0 == 3 && a1 == 0 && b1 == 15 && c1 == 4 && d1 == 7);
                    if (c0 == 11 && b0 == 15 && (a0 == 1 || a0 == 4)) {
                        if (a1 == 0 && c1 == 2) {
                            rgb_final = color_comb(1, 15, 11, 7);
                        } else {
                            rgb_final = color_comb(a0, b0, 11, d0);
                        }
                    } else if (c0 == 11 && b0 == 15 && a0 == 3) {
                        rgb_final = color_comb(3, 15, 11, 7);
                    } else if (a0 == 15 && b0 == 15 && c0 == 31) {
                        // Cycle 0 is pass-through (0,0,0,D0): substitute COMBINED (0) in cycle 1 with D0
                        if (a1 == 0) a1 = d0;
                        if (b1 == 0) b1 = d0;
                        if (c1 == 0) c1 = d0;
                        if (d1 == 0) d1 = d0;
                        rgb_final = color_comb(a1, b1, c1, d1);
                    } else if (d1 == 0 && (a1 == 2 || a1 == 3 || a1 == 15)) {
                        s_double_texel0_shade = (a0 == 1 && b0 == 15 && c0 == 4 && d0 == 7 && a1 == 2 && b1 == 15 && c1 == 4 && d1 == 0);
                        rgb_final = color_comb(a0, b0, c0, d0);
                    } else if (a1 == 0 && b1 == 15 && d1 == 7 && b0 == 15 && d0 == 7) {
                        rgb_final = color_comb(a0, 15, (c1 == 2) ? c0 : c1, 7);
                    }
                    if (Aa0 == 7 && Ab0 == 7 && Ac0 == 7) {
                        if (Aa1 == 0) Aa1 = Ad0;
                        if (Ab1 == 0) Ab1 = Ad0;
                        if (Ac1 == 0) Ac1 = Ad0;
                        if (Ad1 == 0) Ad1 = Ad0;
                        alp_final = color_comb(Aa1, Ab1, Ac1, Ad1);
                    } else if (Aa1 == 7 && Ab1 == 7 && Ac1 == 7 && Ad1 != 0) {
                        alp_final = color_comb(7, 7, 7, Ad1);
                    }
                }
                gfx_dp_set_combine_mode(rgb_final, alp_final);
                break;
            }
            // G_SETPRIMCOLOR, G_CCMUX_PRIMITIVE, G_ACMUX_PRIMITIVE, is used by Goddard
            // G_CCMUX_TEXEL1, LOD_FRACTION is used in Bowser room 1
            case G_TEXRECT:
            case G_TEXRECTFLIP:
            {
                int32_t lrx, lry, tile, ulx, uly;
                uint32_t uls, ult, dsdx, dtdy;
#ifdef F3DEX_GBI_2E
                lrx = (int32_t)(C0(0, 24) << 8) >> 8;
                lry = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                ulx = (int32_t)(C0(0, 24) << 8) >> 8;
                uly = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                uls = C0(16, 16);
                ult = C0(0, 16);
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
#else
                lrx = C0(12, 12);
                lry = C0(0, 12);
                tile = C1(24, 3);
                ulx = C1(12, 12);
                uly = C1(0, 12);
                ++cmd;
                uls = C1(16, 16);
                ult = C1(0, 16);
                ++cmd;
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
#endif
                gfx_dp_texture_rectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, opcode == G_TEXRECTFLIP);
                break;
            }
            case G_FILLRECT:
#ifdef F3DEX_GBI_2E
            {
                int32_t lrx, lry, ulx, uly;
                lrx = (int32_t)(C0(0, 24) << 8) >> 8;
                lry = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                ulx = (int32_t)(C0(0, 24) << 8) >> 8;
                uly = (int32_t)(C1(0, 24) << 8) >> 8;
                gfx_dp_fill_rectangle(ulx, uly, lrx, lry);
                break;
            }
#else
                gfx_dp_fill_rectangle(C1(12, 12), C1(0, 12), C0(12, 12), C0(0, 12));
                break;
#endif
            case G_SETSCISSOR:
                gfx_dp_set_scissor(C1(24, 2), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_SETZIMG:
                gfx_dp_set_z_image(seg_addr(cmd->words.w1));
                break;
            case G_SETCIMG:
                gfx_dp_set_color_image(C0(21, 3), C0(19, 2), C0(0, 11), seg_addr(cmd->words.w1));
                break;
        }
        ++cmd;
    }
}

static void gfx_sp_reset() {
    rsp.modelview_matrix_stack_size = 1;
    rsp.current_num_lights = 2;
    rsp.lights_changed = true;
}

void gfx_get_dimensions(uint32_t *width, uint32_t *height) {
    gfx_wapi->get_dimensions(width, height);
}

void gfx_init(struct GfxWindowManagerAPI *wapi, struct GfxRenderingAPI *rapi, const char *window_title) {
    gfx_wapi = wapi;
    gfx_rapi = rapi;
    gfx_wapi->init(window_title);
    gfx_rapi->init();
    
    // Used in the 120 star TAS
    static uint32_t precomp_shaders[] = {
        0x01200200,
        0x00000045,
        0x00000200,
        0x01200a00,
        0x00000a00,
        0x01a00045,
        0x00000551,
        0x01045045,
        0x05a00a00,
        0x01200045,
        0x05045045,
        0x01045a00,
        0x01a00a00,
        0x0000038d,
        0x01081081,
        0x0120038d,
        0x03200045,
        0x03200a00,
        0x01a00a6f,
        0x01141045,
        0x07a00a00,
        0x05200200,
        0x03200200,
        0x09200200,
        0x0920038d,
        0x09200045
    };

    for (size_t i = 0; i < sizeof(precomp_shaders) / sizeof(uint32_t); i++)
        gfx_lookup_or_create_shader_program(precomp_shaders[i]);
}

#ifdef EXTERNAL_DATA
void gfx_precache_textures(void) {
    // preload all textures
    fs_walk(FS_TEXTUREDIR, preload_texture, NULL, true);
}
#endif

struct GfxRenderingAPI *gfx_get_current_rendering_api(void) {
    return gfx_rapi;
}

void gfx_start_frame(void) {
    gfx_wapi->handle_events();
    gfx_wapi->get_dimensions(&gfx_current_dimensions.width, &gfx_current_dimensions.height);
    if (gfx_current_dimensions.height == 0) {
        // Avoid division by zero
        gfx_current_dimensions.height = 1;
    }
    gfx_current_dimensions.aspect_ratio = (float)gfx_current_dimensions.width / (float)gfx_current_dimensions.height;
}

static int g_dl_dbg_cnt = 0;
void gfx_run(Gfx *commands) {
    g_dl_dbg_cnt = 0;
    g_dbg_frame++;
    AddVectoredExceptionHandler(1, crash_handler);
    gfx_sp_reset();
    
    //puts("New frame");
    
    if (!gfx_wapi->start_frame()) {
        dropped_frame = true;
        return;
    }
    dropped_frame = false;
    
    double t0 = gfx_wapi->get_time();
    gfx_rapi->start_frame();
    gfx_run_dl(commands);
    gfx_flush();
    double t1 = gfx_wapi->get_time();
    //printf("Process %f %f\n", t1, t1 - t0);
    gfx_rapi->end_frame();
    gfx_wapi->swap_buffers_begin();
}

void gfx_end_frame(void) {
    if (!dropped_frame) {
        gfx_rapi->finish_render();
        gfx_wapi->swap_buffers_end();
    }
}

void gfx_shutdown(void) {
    if (gfx_rapi) {
        if (gfx_rapi->shutdown) gfx_rapi->shutdown();
        gfx_rapi = NULL;
    }
    if (gfx_wapi) {
        if (gfx_wapi->shutdown) gfx_wapi->shutdown();
        gfx_wapi = NULL;
    }
}
