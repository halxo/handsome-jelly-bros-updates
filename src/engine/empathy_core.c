#include "empathy.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

static inline uint32_t blend_pixel(uint32_t dst, uint32_t src, uint8_t extra_alpha) {
    uint32_t sa = ((src >> 24) & 0xFF);
    if (extra_alpha < 255) {
        sa = (sa * extra_alpha) >> 8;
    }
    if (sa == 0) return dst;
    if (sa == 255) return 0xFF000000u | (src & 0x00FFFFFFu);

    uint32_t inv = 255 - sa;
    uint32_t sr = (src >> 16) & 0xFF;
    uint32_t sg = (src >> 8)  & 0xFF;
    uint32_t sb =  src        & 0xFF;

    uint32_t dr = (dst >> 16) & 0xFF;
    uint32_t dg = (dst >> 8)  & 0xFF;
    uint32_t db =  dst        & 0xFF;

    uint32_t r = (sr * sa + dr * inv) >> 8;
    uint32_t g = (sg * sa + dg * inv) >> 8;
    uint32_t b = (sb * sa + db * inv) >> 8;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

bool emp_load_sprite(const EmpEngine *eng, const char *rel_path, EmpSprite *out) {
    memset(out, 0, sizeof(*out));
    char full[1024];
    if (eng && eng->base_dir[0] != '\0') {
        snprintf(full, sizeof(full), "%s/%s", eng->base_dir, rel_path);
    } else {
        snprintf(full, sizeof(full), "%s", rel_path);
    }

    FILE *f = fopen(full, "rb");
    if (!f) {
        /* Fallback to relative path directly */
        f = fopen(rel_path, "rb");
        if (!f) return false;
    }

    uint8_t hdr[18];
    if (fread(hdr, 1, 18, f) != 18) {
        fclose(f);
        return false;
    }

    uint8_t id_len = hdr[0];
    uint8_t img_type = hdr[2];
    int w = (int)hdr[12] | ((int)hdr[13] << 8);
    int h = (int)hdr[14] | ((int)hdr[15] << 8);
    uint8_t bpp = hdr[16];
    uint8_t desc = hdr[17];

    if (img_type != 2 || bpp != 32 || w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        fclose(f);
        return false;
    }
    if (id_len > 0) fseek(f, id_len, SEEK_CUR);

    size_t count = (size_t)w * (size_t)h;
    uint32_t *pix = (uint32_t *)malloc(count * sizeof(uint32_t));
    if (!pix) {
        fclose(f);
        return false;
    }

    bool top_left = (desc & 0x20) != 0;
    if (top_left) {
        if (fread(pix, 4, count, f) != count) {
            free(pix);
            fclose(f);
            return false;
        }
    } else {
        for (int y = h - 1; y >= 0; y--) {
            if (fread(pix + (size_t)y * (size_t)w, 4, (size_t)w, f) != (size_t)w) {
                free(pix);
                fclose(f);
                return false;
            }
        }
    }
    fclose(f);

    out->w = w;
    out->h = h;
    out->pixels = pix;
    return true;
}

void emp_free_sprite(EmpSprite *spr) {
    if (spr && spr->pixels) {
        free(spr->pixels);
        spr->pixels = NULL;
        spr->w = 0;
        spr->h = 0;
    }
}

void emp_clear_gradient(EmpEngine *eng, uint32_t top_argb, uint32_t bot_argb) {
    int tr = (top_argb >> 16) & 0xFF, tg = (top_argb >> 8) & 0xFF, tb = top_argb & 0xFF;
    int br = (bot_argb >> 16) & 0xFF, bg = (bot_argb >> 8) & 0xFF, bb = bot_argb & 0xFF;
    int h = eng->height;
    int w = eng->width;

    for (int y = 0; y < h; y++) {
        int r = tr + ((br - tr) * y) / (h - 1);
        int g = tg + ((bg - tg) * y) / (h - 1);
        int b = tb + ((bb - tb) * y) / (h - 1);
        uint32_t col = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        uint32_t *row = eng->framebuffer + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) row[x] = col;
    }
}

