#ifndef EMPATHY_ENGINE_H
#define EMPATHY_ENGINE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define EMP_ENGINE_NAME    "Empathy 2D Engine"
#define EMP_ENGINE_VERSION "3.0.0"

typedef struct EmpSprite {
    int w;
    int h;
    uint32_t *pixels; /* 0xAARRGGBB (little-endian BGRA) */
} EmpSprite;

typedef struct EmpInput {
    bool left;
    bool right;
    bool jump;
    bool down;
    bool left_pressed;
    bool right_pressed;
    bool up_pressed;
    bool down_pressed;
    bool jump_pressed;
    bool shoot_pressed;
    bool p2_left;
    bool p2_right;
    bool p2_jump;
    bool p2_jump_pressed;
    bool p2_shoot_pressed;
    bool tab_pressed;
    bool enter_pressed;
    bool restart_pressed;
    bool mute_pressed;
    bool golden_pressed;
    bool boss_rush_pressed;
    bool backspace_pressed;
    bool pause_pressed;
    bool escape_pressed;
    char typed_char;
    int last_vk_pressed;
    int mouse_x;
    int mouse_y;
    bool mouse_left;
    bool mouse_right;
    bool mouse_left_pressed;
} EmpInput;

typedef struct EmpSpring {
    float val;
    float vel;
} EmpSpring;

typedef enum EmpSfxId {
    EMP_SFX_JUMP = 0,
    EMP_SFX_BOING,
    EMP_SFX_LAND,
    EMP_SFX_COIN,
    EMP_SFX_SQUISH,
    EMP_SFX_BONK,
    EMP_SFX_STAR,
    EMP_SFX_HURT,
    EMP_SFX_WIN,
    EMP_SFX_SHOOT,
    EMP_SFX_POWERUP,
    EMP_SFX_COUNT
} EmpSfxId;

typedef struct EmpEngine {
    int width;
    int height;
    uint32_t *framebuffer; /* width * height, 0xAARRGGBB */
    float cam_x;
    float cam_y;
    float time;
    bool running;
    bool muted;
    int music_vol; /* 0..100 */
    int sfx_vol;   /* 0..100 */
    int key_left;
    int key_right;
    int key_jump;
    int key_shoot;
    int key_down;
    EmpInput input;
    char base_dir[512];
} EmpEngine;

typedef struct EmpCallbacks {
    bool (*on_init)(EmpEngine *eng, void *user);
    void (*on_update)(EmpEngine *eng, float dt, void *user);
    void (*on_render)(EmpEngine *eng, void *user);
    void (*on_shutdown)(EmpEngine *eng, void *user);
} EmpCallbacks;

/* Asset Loading (32-bit RGBA TGA Sprites) */
bool emp_load_sprite(const EmpEngine *eng, const char *rel_path, EmpSprite *out);
void emp_free_sprite(EmpSprite *spr);

/* 2D Sprite Renderer */
void emp_clear_gradient(EmpEngine *eng, uint32_t top_argb, uint32_t bot_argb);
void emp_draw_rect_alpha(EmpEngine *eng, int x, int y, int w, int h, uint32_t argb);
void emp_draw_sprite(EmpEngine *eng, const EmpSprite *spr, float x, float y, bool flip_x);
void emp_draw_sprite_world(EmpEngine *eng, const EmpSprite *spr, float wx, float wy, bool flip_x);
void emp_draw_sprite_scaled_world(
    EmpEngine *eng, const EmpSprite *spr,
    float world_cx, float world_bottom_y,
    float scale_x, float scale_y,
    bool flip_x, uint8_t alpha
);
void emp_draw_sprite_tiled_world(
    EmpEngine *eng, const EmpSprite *spr,
    float wx, float wy, float w, float h
);
void emp_draw_text(
    EmpEngine *eng, const EmpSprite *font_atlas,
    const char *text, int x, int y, int scale
);
void emp_draw_text_centered(
    EmpEngine *eng, const EmpSprite *font_atlas,
    const char *text, int cx, int y, int scale
);

/* Physics & Math Utilities */
void emp_spring_step(EmpSpring *s, float target, float stiffness, float damping, float dt);
bool emp_aabb_overlap(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh);

/* Audio (implemented by platform backend) */
void emp_audio_init(void);
void emp_audio_shutdown(void);
void emp_play_sfx(EmpEngine *eng, EmpSfxId id);
void emp_set_music_track(int track_id);

/* Clipboard, Network, UPnP & Mods (implemented by platform backend) */
bool emp_set_clipboard(const char *text);
bool emp_get_clipboard(char *out, int max_len);
bool emp_http_get(const char *url, char *out, int max_len);
bool emp_upnp_forward(uint16_t port, char *out_ext_ip, int ip_len, char *out_status, int st_len);
bool emp_net_host(uint16_t port);
bool emp_net_join(const char *ip, uint16_t port);
void emp_net_close(void);
bool emp_net_send(const void *data, int len);
int  emp_net_recv(void *data, int max_len);
bool emp_net_active(void);
int  emp_list_mods(const EmpEngine *eng, char names[8][64]);

/* Framebuffer Export (for headless testing & screenshots) */
bool emp_save_framebuffer_tga(const EmpEngine *eng, const char *path);

/* Platform Main Loop */
int emp_run(EmpEngine *eng, const char *title, int width, int height, EmpCallbacks cb, void *user);

#endif /* EMPATHY_ENGINE_H */