void emp_draw_rect_alpha(EmpEngine *eng, int x, int y, int w, int h, uint32_t argb) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > eng->width ? eng->width : x + w;
    int y1 = y + h > eng->height ? eng->height : y + h;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = eng->framebuffer + (size_t)py * (size_t)eng->width;
        for (int px = x0; px < x1; px++) {
            row[px] = blend_pixel(row[px], argb, 255);
        }
    }
}

void emp_draw_sprite(EmpEngine *eng, const EmpSprite *spr, float x, float y, bool flip_x) {
    if (!spr || !spr->pixels) return;
    int ix = (int)floorf(x);
    int iy = (int)floorf(y);

    int sx0 = ix < 0 ? -ix : 0;
    int sy0 = iy < 0 ? -iy : 0;
    int sx1 = ix + spr->w > eng->width ? eng->width - ix : spr->w;
    int sy1 = iy + spr->h > eng->height ? eng->height - iy : spr->h;
    if (sx0 >= sx1 || sy0 >= sy1) return;

    for (int sy = sy0; sy < sy1; sy++) {
        uint32_t *dst_row = eng->framebuffer + (size_t)(iy + sy) * (size_t)eng->width;
        const uint32_t *src_row = spr->pixels + (size_t)sy * (size_t)spr->w;
        for (int sx = sx0; sx < sx1; sx++) {
            int sample_x = flip_x ? (spr->w - 1 - sx) : sx;
            uint32_t p = src_row[sample_x];
            if ((p >> 24) != 0) {
                dst_row[ix + sx] = blend_pixel(dst_row[ix + sx], p, 255);
            }
        }
    }
}

void emp_draw_sprite_world(EmpEngine *eng, const EmpSprite *spr, float wx, float wy, bool flip_x) {
    emp_draw_sprite(eng, spr, wx - eng->cam_x, wy - eng->cam_y, flip_x);
}

void emp_draw_sprite_scaled_world(
    EmpEngine *eng, const EmpSprite *spr,
    float world_cx, float world_bottom_y,
    float scale_x, float scale_y,
    bool flip_x, uint8_t alpha
) {
    if (!spr || !spr->pixels || alpha == 0) return;
    if (scale_x <= 0.05f || scale_y <= 0.05f) return;

    int dw = (int)roundf((float)spr->w * scale_x);
    int dh = (int)roundf((float)spr->h * scale_y);
    if (dw <= 0 || dh <= 0) return;

    int dx0 = (int)roundf((world_cx - eng->cam_x) - (float)dw * 0.5f);
    int dy0 = (int)roundf((world_bottom_y - eng->cam_y) - (float)dh);

    int cx0 = dx0 < 0 ? 0 : dx0;
    int cy0 = dy0 < 0 ? 0 : dy0;
    int cx1 = dx0 + dw > eng->width ? eng->width : dx0 + dw;
    int cy1 = dy0 + dh > eng->height ? eng->height : dy0 + dh;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    for (int py = cy0; py < cy1; py++) {
        int sy = ((py - dy0) * spr->h) / dh;
        if (sy < 0) sy = 0;
        if (sy >= spr->h) sy = spr->h - 1;
        const uint32_t *src_row = spr->pixels + (size_t)sy * (size_t)spr->w;
        uint32_t *dst_row = eng->framebuffer + (size_t)py * (size_t)eng->width;

        for (int px = cx0; px < cx1; px++) {
            int sx = ((px - dx0) * spr->w) / dw;
            if (sx < 0) sx = 0;
            if (sx >= spr->w) sx = spr->w - 1;
            if (flip_x) sx = spr->w - 1 - sx;
            uint32_t p = src_row[sx];
            if ((p >> 24) != 0) {
                dst_row[px] = blend_pixel(dst_row[px], p, alpha);
            }
        }
    }
}

void emp_draw_sprite_tiled_world(
    EmpEngine *eng, const EmpSprite *spr,
    float wx, float wy, float w, float h
) {
    if (!spr || !spr->pixels) return;
    int x0 = (int)floorf(wx - eng->cam_x);
    int y0 = (int)floorf(wy - eng->cam_y);
    int iw = (int)roundf(w);
    int ih = (int)roundf(h);

    int cx0 = x0 < 0 ? 0 : x0;
    int cy0 = y0 < 0 ? 0 : y0;
    int cx1 = x0 + iw > eng->width ? eng->width : x0 + iw;
    int cy1 = y0 + ih > eng->height ? eng->height : y0 + ih;
    if (cx0 >= cx1 || cy0 >= cy1) return;

    for (int py = cy0; py < cy1; py++) {
        int ly = py - y0;
        int sy = ly % spr->h;
        const uint32_t *src_row = spr->pixels + (size_t)sy * (size_t)spr->w;
        uint32_t *dst_row = eng->framebuffer + (size_t)py * (size_t)eng->width;
        for (int px = cx0; px < cx1; px++) {
            int lx = px - x0;
            int sx = lx % spr->w;
            uint32_t p = src_row[sx];
            if ((p >> 24) != 0) {
                dst_row[px] = blend_pixel(dst_row[px], p, 255);
            }
        }
    }
}

void emp_draw_text(
    EmpEngine *eng, const EmpSprite *font_atlas,
    const char *text, int x, int y, int scale
) {
    if (!font_atlas || !font_atlas->pixels || !text) return;
    if (scale < 1) scale = 1;
    int cell = 16;
    int adv = 12 * scale;
    int cur_x = x;

    for (const char *p = text; *p; p++) {
        int ch = toupper((unsigned char)*p);
        if (ch < 32 || ch > 95) ch = '?';
        int idx = ch - 32;
        int gx = (idx % 16) * cell;
        int gy = (idx / 16) * cell;

        for (int sy = 0; sy < cell; sy++) {
            const uint32_t *src_row = font_atlas->pixels + (size_t)(gy + sy) * (size_t)font_atlas->w;
            for (int sx = 0; sx < cell; sx++) {
                uint32_t pix = src_row[gx + sx];
                if ((pix >> 24) == 0) continue;
                for (int oy = 0; oy < scale; oy++) {
                    int dy = y + sy * scale + oy;
                    if (dy < 0 || dy >= eng->height) continue;
                    uint32_t *dst_row = eng->framebuffer + (size_t)dy * (size_t)eng->width;
                    for (int ox = 0; ox < scale; ox++) {
                        int dx = cur_x + sx * scale + ox;
                        if (dx < 0 || dx >= eng->width) continue;
                        dst_row[dx] = blend_pixel(dst_row[dx], pix, 255);
                    }
                }
            }
        }
        cur_x += adv;
    }
}

void emp_draw_text_centered(
    EmpEngine *eng, const EmpSprite *font_atlas,
    const char *text, int cx, int y, int scale
) {
    if (!text) return;
    int len = (int)strlen(text);
    int total_w = len * 12 * (scale < 1 ? 1 : scale);
    emp_draw_text(eng, font_atlas, text, cx - total_w / 2, y, scale);
}

void emp_spring_step(EmpSpring *s, float target, float stiffness, float damping, float dt) {
    float acc = (target - s->val) * stiffness - s->vel * damping;
    s->vel += acc * dt;
    s->val += s->vel * dt;
}

bool emp_aabb_overlap(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

bool emp_save_framebuffer_tga(const EmpEngine *eng, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    uint8_t hdr[18] = {0};
    hdr[2] = 2;
    hdr[12] = (uint8_t)(eng->width & 0xFF);
    hdr[13] = (uint8_t)((eng->width >> 8) & 0xFF);
    hdr[14] = (uint8_t)(eng->height & 0xFF);
    hdr[15] = (uint8_t)((eng->height >> 8) & 0xFF);
    hdr[16] = 32;
    hdr[17] = 0x28;
    fwrite(hdr, 1, 18, f);
    fwrite(eng->framebuffer, 4, (size_t)eng->width * (size_t)eng->height, f);
    fclose(f);
    return true;
}
