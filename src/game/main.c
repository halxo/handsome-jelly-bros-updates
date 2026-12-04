#include "../engine/empathy.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

#define VIEW_W 960
#define VIEW_H 540
#define TOTAL_LEVELS  100
#define MAX_PLATFORMS 64
#define MAX_COINS     128
#define MAX_ENEMIES   32
#define MAX_PARTICLES 128
#define MAX_POPUPS    32

typedef enum TileStyle {
    TILE_LIME = 0,
    TILE_STRAWBERRY,
    TILE_BLUEBERRY,
    TILE_MANGO,
    TILE_BOUNCE,
    TILE_QBLOCK,
    TILE_USED,
    TILE_MOVING,
    TILE_CRUMBLE,
    TILE_ICE,
    TILE_RHYTHM
} TileStyle;

typedef enum RewardType {
    REWARD_NONE = 0,
    REWARD_COINS,
    REWARD_STAR,
    REWARD_BOOTS,
    REWARD_BLASTER,
    REWARD_WINGS
} RewardType;

typedef enum EnemyType {
    ENEMY_PATROL = 0,
    ENEMY_HOPPER,
    ENEMY_BOSS,
    ENEMY_SPIKY,
    ENEMY_DRONE,
    ENEMY_LAVA,
    ENEMY_SHIELD
} EnemyType;

typedef enum GameMode {
    MODE_TITLE = 0,
    MODE_PLAYING,
    MODE_LEVEL_CLEAR,
    MODE_GAME_OVER,
    MODE_VICTORY,
    MODE_PERMIT_LOCKED,
    MODE_DLC_MENU,
    MODE_REDEEM_MENU,
    MODE_PAUSED,
    MODE_WORLD_MAP,
    MODE_EDITOR,
    MODE_TROPHIES,
    MODE_SHOP,
    MODE_COMMUNITY,
    MODE_CONTROLS,
    MODE_KEYBINDS,
    MODE_ONLINE,
    MODE_PROC_GEN,
    MODE_ROGUELITE_DRAFT,
    MODE_CODEX,
    MODE_ARCADE,
    MODE_JUKEBOX,
    MODE_MODS,
    MODE_BOSS_MAKER
} GameMode;

#define TOTAL_MEGA_LEVELS 2500
#define MAX_SHOTS 16
#define MAX_WEATHER 28
#define MAX_GHOST_FRAMES 1800
#define ED_COLS 60
#define ED_ROWS 12

typedef struct Platform {
    float x, y, w, h;
    float base_x, base_y;
    float move_dx, move_dy, move_phase;
    float crumble_timer;
    bool crumbling, broken;
    TileStyle style;
    RewardType reward;
    bool used;
    EmpSpring jelly;
} Platform;

typedef struct Coin {
    float x, y;
    float phase;
    bool collected;
} Coin;

typedef struct Enemy {
    EnemyType type;
    float x, y, w, h;
    float vx, vy;
    float min_x, max_x;
    int hp, max_hp;
    bool dead;
    float squish_timer;
    float hurt_flash;
    float phase;
    float attack_timer;
} Enemy;

typedef struct Shockwave {
    float x, y, vx;
    float life;
} Shockwave;

typedef struct PickleShot {
    float x, y, vx, vy;
    float life;
} PickleShot;

typedef struct WeatherFlake {
    float x, y, vx, vy, phase;
} WeatherFlake;

typedef struct GhostFrame {
    float x, y;
    int facing;
    bool active;
} GhostFrame;

typedef struct Particle {
    float x, y, vx, vy;
    float life, max_life;
    int sprite_idx;
} Particle;

typedef struct Popup {
    float x, y, vy, life;
    char text[40];
} Popup;

typedef struct Player {
    float x, y, w, h;
    float vx, vy;
    int facing;
    bool grounded;
    float coyote;
    float jump_buf;
    EmpSpring sx;
    EmpSpring sy;
    float invuln;
    float star;
    float walk_phase;
    bool has_boots;
    bool has_blaster;
    float shoot_cd;
    int air_jumps;
    bool in_bubble;
    float bubble_timer;
} Player;

typedef struct SpriteBank {
    EmpSprite hero_idle, hero_run1, hero_run2, hero_jump, hero_star, hero_shades;
    EmpSprite skin_cyber, skin_ninja, skin_astro, skin_crown;
    EmpSprite p2_idle, p2_run1, p2_run2, p2_jump, p2_bubble;
    EmpSprite npc_mayor, npc_chef;
    EmpSprite pet_pickle, pet_fairy, pet_pup;
    EmpSprite kart_jelly;
    EmpSprite emp_patrol[2], emp_hopper[2], emp_boss[2], emp_spiky[2], emp_drone[2], emp_lava[2], emp_shield[2], emp_squished;
    EmpSprite badge_empathy, badge_boss;
    EmpSprite coin[4];
    EmpSprite tile[11];
    EmpSprite tile_rhythm_off;
    EmpSprite cloud, hill;
    EmpSprite flag_pole, flag_banner[2];
    EmpSprite heart_full, heart_empty;
    EmpSprite particle[4];
    EmpSprite jelly_shockwave, boot_powerup, checkpoint_off, checkpoint_on;
    EmpSprite pickle_blaster, pickle_shot, wings_powerup, star_powerup, magnet_powerup;
    EmpSprite warp_pipe, trophy_gold, map_node, map_node_done, weather_flake;
    EmpSprite font_atlas;
    EmpSprite title_banner;
} SpriteBank;

#define MAX_SHOCKWAVES 16
#define SHOP_MAGNET        (1u << 0)
#define SHOP_EXTRA_HEART   (1u << 1)
#define SHOP_TRIPLE_JUMP   (1u << 2)
#define SHOP_RAPID_BLASTER (1u << 3)
#define SHOP_GOLD_TRAIL    (1u << 4)

typedef struct NetPacket {
    uint32_t magic;
    float x, y, vx;
    int32_t facing, score, mode_tag;
} NetPacket;

typedef struct CommunityEntry {
    char title[48];
    char author[24];
    char code[ED_COLS * ED_ROWS + 16];
} CommunityEntry;

typedef struct GameState {
    SpriteBank spr;
    GameMode mode;
    int level_idx; /* 0..99 or 0..2499 in Mega Mode */
    int hearts;
    int coins_collected;
    int empathy_defeated;
    int score;

    bool dlc_unlocked;
    int hero_skin; /* 0..6 (Classic, Golden, Shades, Cyber, Ninja, Astro, Crown) */
    bool speedrun_mode;
    float speedrun_timer;
    bool endless_mode;
    int endless_wave;
    bool mega_mode;
    int mega_max_level;
    int mega_selected;
    bool coop_mode;
    bool daily_mode;
    bool boss_rush_mode;
    int boss_rush_wave;
    float boss_rush_timer;
    bool in_sublevel;
    float sub_return_x, sub_return_y;
    int sub_return_idx;
    int bank_coins;
    uint32_t shop_flags;
    uint32_t trophies_mask;
    float credits_scroll;
    int64_t unlock_epoch;
    char permit_code[64];
    char permit_tier[32];

    /* 25-DLC Expansion State */
    int dlc_tier;       /* 0..4 */
    int story_act;      /* 0=none, 1..4 */
    bool dialogue_active;
    int dialogue_speaker; /* 0=Mayor Pickle, 1=Chef Berry */
    char dialogue_text[96];
    int codex_page;

    /* Online UPnP Multiplayer */
    bool online_active;
    bool online_is_host;
    int online_gamemode; /* 0=Co-Op, 1=PvP Race, 2=Arena */
    char online_ip[48];
    int online_ip_len;
    uint16_t online_port;
    char upnp_ext_ip[48];
    char upnp_status[64];
    float net_peer_x, net_peer_y;
    int net_peer_facing, net_peer_score;
    bool net_peer_seen;

    /* Procedural Generator & Roguelite */
    int pg_seed, pg_biome, pg_diff, pg_vert, pg_dens, pg_mutator;
    bool pg_blender;
    bool roguelite_mode;
    int roguelite_floor;
    bool weekly_mode;
    bool kart_mode;
    bool rhythm_mode;
    bool wall_jump_enabled;
    int pet_id; /* 0=none, 1=Mini Pickle, 2=Coin Fairy, 3=Shield Pup */
    float pet_x, pet_y, pet_cd;
    bool pet_shield_ready;

    /* Arcade, Jukebox, Boss Maker, Mods */
    int arcade_game; /* 0=Flappy, 1=Invaders, 2=Pachinko */
    float arc_x, arc_y, arc_vy, arc_tx, arc_ty;
    int arc_score;
    int jukebox_track;
    int custom_boss_hp, custom_boss_spd;
    char mod_names[8][64];
    int mod_count;
    int mod_selected;

    int menu_cursor;
    int dlc_cursor;
    int pause_cursor;
    int world_cursor;
    int trophy_cursor;
    int shop_cursor;
    int comm_cursor;
    int keybind_cursor;
    int keybind_wait; /* -1 = none, 0..4 = rebinding */
    GameMode prev_menu;
    char code_input[48];
    int code_len;
    char code_msg[80];

    CommunityEntry comm_levels[4];
    int comm_count;
    bool comm_fetched;
    char comm_status[64];

    int max_unlocked_level;
    int selected_level;
    int best_score;
    uint8_t level_stars[TOTAL_LEVELS];
    bool level_took_hit;

    char level_name[64];
    uint32_t sky_top;
    uint32_t sky_bot;
    float level_width;
    float flag_x, flag_y;
    float shake_timer, shake_mag;

    bool has_checkpoint;
    bool checkpoint_active;
    float checkpoint_x, checkpoint_y;

    bool has_pipe;
    bool pipe_used;
    float pipe_x, pipe_y;

    bool boot_active;
    float boot_x, boot_y;
    RewardType boot_type;

    Platform platforms[MAX_PLATFORMS];
    int platform_count;
    Coin coins[MAX_COINS];
    int coin_count;
    Enemy enemies[MAX_ENEMIES];
    int enemy_count;
    Shockwave shockwaves[MAX_SHOCKWAVES];
    int shockwave_count;
    PickleShot shots[MAX_SHOTS];
    int shot_count;
    WeatherFlake weather[MAX_WEATHER];
    Particle particles[MAX_PARTICLES];
    int particle_count;
    Popup popups[MAX_POPUPS];
    int popup_count;

    GhostFrame ghost_best[MAX_GHOST_FRAMES];
    GhostFrame ghost_rec[MAX_GHOST_FRAMES];
    int ghost_best_len;
    int ghost_rec_len;
    int ghost_frame_idx;

    uint8_t editor_grid[ED_COLS][ED_ROWS];
    int ed_cx, ed_cy, ed_brush;
    bool ed_testing;
    char ed_msg[64];

    Player player;
    Player p2;
} GameState;

/* Deterministic PRNG for 100 levels */
static uint32_t lvl_rng(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static void add_platform(GameState *g, float x, float y, float w, float h, TileStyle style, RewardType rew) {
    if (g->platform_count >= MAX_PLATFORMS) return;
    Platform *p = &g->platforms[g->platform_count++];
    memset(p, 0, sizeof(*p));
    p->x = x; p->y = y; p->w = w; p->h = h;
    p->base_x = x; p->base_y = y;
    p->style = style;
    p->reward = rew;
}

static void add_coin(GameState *g, float x, float y) {
    if (g->coin_count >= MAX_COINS) return;
    Coin *c = &g->coins[g->coin_count++];
    c->x = x; c->y = y;
    c->phase = (float)g->coin_count * 0.6f;
    c->collected = false;
}

static bool ui_hit(const EmpEngine *eng, int x, int y, int w, int h) {
    return eng->input.mouse_x >= x && eng->input.mouse_x < x + w &&
           eng->input.mouse_y >= y && eng->input.mouse_y < y + h;
}

static void add_enemy(GameState *g, EnemyType type, float x, float y, float min_x, float max_x, float speed_mult) {
    if (g->enemy_count >= MAX_ENEMIES) return;
    Enemy *e = &g->enemies[g->enemy_count++];
    memset(e, 0, sizeof(*e));
    e->type = type;
    e->x = x; e->y = y;
    e->min_x = min_x; e->max_x = max_x;
    if (type == ENEMY_BOSS) {
        e->w = 92; e->h = 88;
        e->vx = 115.0f * speed_mult;
        e->hp = 3; e->max_hp = 3;
    } else if (type == ENEMY_HOPPER) {
        e->w = 46; e->h = 46;
        e->vx = 78.0f * speed_mult;
        e->hp = 1; e->max_hp = 1;
    } else if (type == ENEMY_DRONE) {
        e->w = 48; e->h = 44;
        e->vx = 105.0f * speed_mult;
        e->hp = 1; e->max_hp = 1;
    } else if (type == ENEMY_LAVA) {
        e->w = 46; e->h = 46;
        e->vx = 85.0f * speed_mult;
        e->hp = 1; e->max_hp = 1;
    } else if (type == ENEMY_SHIELD) {
        e->w = 48; e->h = 50;
        e->vx = 80.0f * speed_mult;
        e->hp = 2; e->max_hp = 2;
    } else {
        e->w = 46; e->h = 46;
        e->vx = 95.0f * speed_mult;
        e->hp = 1; e->max_hp = 1;
    }
    e->phase = (float)g->enemy_count * 1.1f;
}

static void spawn_particles(GameState *g, float x, float y, int sprite_idx, int count, float speed) {
    for (int i = 0; i < count; i++) {
        if (g->particle_count >= MAX_PARTICLES) break;
        Particle *pt = &g->particles[g->particle_count++];
        float a = ((float)(rand() % 628)) * 0.01f;
        float sp = (0.35f + ((float)(rand() % 65) * 0.01f)) * speed;
        pt->x = x; pt->y = y;
        pt->vx = cosf(a) * sp;
        pt->vy = sinf(a) * sp - 70.0f;
        pt->max_life = 0.45f + ((float)(rand() % 35) * 0.01f);
        pt->life = pt->max_life;
        pt->sprite_idx = sprite_idx;
    }
}

static void add_popup(GameState *g, float x, float y, const char *text) {
    if (g->popup_count >= MAX_POPUPS) return;
    Popup *pp = &g->popups[g->popup_count++];
    pp->x = x; pp->y = y; pp->vy = -52.0f; pp->life = 0.9f;
    snprintf(pp->text, sizeof(pp->text), "%s", text);
}

static void unlock_trophy(GameState *g, int id, const char *name) {
    if (id < 0 || id >= 12) return;
    if (!(g->trophies_mask & (1u << id))) {
        g->trophies_mask |= (1u << id);
        char msg[40];
        snprintf(msg, sizeof(msg), "TROPHY: %.28s", name);
        add_popup(g, g->player.x + 24.0f, g->player.y - 28.0f, msg);
    }
}

static void load_level(GameState *g, EmpEngine *eng, int idx) {
    if (idx < 0) idx = 0;
    if (g->mega_mode) {
        if (idx >= TOTAL_MEGA_LEVELS) idx = TOTAL_MEGA_LEVELS - 1;
    } else if (!g->endless_mode && idx >= TOTAL_LEVELS) {
        idx = TOTAL_LEVELS - 1;
    }

    g->level_idx = idx;
    g->platform_count = 0;
    g->coin_count = 0;
    g->enemy_count = 0;
    g->shockwave_count = 0;
    g->shot_count = 0;
    g->particle_count = 0;
    g->popup_count = 0;
    g->has_checkpoint = false;
    g->checkpoint_active = false;
    g->has_pipe = false;
    g->pipe_used = false;
    g->boot_active = false;
    g->level_took_hit = false;
    g->ghost_frame_idx = 0;
    g->ghost_rec_len = 0;
    g->shake_timer = 0.0f;
    eng->cam_x = 0;
    eng->cam_y = 0;

    static const uint32_t SKY_TOPS[5] = {
        0xFF7DD3FCu, 0xFFF59E0Bu, 0xFF1E1B4Bu, 0xFF7F1D1Du, 0xFF311042u
    };
    static const uint32_t SKY_BOTS[5] = {
        0xFFFEF08Au, 0xFFFDE68Au, 0xFF4C1D95u, 0xFFFCA5A5u, 0xFFF472B6u
    };
    static const char *WORLDS[5] = {
        "BERRY MEADOW", "MANGO CANYON", "NEON MIDNIGHT",
        "PICKLE FORTRESS", "EMPATHY CITADEL"
    };

    int world = (idx / 20) % 5;
    if (g->mega_mode) world = (idx / 5) % 5;
    if (g->daily_mode) world = (int)((time(NULL) / 86400) % 5);

    g->sky_top = SKY_TOPS[world];
    g->sky_bot = SKY_BOTS[world];
    if (g->daily_mode) {
        snprintf(g->level_name, sizeof(g->level_name), "DAILY CHALLENGE: %s", WORLDS[world]);
    } else if (g->endless_mode) {
        snprintf(g->level_name, sizeof(g->level_name), "ENDLESS WAVE %d", g->endless_wave);
    } else if (g->mega_mode) {
        snprintf(g->level_name, sizeof(g->level_name), "MEGA %d/%d: %s", idx + 1, TOTAL_MEGA_LEVELS, WORLDS[world]);
    } else {
        snprintf(g->level_name, sizeof(g->level_name), "W%d-%d: %s", world + 1, (idx % 20) + 1, WORLDS[world]);
    }

    uint32_t seed = g->daily_mode
        ? ((uint32_t)(time(NULL) / 86400) * 2654435761u + 999u)
        : (g->mega_mode
            ? ((uint32_t)(idx + 1) * 1664525u + 1013904223u)
            : ((uint32_t)(idx + 1) * 2654435761u + 1337u));
    float speed_mult = fminf(2.1f, 1.0f + (float)idx * (g->mega_mode ? 0.0012f : 0.008f));
    bool is_boss_level = ((idx + 1) % 10 == 0);
    bool is_mega_king = (!g->mega_mode && !g->endless_mode && idx == 99) || (g->mega_mode && idx == TOTAL_MEGA_LEVELS - 1);

    if (is_boss_level) emp_set_music_track(4);
    else emp_set_music_track(world < 4 ? world : 3);

    for (int w = 0; w < MAX_WEATHER; w++) {
        g->weather[w].x = (float)(rand() % VIEW_W);
        g->weather[w].y = (float)(rand() % VIEW_H);
        g->weather[w].vx = -20.0f - (float)(rand() % 30);
        g->weather[w].vy = 30.0f + (float)(rand() % 45);
        g->weather[w].phase = (float)w * 0.7f;
    }

    TileStyle ground_style = (TileStyle)(world % 4);
    TileStyle plat_styles[4] = { TILE_STRAWBERRY, TILE_BLUEBERRY, TILE_MANGO, TILE_LIME };

    float cur_x = 0.0f;
    float cur_y = 456.0f;
    add_platform(g, 0.0f, 456.0f, 432.0f, 96.0f, ground_style, REWARD_NONE);
    cur_x = 432.0f;

    int segments = 7 + (idx % 4);
    for (int s = 0; s < segments; s++) {
        uint32_t r = lvl_rng(&seed);
        float gap = 72.0f + (float)(r % 72);
        float next_x = cur_x + gap;

        int delta_step = (int)(lvl_rng(&seed) % 5) - 2;
        float next_y = cur_y + (float)delta_step * 42.0f;
        if (next_y < 240.0f) next_y = 240.0f;
        if (next_y > 456.0f) next_y = 456.0f;

        float pw = (float)(3 + (lvl_rng(&seed) % 4)) * 48.0f;
        bool make_bounce = (s % 3 == 1) && (next_y > 320.0f);
        bool make_moving = (!make_bounce && (idx >= 2 || g->mega_mode) && s == 3);
        bool make_crumble = (!make_bounce && !make_moving && (idx >= 4 || g->mega_mode) && s == 5);
        TileStyle st = make_bounce ? TILE_BOUNCE : (make_moving ? TILE_MOVING : (make_crumble ? TILE_CRUMBLE : plat_styles[(s + world) % 4]));
        float ph = make_bounce ? 32.0f : ((next_y >= 440.0f && !make_moving && !make_crumble) ? 96.0f : 48.0f);

        add_platform(g, next_x, next_y, pw, ph, st, REWARD_NONE);
        if (make_moving && g->platform_count > 0) {
            Platform *mp = &g->platforms[g->platform_count - 1];
            mp->move_dx = 54.0f;
            mp->move_dy = (idx % 2 == 0) ? 0.0f : 32.0f;
        }

        if (s == 1 && !make_bounce) {
            g->boot_active = true;
            g->boot_x = next_x + pw * 0.5f - 16.0f;
            g->boot_y = next_y - 42.0f;
            int pkind = (idx + s) % 4;
            g->boot_type = (pkind == 0) ? REWARD_BLASTER : ((pkind == 1) ? REWARD_WINGS : ((pkind == 2) ? REWARD_BOOTS : REWARD_STAR));
        }
        if (s == segments / 2) {
            g->has_checkpoint = true;
            g->checkpoint_x = next_x + pw * 0.5f - 16.0f;
            g->checkpoint_y = next_y - 64.0f;
        }
        if (!is_boss_level && ((idx + 1) % 5 == 0) && s == 2 && !make_bounce) {
            g->has_pipe = true;
            g->pipe_x = next_x + pw * 0.5f - 32.0f;
            g->pipe_y = next_y - 80.0f;
        }

        int ncoins = 2 + (int)(lvl_rng(&seed) % 3);
        for (int c = 0; c < ncoins; c++) {
            float cx = next_x + 32.0f + (float)c * 44.0f;
            if (cx < next_x + pw - 20.0f) {
                add_coin(g, cx, next_y - (make_bounce ? 96.0f : 44.0f));
            }
        }

        if (s % 2 == 0 && next_y >= 300.0f) {
            RewardType rew = (s == 2) ? REWARD_BLASTER : ((s == 4) ? REWARD_WINGS : ((s == 6) ? REWARD_STAR : REWARD_COINS));
            add_platform(g, next_x + pw * 0.5f - 24.0f, next_y - 118.0f, 48.0f, 48.0f, TILE_QBLOCK, rew);
        }

        if (!make_bounce && !make_moving && pw >= 192.0f && s != segments / 2) {
            uint32_t er = (lvl_rng(&seed) + (uint32_t)idx);
            EnemyType et = ENEMY_PATROL;
            float ey = next_y - 46.0f;
            if ((g->mega_mode || idx >= 1) && (er % 6 == 0)) { et = ENEMY_DRONE; ey = next_y - 120.0f; }
            else if ((g->mega_mode || idx >= 3) && (er % 6 == 1)) { et = ENEMY_LAVA; }
            else if ((g->mega_mode || idx >= 5) && (er % 6 == 2)) { et = ENEMY_SHIELD; ey = next_y - 50.0f; }
            else if ((g->mega_mode || idx >= 2) && (er % 6 == 3)) et = ENEMY_SPIKY;
            else if (er % 3 == 0) et = ENEMY_HOPPER;
            add_enemy(g, et, next_x + pw * 0.5f - 23.0f, ey,
                      next_x + 8.0f, next_x + pw - 8.0f, speed_mult);
        }

        cur_x = next_x + pw;
        cur_y = next_y;
    }

    float goal_x = cur_x + 88.0f;
    float goal_w = is_boss_level ? 768.0f : 432.0f;
    add_platform(g, goal_x, 456.0f, goal_w, 96.0f, ground_style, REWARD_NONE);
    add_coin(g, goal_x + 96.0f, 408.0f);
    add_coin(g, goal_x + 144.0f, 408.0f);

    if (is_boss_level) {
        add_enemy(g, ENEMY_BOSS, goal_x + 320.0f, 456.0f - 88.0f,
                  goal_x + 60.0f, goal_x + goal_w - 160.0f, speed_mult);
        if (g->enemy_count > 0) {
            int bhp = is_mega_king ? 6 : (3 + world);
            g->enemies[g->enemy_count - 1].hp = bhp;
            g->enemies[g->enemy_count - 1].max_hp = bhp;
        }
    } else if (idx > 0 || g->mega_mode) {
        add_enemy(g, ENEMY_PATROL, goal_x + 180.0f, 410.0f,
                  goal_x + 40.0f, goal_x + goal_w - 140.0f, speed_mult);
    }

    g->flag_x = goal_x + goal_w - 96.0f;
    g->flag_y = 456.0f;
    g->level_width = goal_x + goal_w + 48.0f;

    Player *p = &g->player;
    memset(p, 0, sizeof(*p));
    p->x = 76.0f; p->y = 340.0f;
    p->w = 48.0f; p->h = 54.0f;
    p->facing = 1;
    p->sx.val = 1.0f; p->sy.val = 1.0f;

    Player *p2 = &g->p2;
    memset(p2, 0, sizeof(*p2));
    p2->x = 32.0f; p2->y = 340.0f;
    p2->w = 48.0f; p2->h = 54.0f;
    p2->facing = 1;
    p2->sx.val = 1.0f; p2->sy.val = 1.0f;
}

static void load_sublevel(GameState *g, EmpEngine *eng) {
    g->in_sublevel = true;
    g->sub_return_x = g->player.x + 96.0f;
    g->sub_return_y = g->player.y - 40.0f;
    g->sub_return_idx = g->level_idx;

    g->platform_count = 0; g->coin_count = 0; g->enemy_count = 0;
    g->shockwave_count = 0; g->shot_count = 0; g->particle_count = 0; g->popup_count = 0;
    g->has_checkpoint = false; g->boot_active = false;
    g->sky_top = 0xFF0F172Au; g->sky_bot = 0xFF312E81u;
    snprintf(g->level_name, sizeof(g->level_name), "SECRET UNDERGROUND COIN VAULT");
    emp_set_music_track(2);

    add_platform(g, 0.0f, 456.0f, 960.0f, 96.0f, TILE_BLUEBERRY, REWARD_NONE);
    add_platform(g, 200.0f, 320.0f, 192.0f, 48.0f, TILE_QBLOCK, REWARD_BLASTER);
    add_platform(g, 480.0f, 320.0f, 192.0f, 48.0f, TILE_QBLOCK, REWARD_STAR);
    for (int i = 0; i < 18; i++) {
        add_coin(g, 140.0f + (float)i * 40.0f, (i % 2 == 0) ? 408.0f : 260.0f);
    }
    g->has_pipe = true;
    g->pipe_used = false;
    g->pipe_x = 840.0f;
    g->pipe_y = 456.0f - 80.0f;
    g->flag_x = -500.0f; /* Exit via pipe */
    g->level_width = 960.0f;

    g->player.x = 64.0f; g->player.y = 380.0f; g->player.vx = 0.0f; g->player.vy = 0.0f;
    g->p2.x = 32.0f; g->p2.y = 380.0f; g->p2.vx = 0.0f; g->p2.vy = 0.0f;
    eng->cam_x = 0.0f; eng->cam_y = 0.0f;
}

static void load_boss_rush_wave(GameState *g, EmpEngine *eng, int wave) {
    static const char *BNAMES[5] = {
        "BOSS 1/5: HOPPER TITAN", "BOSS 2/5: SPIKY BARON", "BOSS 3/5: SHADOW JELLY",
        "BOSS 4/5: PICKLE MECH", "BOSS 5/5: EMPATHY KING"
    };
    g->boss_rush_mode = true;
    g->boss_rush_wave = wave;
    g->platform_count = 0; g->coin_count = 0; g->enemy_count = 0;
    g->shockwave_count = 0; g->shot_count = 0; g->particle_count = 0; g->popup_count = 0;
    g->has_checkpoint = false; g->has_pipe = false; g->boot_active = false;
    g->sky_top = 0xFF450A0Au; g->sky_bot = 0xFF991B1Bu;
    snprintf(g->level_name, sizeof(g->level_name), "%s", BNAMES[wave % 5]);
    emp_set_music_track(4);

    add_platform(g, 0.0f, 456.0f, 960.0f, 96.0f, TILE_STRAWBERRY, REWARD_NONE);
    add_platform(g, 160.0f, 340.0f, 144.0f, 32.0f, TILE_BOUNCE, REWARD_NONE);
    add_platform(g, 656.0f, 340.0f, 144.0f, 32.0f, TILE_BOUNCE, REWARD_NONE);
    g->boot_active = true; g->boot_x = 464.0f; g->boot_y = 300.0f; g->boot_type = REWARD_BLASTER;

    add_enemy(g, ENEMY_BOSS, 620.0f, 456.0f - 88.0f, 120.0f, 840.0f, 1.15f + (float)wave * 0.15f);
    if (g->enemy_count > 0) {
        g->enemies[0].hp = 3 + wave;
        g->enemies[0].max_hp = 3 + wave;
    }
    g->flag_x = -500.0f; /* Advances automatically when boss is defeated */
    g->level_width = 960.0f;

    g->player.x = 80.0f; g->player.y = 380.0f; g->player.vx = 0.0f; g->player.vy = 0.0f;
    g->p2.x = 40.0f; g->p2.y = 380.0f; g->p2.vx = 0.0f; g->p2.vy = 0.0f;
    eng->cam_x = 0.0f; eng->cam_y = 0.0f;
}

static void fetch_community_levels(GameState *g) {
    /* Always seed 3 built-in featured levels first */
    g->comm_count = 3;
    snprintf(g->comm_levels[0].title, 48, "PICKLE SKYWAY");
    snprintf(g->comm_levels[0].author, 24, "BY HALXO");
    memset(g->comm_levels[0].code, 'A', ED_COLS * ED_ROWS);
    memcpy(g->comm_levels[0].code, "HJB2:", 5);
    for (int c = 0; c < 18; c++) g->comm_levels[0].code[5 + c * ED_ROWS + 10] = 'B';
    g->comm_levels[0].code[5 + 6 * ED_ROWS + 9] = 'D';
    g->comm_levels[0].code[5 + 10 * ED_ROWS + 7] = 'G';
    g->comm_levels[0].code[5 + 16 * ED_ROWS + 10] = 'L';
    g->comm_levels[0].code[5 + ED_COLS * ED_ROWS] = '\0';

    snprintf(g->comm_levels[1].title, 48, "BOUNCE GAUNTLET");
    snprintf(g->comm_levels[1].author, 24, "BY JELLYKING");
    memcpy(g->comm_levels[1].code, g->comm_levels[0].code, sizeof(g->comm_levels[1].code));
    g->comm_levels[1].code[5 + 4 * ED_ROWS + 9] = 'D';
    g->comm_levels[1].code[5 + 8 * ED_ROWS + 9] = 'D';
    g->comm_levels[1].code[5 + 12 * ED_ROWS + 8] = 'I';

    snprintf(g->comm_levels[2].title, 48, "BLASTER ARENA");
    snprintf(g->comm_levels[2].author, 24, "BY PICKLEBROS");
    memcpy(g->comm_levels[2].code, g->comm_levels[0].code, sizeof(g->comm_levels[2].code));
    g->comm_levels[2].code[5 + 3 * ED_ROWS + 9] = 'K';
    g->comm_levels[2].code[5 + 9 * ED_ROWS + 9] = 'J';

    char buf[4096];
    if (emp_http_get("https://raw.githubusercontent.com/halxo/handsome-jelly-bros-updates/main/community.json", buf, sizeof(buf))) {
        snprintf(g->comm_status, sizeof(g->comm_status), "LIVE FROM GITHUB!");
        const char *p = strstr(buf, "\"title\"");
        if (p) {
            const char *q1 = strchr(p + 7, '"');
            const char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2 && (q2 - q1 - 1) > 0 && (q2 - q1 - 1) < 40) {
                memcpy(g->comm_levels[0].title, q1 + 1, (size_t)(q2 - q1 - 1));
                g->comm_levels[0].title[q2 - q1 - 1] = '\0';
            }
        }
    } else {
        snprintf(g->comm_status, sizeof(g->comm_status), "OFFLINE FEATURED PACK");
    }
    g->comm_fetched = true;
}

static void hurt_player_unit(GameState *g, EmpEngine *eng, Player *p, bool is_p2) {
    if (p->invuln > 0.0f || p->star > 0.0f || p->in_bubble) return;
    g->hearts--;
    g->level_took_hit = true;
    g->shake_timer = 0.25f;
    g->shake_mag = 7.0f;
    emp_play_sfx(eng, EMP_SFX_HURT);
    p->invuln = 1.5f;
    p->vy = -340.0f;
    p->sx.val = 1.35f; p->sy.val = 0.65f;
    spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h * 0.5f, 2, 14, 210.0f);
    if (is_p2 && g->hearts > 0) {
        p->in_bubble = true;
        p->bubble_timer = 3.0f;
    }
    if (g->hearts <= 0) {
        g->mode = MODE_GAME_OVER;
    }
}


static float find_ground_y(const GameState *g, float cx, float bottom_y, float eh) {
    float best = VIEW_H + 200.0f;
    for (int i = 0; i < g->platform_count; i++) {
        const Platform *p = &g->platforms[i];
        if (cx >= p->x && cx <= p->x + p->w && p->y >= bottom_y - 64.0f) {
            if (p->y < best) best = p->y;
        }
    }
    return best - eh;
}

static void clone_sprite_fb(EmpSprite *out, const EmpSprite *fb) {
    if (!fb || !fb->pixels) return;
    size_t sz = (size_t)fb->w * (size_t)fb->h * sizeof(uint32_t);
    out->pixels = (uint32_t *)malloc(sz);
    if (out->pixels) {
        out->w = fb->w;
        out->h = fb->h;
        memcpy(out->pixels, fb->pixels, sz);
    }
}

static void load_proc_level(GameState *g, EmpEngine *eng, uint32_t seed_val, int biome, int diff, int vert, int dens, bool blender, bool rhythm) {
    g->platform_count = 0; g->coin_count = 0; g->enemy_count = 0;
    g->shockwave_count = 0; g->shot_count = 0; g->particle_count = 0; g->popup_count = 0;
    g->has_checkpoint = false; g->has_pipe = false; g->boot_active = false;
    g->rhythm_mode = rhythm;
    static const uint32_t SKY_T[5] = { 0xFF7DD3FCu, 0xFFF59E0Bu, 0xFF1E1B4Bu, 0xFF7F1D1Du, 0xFF311042u };
    static const uint32_t SKY_B[5] = { 0xFFFEF08Au, 0xFFFDE68Au, 0xFF4C1D95u, 0xFFFCA5A5u, 0xFFF472B6u };
    int b = biome % 5;
    g->sky_top = SKY_T[b]; g->sky_bot = SKY_B[b];
    snprintf(g->level_name, sizeof(g->level_name), "%s #%u", rhythm ? "RHYTHM" : "PROC GEN", seed_val % 10000u);
    emp_set_music_track(b < 4 ? b : 3);

    uint32_t rng = seed_val * 2654435761u + 12345u;
    add_platform(g, 0.0f, 456.0f, 384.0f, 96.0f, (TileStyle)(b % 4), REWARD_NONE);
    float cx = 384.0f, cy = 456.0f;
    int segs = 6 + diff;
    for (int s = 0; s < segs; s++) {
        float gap = 64.0f + (float)(lvl_rng(&rng) % (40 + diff * 8));
        cx += gap;
        int dy = (int)(lvl_rng(&rng) % (3 + vert)) - (1 + vert / 2);
        cy += (float)dy * 38.0f;
        if (cy < 210.0f) cy = 210.0f;
        if (cy > 456.0f) cy = 456.0f;
        float pw = (float)(2 + (lvl_rng(&rng) % 4)) * 48.0f;
        TileStyle st = (TileStyle)((blender ? (int)(lvl_rng(&rng) % 4) : b % 4));
        if (rhythm && s % 2 == 1) st = TILE_RHYTHM;
        else if (b == 2 && s % 3 == 0) st = TILE_ICE;
        else if (s % 4 == 2) st = TILE_BOUNCE;
        add_platform(g, cx, cy, pw, (cy >= 440.0f && st != TILE_RHYTHM) ? 96.0f : 48.0f, st, REWARD_NONE);
        add_coin(g, cx + pw * 0.5f, cy - 48.0f);
        if (s % 2 == 0 && (int)(lvl_rng(&rng) % 6) < dens) {
            EnemyType et = (EnemyType)(lvl_rng(&rng) % 7);
            if (et == ENEMY_BOSS && g->pg_mutator != 5) et = ENEMY_PATROL;
            add_enemy(g, et, cx + pw * 0.5f - 23.0f, (et == ENEMY_DRONE) ? cy - 110.0f : cy - 48.0f, cx + 8.0f, cx + pw - 8.0f, 1.0f + (float)diff * 0.08f);
        }
        cx += pw;
    }
    add_platform(g, cx + 64.0f, 456.0f, 384.0f, 96.0f, (TileStyle)(b % 4), REWARD_NONE);
    g->flag_x = cx + 340.0f; g->flag_y = 456.0f; g->level_width = cx + 448.0f;
    memset(&g->player, 0, sizeof(g->player));
    g->player.x = 76.0f; g->player.y = 340.0f; g->player.w = 48.0f; g->player.h = 54.0f; g->player.facing = 1;
    g->player.sx.val = 1.0f; g->player.sy.val = 1.0f;
    g->p2 = g->player; g->p2.x = 32.0f;
    eng->cam_x = 0.0f; eng->cam_y = 0.0f;
}

static void load_kart_level(GameState *g, EmpEngine *eng) {
    load_proc_level(g, eng, (uint32_t)(time(NULL) & 0xFFFF), 1, 5, 1, 2, false, false);
    g->kart_mode = true;
    snprintf(g->level_name, sizeof(g->level_name), "JELLY KART TURBO HIGHWAY!");
}

static void load_custom_boss_level(GameState *g, EmpEngine *eng) {
    load_boss_rush_wave(g, eng, 4);
    g->boss_rush_mode = false;
    snprintf(g->level_name, sizeof(g->level_name), "CUSTOM BOSS ARENA");
    if (g->enemy_count > 0) {
        g->enemies[0].hp = g->custom_boss_hp;
        g->enemies[0].max_hp = g->custom_boss_hp;
        g->enemies[0].vx = 90.0f + (float)g->custom_boss_spd * 45.0f;
    }
}

static void start_story_act(GameState *g, EmpEngine *eng, int act) {
    static const char *LINES[4] = {
        "MAYOR PICKLE: THE SYNDICATE STOLE OUR GOLDEN PICKLES! SAVE WORLD 1!",
        "CHEF BERRY: BARON HOPPER & GENERAL SPIKY GUARD THE CANYON! WATCH OUT!",
        "MAYOR PICKLE: THIS IS IT — THE EMPATHY CITADEL! DEFEAT EMPATHY KING!",
        "MINT JELLY: MY TURN TO SHINE! LET'S RECLAIM THE PICKLE ORIGINS!"
    };
    g->story_act = act;
    g->coop_mode = (act == 4);
    g->endless_mode = false; g->mega_mode = false; g->daily_mode = false; g->boss_rush_mode = false; g->kart_mode = false; g->roguelite_mode = false;
    g->hearts = (g->coop_mode ? 5 : 3) + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
    g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
    load_level(g, eng, (act == 1) ? 0 : ((act == 2) ? 20 : ((act == 3) ? 80 : 10)));
    g->dialogue_active = true;
    g->dialogue_speaker = (act == 2) ? 1 : 0;
    snprintf(g->dialogue_text, sizeof(g->dialogue_text), "%s", LINES[(act - 1) & 3]);
    g->mode = MODE_PLAYING;
}

static bool game_init(EmpEngine *eng, void *user) {
    GameState *g = (GameState *)user;
    memset(g, 0, sizeof(*g));
    SpriteBank *s = &g->spr;

    bool ok = true;
    ok &= emp_load_sprite(eng, "assets/sprites/hero_idle.tga", &s->hero_idle);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_run1.tga", &s->hero_run1);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_run2.tga", &s->hero_run2);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_jump.tga", &s->hero_jump);
    if (!emp_load_sprite(eng, "assets/sprites/hero_star.tga", &s->hero_star)) clone_sprite_fb(&s->hero_star, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/hero_shades.tga", &s->hero_shades)) clone_sprite_fb(&s->hero_shades, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/skin_cyber.tga", &s->skin_cyber)) clone_sprite_fb(&s->skin_cyber, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/skin_ninja.tga", &s->skin_ninja)) clone_sprite_fb(&s->skin_ninja, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/skin_astro.tga", &s->skin_astro)) clone_sprite_fb(&s->skin_astro, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/skin_crown.tga", &s->skin_crown)) clone_sprite_fb(&s->skin_crown, &s->hero_star);
    if (!emp_load_sprite(eng, "assets/sprites/p2_idle.tga", &s->p2_idle)) clone_sprite_fb(&s->p2_idle, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/p2_run1.tga", &s->p2_run1)) clone_sprite_fb(&s->p2_run1, &s->hero_run1);
    if (!emp_load_sprite(eng, "assets/sprites/p2_run2.tga", &s->p2_run2)) clone_sprite_fb(&s->p2_run2, &s->hero_run2);
    if (!emp_load_sprite(eng, "assets/sprites/p2_jump.tga", &s->p2_jump)) clone_sprite_fb(&s->p2_jump, &s->hero_jump);
    if (!emp_load_sprite(eng, "assets/sprites/p2_bubble.tga", &s->p2_bubble)) clone_sprite_fb(&s->p2_bubble, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/npc_mayor.tga", &s->npc_mayor)) clone_sprite_fb(&s->npc_mayor, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/npc_chef.tga", &s->npc_chef)) clone_sprite_fb(&s->npc_chef, &s->hero_idle);
    if (!emp_load_sprite(eng, "assets/sprites/pet_pickle.tga", &s->pet_pickle)) clone_sprite_fb(&s->pet_pickle, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/pet_fairy.tga", &s->pet_fairy)) clone_sprite_fb(&s->pet_fairy, &s->coin[1]);
    if (!emp_load_sprite(eng, "assets/sprites/pet_pup.tga", &s->pet_pup)) clone_sprite_fb(&s->pet_pup, &s->coin[2]);
    if (!emp_load_sprite(eng, "assets/sprites/kart_jelly.tga", &s->kart_jelly)) clone_sprite_fb(&s->kart_jelly, &s->hero_idle);

    ok &= emp_load_sprite(eng, "assets/sprites/empathy_patrol1.tga", &s->emp_patrol[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_patrol2.tga", &s->emp_patrol[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_hopper1.tga", &s->emp_hopper[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_hopper2.tga", &s->emp_hopper[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_boss1.tga", &s->emp_boss[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_boss2.tga", &s->emp_boss[1]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_spiky1.tga", &s->emp_spiky[0])) clone_sprite_fb(&s->emp_spiky[0], &s->emp_patrol[0]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_spiky2.tga", &s->emp_spiky[1])) clone_sprite_fb(&s->emp_spiky[1], &s->emp_patrol[1]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_drone1.tga", &s->emp_drone[0])) clone_sprite_fb(&s->emp_drone[0], &s->emp_hopper[0]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_drone2.tga", &s->emp_drone[1])) clone_sprite_fb(&s->emp_drone[1], &s->emp_hopper[1]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_lava1.tga",  &s->emp_lava[0]))  clone_sprite_fb(&s->emp_lava[0], &s->emp_patrol[0]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_lava2.tga",  &s->emp_lava[1]))  clone_sprite_fb(&s->emp_lava[1], &s->emp_patrol[1]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_shield1.tga",&s->emp_shield[0]))clone_sprite_fb(&s->emp_shield[0], &s->emp_spiky[0]);
    if (!emp_load_sprite(eng, "assets/sprites/empathy_shield2.tga",&s->emp_shield[1]))clone_sprite_fb(&s->emp_shield[1], &s->emp_spiky[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_squished.tga", &s->emp_squished);

    ok &= emp_load_sprite(eng, "assets/sprites/badge_empathy.tga", &s->badge_empathy);
    ok &= emp_load_sprite(eng, "assets/sprites/badge_boss.tga", &s->badge_boss);

    ok &= emp_load_sprite(eng, "assets/sprites/coin_1.tga", &s->coin[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/coin_2.tga", &s->coin[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/coin_3.tga", &s->coin[2]);
    ok &= emp_load_sprite(eng, "assets/sprites/coin_4.tga", &s->coin[3]);

    ok &= emp_load_sprite(eng, "assets/sprites/tile_lime.tga",       &s->tile[TILE_LIME]);
    ok &= emp_load_sprite(eng, "assets/sprites/tile_strawberry.tga", &s->tile[TILE_STRAWBERRY]);
    ok &= emp_load_sprite(eng, "assets/sprites/tile_blueberry.tga",  &s->tile[TILE_BLUEBERRY]);
    ok &= emp_load_sprite(eng, "assets/sprites/tile_mango.tga",      &s->tile[TILE_MANGO]);
    ok &= emp_load_sprite(eng, "assets/sprites/tile_bounce.tga",     &s->tile[TILE_BOUNCE]);
    ok &= emp_load_sprite(eng, "assets/sprites/tile_qblock.tga",     &s->tile[TILE_QBLOCK]);
    ok &= emp_load_sprite(eng, "assets/sprites/tile_used.tga",       &s->tile[TILE_USED]);
    if (!emp_load_sprite(eng, "assets/sprites/tile_moving.tga",    &s->tile[TILE_MOVING]))  clone_sprite_fb(&s->tile[TILE_MOVING], &s->tile[TILE_BLUEBERRY]);
    if (!emp_load_sprite(eng, "assets/sprites/tile_crumble.tga",   &s->tile[TILE_CRUMBLE])) clone_sprite_fb(&s->tile[TILE_CRUMBLE], &s->tile[TILE_MANGO]);
    if (!emp_load_sprite(eng, "assets/sprites/tile_ice.tga",       &s->tile[TILE_ICE]))     clone_sprite_fb(&s->tile[TILE_ICE], &s->tile[TILE_BLUEBERRY]);
    if (!emp_load_sprite(eng, "assets/sprites/tile_rhythm_on.tga", &s->tile[TILE_RHYTHM]))  clone_sprite_fb(&s->tile[TILE_RHYTHM], &s->tile[TILE_STRAWBERRY]);
    if (!emp_load_sprite(eng, "assets/sprites/tile_rhythm_off.tga",&s->tile_rhythm_off))    clone_sprite_fb(&s->tile_rhythm_off, &s->tile[TILE_USED]);

    ok &= emp_load_sprite(eng, "assets/sprites/cloud.tga",        &s->cloud);
    ok &= emp_load_sprite(eng, "assets/sprites/hill.tga",         &s->hill);
    ok &= emp_load_sprite(eng, "assets/sprites/flag_pole.tga",    &s->flag_pole);
    ok &= emp_load_sprite(eng, "assets/sprites/flag_banner1.tga", &s->flag_banner[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/flag_banner2.tga", &s->flag_banner[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/heart_full.tga",   &s->heart_full);
    ok &= emp_load_sprite(eng, "assets/sprites/heart_empty.tga",  &s->heart_empty);

    ok &= emp_load_sprite(eng, "assets/sprites/particle_gold.tga",   &s->particle[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/particle_purple.tga", &s->particle[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/particle_pink.tga",   &s->particle[2]);
    ok &= emp_load_sprite(eng, "assets/sprites/particle_white.tga",  &s->particle[3]);
    if (!emp_load_sprite(eng, "assets/sprites/jelly_shockwave.tga", &s->jelly_shockwave)) clone_sprite_fb(&s->jelly_shockwave, &s->particle[2]);
    if (!emp_load_sprite(eng, "assets/sprites/boot_powerup.tga",    &s->boot_powerup))    clone_sprite_fb(&s->boot_powerup, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/checkpoint_off.tga",  &s->checkpoint_off))  clone_sprite_fb(&s->checkpoint_off, &s->flag_pole);
    if (!emp_load_sprite(eng, "assets/sprites/checkpoint_on.tga",   &s->checkpoint_on))   clone_sprite_fb(&s->checkpoint_on, &s->flag_banner[0]);
    if (!emp_load_sprite(eng, "assets/sprites/pickle_blaster.tga",  &s->pickle_blaster))  clone_sprite_fb(&s->pickle_blaster, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/pickle_shot.tga",     &s->pickle_shot))     clone_sprite_fb(&s->pickle_shot, &s->particle[0]);
    if (!emp_load_sprite(eng, "assets/sprites/wings_powerup.tga",   &s->wings_powerup))   clone_sprite_fb(&s->wings_powerup, &s->boot_powerup);
    if (!emp_load_sprite(eng, "assets/sprites/star_powerup.tga",    &s->star_powerup))    clone_sprite_fb(&s->star_powerup, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/magnet_powerup.tga",  &s->magnet_powerup))  clone_sprite_fb(&s->magnet_powerup, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/warp_pipe.tga",       &s->warp_pipe))       clone_sprite_fb(&s->warp_pipe, &s->tile[TILE_LIME]);
    if (!emp_load_sprite(eng, "assets/sprites/trophy_gold.tga",     &s->trophy_gold))     clone_sprite_fb(&s->trophy_gold, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/map_node.tga",        &s->map_node))        clone_sprite_fb(&s->map_node, &s->coin[0]);
    if (!emp_load_sprite(eng, "assets/sprites/map_node_done.tga",   &s->map_node_done))   clone_sprite_fb(&s->map_node_done, &s->coin[1]);
    if (!emp_load_sprite(eng, "assets/sprites/weather_flake.tga",   &s->weather_flake))   clone_sprite_fb(&s->weather_flake, &s->particle[3]);
    ok &= emp_load_sprite(eng, "assets/sprites/font_atlas.tga",      &s->font_atlas);
    ok &= emp_load_sprite(eng, "assets/sprites/title_banner.tga",    &s->title_banner);

    if (!ok) return false;

    g->hearts = 3;
    g->dlc_unlocked = false;
    g->hero_skin = 0;
    g->unlock_epoch = 0;
    g->max_unlocked_level = 0;
    g->selected_level = 0;
    g->best_score = 0;
    g->keybind_wait = -1;
    g->online_port = 7777;
    snprintf(g->online_ip, sizeof(g->online_ip), "127.0.0.1");
    g->online_ip_len = 9;
    snprintf(g->upnp_ext_ip, sizeof(g->upnp_ext_ip), "NOT FORWARDED");
    snprintf(g->upnp_status, sizeof(g->upnp_status), "CLICK UPNP TO OPEN PORT 7777");
    g->pg_seed = 2026; g->pg_diff = 3; g->pg_vert = 2; g->pg_dens = 2;
    g->custom_boss_hp = 5; g->custom_boss_spd = 2;
    g->mod_count = emp_list_mods(eng, g->mod_names);
    snprintf(g->permit_code, sizeof(g->permit_code), "NONE");
    snprintf(g->permit_tier, sizeof(g->permit_tier), "STANDARD");

    /* Starter editor template */
    for (int c = 0; c < 10; c++) g->editor_grid[c][10] = 1;
    for (int c = 12; c < 20; c++) g->editor_grid[c][9] = 1;
    g->editor_grid[15][8] = 6; /* Coin */
    g->editor_grid[22][10] = 11; /* Flag */

    {
        char ppath[600];
        snprintf(ppath, sizeof(ppath), "%s/permit.cfg", eng->base_dir);
        FILE *pf = fopen(ppath, "r");
        if (pf) {
            char line[256];
            while (fgets(line, sizeof(line), pf)) {
                char *nl = strpbrk(line, "\r\n");
                if (nl) *nl = '\0';
                if (strncmp(line, "code=", 5) == 0) snprintf(g->permit_code, sizeof(g->permit_code), "%.63s", line + 5);
                else if (strncmp(line, "tier=", 5) == 0) snprintf(g->permit_tier, sizeof(g->permit_tier), "%.31s", line + 5);
                else if (strncmp(line, "unlock_epoch=", 13) == 0) g->unlock_epoch = strtoll(line + 13, NULL, 10);
                else if (strncmp(line, "dlc=", 4) == 0) g->dlc_unlocked = (atoi(line + 4) != 0);
            }
            fclose(pf);
        }

        snprintf(ppath, sizeof(ppath), "%s/save.dat", eng->base_dir);
        FILE *sf = fopen(ppath, "r");
        if (sf) {
            int max_lvl = 0, best = 0, mega_max = 0, bcoins = 0;
            unsigned int tmask = 0, sflags = 0;
            if (fscanf(sf, "%d %d %d %u", &max_lvl, &best, &mega_max, &tmask) >= 1) {
                if (max_lvl >= 0 && max_lvl < TOTAL_LEVELS) g->max_unlocked_level = max_lvl;
                if (best > 0) g->best_score = best;
                if (mega_max >= 0 && mega_max < TOTAL_MEGA_LEVELS) g->mega_max_level = mega_max;
                g->trophies_mask = tmask;
            }
            for (int i = 0; i < TOTAL_LEVELS; i++) {
                int st = 0;
                if (fscanf(sf, "%d", &st) == 1) g->level_stars[i] = (uint8_t)st;
            }
            if (fscanf(sf, "%d %u %d %d %d %d %d", &bcoins, &sflags,
                       &eng->key_left, &eng->key_right, &eng->key_jump, &eng->key_shoot, &eng->key_down) >= 2) {
                if (bcoins >= 0) g->bank_coins = bcoins;
                g->shop_flags = sflags;
            }
            fclose(sf);
        }
        g->selected_level = g->max_unlocked_level;
        g->world_cursor = g->max_unlocked_level;
        g->mega_selected = g->mega_max_level;
    }

    if (g->unlock_epoch > (int64_t)time(NULL)) {
        g->mode = MODE_PERMIT_LOCKED;
    } else {
        g->mode = MODE_TITLE;
    }
    load_level(g, eng, g->selected_level);
    return true;
}

static void write_save(const GameState *g, const EmpEngine *eng) {
    char ppath[600];
    snprintf(ppath, sizeof(ppath), "%s/save.dat", eng->base_dir);
    FILE *sf = fopen(ppath, "wb");
    if (sf) {
        fprintf(sf, "%d %d %d %u\n", g->max_unlocked_level, g->best_score, g->mega_max_level, g->trophies_mask);
        for (int i = 0; i < TOTAL_LEVELS; i++) {
            fprintf(sf, "%d%c", (int)g->level_stars[i], (i % 20 == 19) ? '\n' : ' ');
        }
        fprintf(sf, "\n%d %u %d %d %d %d %d\n",
                g->bank_coins, g->shop_flags,
                eng->key_left, eng->key_right, eng->key_jump, eng->key_shoot, eng->key_down);
        fclose(sf);
    }
}

static void write_permit(const GameState *g, const EmpEngine *eng) {
    char ppath[600];
    snprintf(ppath, sizeof(ppath), "%s/permit.cfg", eng->base_dir);
    FILE *pf = fopen(ppath, "wb");
    if (pf) {
        fprintf(pf, "code=%s\r\ntier=%s\r\nunlock_epoch=%lld\r\ndlc=%d\r\n",
                g->permit_code, g->permit_tier, (long long)g->unlock_epoch, g->dlc_unlocked ? 1 : 0);
        fclose(pf);
    }
}

static void redeem_code_ingame(GameState *g, EmpEngine *eng) {
    if (strcmp(g->code_input, "PPDEV-9X4K-7M2Q-8V5R-HANDSOME") == 0) {
        snprintf(g->permit_code, sizeof(g->permit_code), "%s", g->code_input);
        snprintf(g->permit_tier, sizeof(g->permit_tier), "DEVELOPER");
        g->unlock_epoch = 0;
        g->dlc_unlocked = true;
        write_permit(g, eng);
        emp_play_sfx(eng, EMP_SFX_STAR);
        snprintf(g->code_msg, sizeof(g->code_msg), "DEVELOPER CODE ACCEPTED! ALL DLC UNLOCKED!");
    } else if (strcmp(g->code_input, "PPDLC-6J3N-4W9P-2Z8T-GOLDJELY") == 0) {
        g->dlc_unlocked = true;
        write_permit(g, eng);
        emp_play_sfx(eng, EMP_SFX_STAR);
        snprintf(g->code_msg, sizeof(g->code_msg), "DLC UNLOCKED! GOLDEN SKIN & BOSS RUSH READY!");
    } else if (strcmp(g->code_input, "PPATA-8H5C-3F7Y-6D4N-PICKLE26") == 0) {
        snprintf(g->permit_code, sizeof(g->permit_code), "%s", g->code_input);
        snprintf(g->permit_tier, sizeof(g->permit_tier), "TIER_A");
        g->unlock_epoch = 1796457600LL;
        g->dlc_unlocked = true;
        write_permit(g, eng);
        emp_play_sfx(eng, EMP_SFX_STAR);
        snprintf(g->code_msg, sizeof(g->code_msg), "TIER A APPLIED! SAT DEC 5 + ALL DLC!");
    } else if (strcmp(g->code_input, "PPBTB-2R9L-5G8M-3K6W-PICKLE26") == 0) {
        snprintf(g->permit_code, sizeof(g->permit_code), "%s", g->code_input);
        snprintf(g->permit_tier, sizeof(g->permit_tier), "TIER_B");
        g->unlock_epoch = 1796630400LL;
        write_permit(g, eng);
        emp_play_sfx(eng, EMP_SFX_COIN);
        snprintf(g->code_msg, sizeof(g->code_msg), "TIER B APPLIED! UNLOCKS MON DEC 7!");
    } else if (strcmp(g->code_input, "PPCTC-4Q7V-9B2X-5J3S-PICKLE26") == 0) {
        snprintf(g->permit_code, sizeof(g->permit_code), "%s", g->code_input);
        snprintf(g->permit_tier, sizeof(g->permit_tier), "TIER_C");
        g->unlock_epoch = 1796803200LL;
        write_permit(g, eng);
        emp_play_sfx(eng, EMP_SFX_COIN);
        snprintf(g->code_msg, sizeof(g->code_msg), "TIER C APPLIED! UNLOCKS WED DEC 9!");
    } else {
        emp_play_sfx(eng, EMP_SFX_HURT);
        snprintf(g->code_msg, sizeof(g->code_msg), "INVALID CODE! ENTER FULL PERMIT OR DLC CODE.");
        return;
    }
    g->code_len = 0;
    g->code_input[0] = '\0';
}

static void load_editor_level(GameState *g, EmpEngine *eng) {
    g->platform_count = 0; g->coin_count = 0; g->enemy_count = 0;
    g->shockwave_count = 0; g->shot_count = 0; g->particle_count = 0; g->popup_count = 0;
    g->has_checkpoint = false; g->has_pipe = false; g->boot_active = false;
    g->sky_top = 0xFF7DD3FCu; g->sky_bot = 0xFFFEF08Au;
    snprintf(g->level_name, sizeof(g->level_name), "CUSTOM EDITOR LEVEL");
    g->flag_x = 22.0f * 48.0f; g->flag_y = 480.0f;
    g->level_width = ED_COLS * 48.0f;
    emp_set_music_track(0);

    for (int c = 0; c < ED_COLS; c++) {
        for (int r = 0; r < ED_ROWS; r++) {
            uint8_t b = g->editor_grid[c][r];
            float wx = (float)c * 48.0f, wy = (float)r * 48.0f;
            if (b == 1) add_platform(g, wx, wy, 48.0f, 48.0f, TILE_LIME, REWARD_NONE);
            else if (b == 2) add_platform(g, wx, wy, 48.0f, 48.0f, TILE_QBLOCK, REWARD_COINS);
            else if (b == 3) add_platform(g, wx, wy, 48.0f, 32.0f, TILE_BOUNCE, REWARD_NONE);
            else if (b == 4) {
                add_platform(g, wx, wy, 96.0f, 48.0f, TILE_MOVING, REWARD_NONE);
                if (g->platform_count > 0) g->platforms[g->platform_count - 1].move_dx = 48.0f;
            }
            else if (b == 5) add_platform(g, wx, wy, 48.0f, 48.0f, TILE_CRUMBLE, REWARD_NONE);
            else if (b == 6) add_coin(g, wx + 8.0f, wy + 8.0f);
            else if (b == 7) add_enemy(g, ENEMY_PATROL, wx, wy, wx - 72.0f, wx + 120.0f, 1.0f);
            else if (b == 8) add_enemy(g, ENEMY_HOPPER, wx, wy, wx - 72.0f, wx + 120.0f, 1.0f);
            else if (b == 9) add_enemy(g, ENEMY_SPIKY, wx, wy, wx - 72.0f, wx + 120.0f, 1.0f);
            else if (b == 10) { g->boot_active = true; g->boot_x = wx + 8.0f; g->boot_y = wy + 8.0f; g->boot_type = REWARD_BLASTER; }
            else if (b == 11) { g->flag_x = wx + 24.0f; g->flag_y = wy + 48.0f; }
        }
    }
    if (g->platform_count == 0) add_platform(g, 0.0f, 480.0f, 480.0f, 64.0f, TILE_LIME, REWARD_NONE);

    Player *p = &g->player;
    memset(p, 0, sizeof(*p));
    p->x = 48.0f; p->y = 320.0f; p->w = 48.0f; p->h = 54.0f; p->facing = 1;
    p->sx.val = 1.0f; p->sy.val = 1.0f;
    g->p2 = *p; g->p2.x = 20.0f;
    eng->cam_x = 0; eng->cam_y = 0;
}

static void export_editor_code(GameState *g) {
    char code[ED_COLS * ED_ROWS + 16];
    int pos = 0;
    memcpy(code, "HJB2:", 5); pos = 5;
    for (int c = 0; c < ED_COLS; c++) {
        for (int r = 0; r < ED_ROWS; r++) {
            uint8_t b = g->editor_grid[c][r];
            code[pos++] = (char)('A' + (b & 15));
        }
    }
    code[pos] = '\0';
    if (emp_set_clipboard(code)) snprintf(g->ed_msg, sizeof(g->ed_msg), "COPIED LEVEL CODE TO CLIPBOARD!");
    else snprintf(g->ed_msg, sizeof(g->ed_msg), "CODE READY (CLIPBOARD UNAVAILABLE)");
}

static void import_editor_code(GameState *g) {
    char buf[ED_COLS * ED_ROWS + 32];
    if (!emp_get_clipboard(buf, sizeof(buf)) || strncmp(buf, "HJB2:", 5) != 0) {
        snprintf(g->ed_msg, sizeof(g->ed_msg), "NO VALID HJB2: CODE IN CLIPBOARD!");
        return;
    }
    int idx = 5;
    for (int c = 0; c < ED_COLS; c++) {
        for (int r = 0; r < ED_ROWS; r++) {
            char ch = buf[idx];
            if (!ch) break;
            int v = ch - 'A';
            g->editor_grid[c][r] = (uint8_t)((v >= 0 && v <= 11) ? v : 0);
            idx++;
        }
    }
    snprintf(g->ed_msg, sizeof(g->ed_msg), "IMPORTED LEVEL FROM CLIPBOARD!");
}

static void game_update(EmpEngine *eng, float dt, void *user) {
    GameState *g = (GameState *)user;

    if (eng->input.mute_pressed && g->mode != MODE_REDEEM_MENU && g->mode != MODE_EDITOR) eng->muted = !eng->muted;

    if (g->mode == MODE_REDEEM_MENU) {
        if (eng->input.escape_pressed) {
            g->mode = (g->unlock_epoch > (int64_t)time(NULL)) ? MODE_PERMIT_LOCKED : MODE_TITLE;
            return;
        }
        if (eng->input.typed_char != 0 && g->code_len < 40) {
            char ch = eng->input.typed_char;
            if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
            g->code_input[g->code_len++] = ch;
            g->code_input[g->code_len] = '\0';
        }
        if (eng->input.backspace_pressed && g->code_len > 0) {
            g->code_input[--g->code_len] = '\0';
        }
        if (eng->input.enter_pressed) {
            if (g->code_len == 0) {
                g->mode = (g->unlock_epoch > (int64_t)time(NULL)) ? MODE_PERMIT_LOCKED : MODE_TITLE;
            } else {
                redeem_code_ingame(g, eng);
            }
        }
        return;
    }

    if (g->mode == MODE_EDITOR) {
        if (eng->input.escape_pressed) {
            g->ed_testing = false;
            g->mode = MODE_TITLE;
            return;
        }
        if (eng->input.tab_pressed) {
            g->ed_testing = true;
            g->hearts = 3;
            load_editor_level(g, eng);
            g->mode = MODE_PLAYING;
            return;
        }
        if (eng->input.left_pressed && g->ed_cx > 0) g->ed_cx--;
        if (eng->input.right_pressed && g->ed_cx < ED_COLS - 1) g->ed_cx++;
        if (eng->input.up_pressed && g->ed_cy > 0) g->ed_cy--;
        if (eng->input.down_pressed && g->ed_cy < ED_ROWS - 1) g->ed_cy++;
        if (eng->input.typed_char == 'q' || eng->input.typed_char == 'Q') g->ed_brush = (g->ed_brush + 11) % 12;
        if (eng->input.typed_char == 'e' || eng->input.typed_char == 'E') g->ed_brush = (g->ed_brush + 1) % 12;
        if (eng->input.typed_char == 'c' || eng->input.typed_char == 'C') export_editor_code(g);
        if (eng->input.typed_char == 'v' || eng->input.typed_char == 'V') import_editor_code(g);
        if (eng->input.jump_pressed || eng->input.enter_pressed) {
            g->editor_grid[g->ed_cx][g->ed_cy] = (g->editor_grid[g->ed_cx][g->ed_cy] == (uint8_t)g->ed_brush) ? 0 : (uint8_t)g->ed_brush;
            emp_play_sfx(eng, EMP_SFX_COIN);
        }
        /* Mouse painting inside editor viewport */
        if (eng->input.mouse_y >= 48 && eng->input.mouse_y < VIEW_H - 36) {
            float cam_off = (float)((g->ed_cx > 12) ? (g->ed_cx - 12) * 48 : 0);
            if (cam_off > ED_COLS * 48.0f - VIEW_W) cam_off = ED_COLS * 48.0f - VIEW_W;
            int mc = (int)((eng->input.mouse_x + cam_off) / 48.0f);
            int mr = (int)(eng->input.mouse_y / 48.0f);
            if (mc >= 0 && mc < ED_COLS && mr >= 0 && mr < ED_ROWS) {
                if (eng->input.mouse_left) {
                    g->ed_cx = mc; g->ed_cy = mr;
                    g->editor_grid[mc][mr] = (uint8_t)g->ed_brush;
                } else if (eng->input.mouse_right) {
                    g->ed_cx = mc; g->ed_cy = mr;
                    g->editor_grid[mc][mr] = 0;
                }
            }
        }
        return;
    }

    if (eng->input.escape_pressed || (eng->input.pause_pressed && g->mode == MODE_PLAYING) || (eng->input.tab_pressed && g->ed_testing && g->mode == MODE_PLAYING)) {
        if (g->ed_testing && g->mode == MODE_PLAYING) {
            g->ed_testing = false;
            g->mode = MODE_EDITOR;
            return;
        }
        if (g->mode == MODE_PLAYING) {
            g->pause_cursor = 0;
            g->mode = MODE_PAUSED;
            return;
        }
        if (g->mode == MODE_PAUSED) {
            g->mode = MODE_PLAYING;
            return;
        }
        if (g->mode == MODE_CONTROLS || g->mode == MODE_KEYBINDS) {
            g->keybind_wait = -1;
            g->mode = (g->prev_menu == MODE_PAUSED) ? MODE_PAUSED : MODE_TITLE;
            return;
        }
        if (g->mode == MODE_DLC_MENU || g->mode == MODE_WORLD_MAP || g->mode == MODE_TROPHIES || g->mode == MODE_SHOP || g->mode == MODE_COMMUNITY) {
            g->mode = MODE_TITLE;
            return;
        }
        if (g->mode == MODE_ONLINE || g->mode == MODE_PROC_GEN || g->mode == MODE_ROGUELITE_DRAFT ||
            g->mode == MODE_CODEX || g->mode == MODE_ARCADE || g->mode == MODE_JUKEBOX ||
            g->mode == MODE_MODS || g->mode == MODE_BOSS_MAKER) {
            g->mode = MODE_DLC_MENU;
            return;
        }
        eng->running = false;
        return;
    }

    if (g->mode == MODE_WORLD_MAP) {
        if (eng->input.left_pressed && g->world_cursor > 0) { g->world_cursor--; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.right_pressed && g->world_cursor < g->max_unlocked_level) { g->world_cursor++; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.up_pressed && g->world_cursor >= 5) { g->world_cursor -= 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed && g->world_cursor + 5 <= g->max_unlocked_level) { g->world_cursor += 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_TITLE; return; }
            if (ui_hit(eng, 140, 224, 150, 28) && g->world_cursor >= 20) { g->world_cursor -= 20; emp_play_sfx(eng, EMP_SFX_LAND); return; }
            if (ui_hit(eng, 670, 224, 150, 28) && g->world_cursor + 20 <= g->max_unlocked_level) { g->world_cursor += 20; emp_play_sfx(eng, EMP_SFX_LAND); return; }
            int w = (g->world_cursor / 20) % 5;
            for (int i = 0; i < 20; i++) {
                int lvl = w * 20 + i;
                int col = i % 5, row = i / 5;
                int nx = 210 + col * 130, ny = 270 + row * 48;
                if (ui_hit(eng, nx - 10, ny - 8, 110, 40) && lvl <= g->max_unlocked_level) {
                    g->world_cursor = lvl;
                    eng->input.enter_pressed = true;
                }
            }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            g->selected_level = g->world_cursor;
            g->endless_mode = false; g->mega_mode = false; g->daily_mode = false; g->ed_testing = false; g->boss_rush_mode = false; g->in_sublevel = false;
            g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
            g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
            g->speedrun_timer = 0.0f;
            load_level(g, eng, g->selected_level);
            g->mode = MODE_PLAYING;
        }
        return;
    }

    if (g->mode == MODE_SHOP) {
        static const int COSTS[5] = { 25, 40, 35, 50, 30 };
        static const uint32_t FLAGS[5] = { SHOP_MAGNET, SHOP_EXTRA_HEART, SHOP_TRIPLE_JUMP, SHOP_RAPID_BLASTER, SHOP_GOLD_TRAIL };
        if (eng->input.up_pressed) { g->shop_cursor = (g->shop_cursor + 4) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->shop_cursor = (g->shop_cursor + 1) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        for (int i = 0; i < 5; i++) {
            if (ui_hit(eng, 180, 264 + i * 36, 600, 30)) {
                g->shop_cursor = i;
                if (eng->input.mouse_left_pressed) eng->input.enter_pressed = true;
            }
        }
        if (eng->input.mouse_left_pressed && ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_TITLE; return; }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            int idx = g->shop_cursor;
            if (g->shop_flags & FLAGS[idx]) {
                emp_play_sfx(eng, EMP_SFX_COIN);
            } else if (g->bank_coins >= COSTS[idx]) {
                g->bank_coins -= COSTS[idx];
                g->shop_flags |= FLAGS[idx];
                write_save(g, eng);
                emp_play_sfx(eng, EMP_SFX_POWERUP);
            } else {
                emp_play_sfx(eng, EMP_SFX_HURT);
            }
        }
        return;
    }

    if (g->mode == MODE_COMMUNITY) {
        if (!g->comm_fetched) fetch_community_levels(g);
        if (eng->input.up_pressed) { g->comm_cursor = (g->comm_cursor + 2) % 3; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->comm_cursor = (g->comm_cursor + 1) % 3; emp_play_sfx(eng, EMP_SFX_LAND); }
        for (int i = 0; i < g->comm_count; i++) {
            if (ui_hit(eng, 180, 270 + i * 44, 600, 36)) {
                g->comm_cursor = i;
                if (eng->input.mouse_left_pressed) eng->input.enter_pressed = true;
            }
        }
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_TITLE; return; }
            if (ui_hit(eng, 680, 224, 140, 26)) { fetch_community_levels(g); emp_play_sfx(eng, EMP_SFX_COIN); return; }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            const char *code = g->comm_levels[g->comm_cursor].code;
            int idx = 5;
            for (int c = 0; c < ED_COLS; c++) {
                for (int r = 0; r < ED_ROWS; r++) {
                    char ch = code[idx];
                    if (!ch) break;
                    int v = ch - 'A';
                    g->editor_grid[c][r] = (uint8_t)((v >= 0 && v <= 11) ? v : 0);
                    idx++;
                }
            }
            g->ed_testing = true;
            g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
            load_editor_level(g, eng);
            snprintf(g->level_name, sizeof(g->level_name), "COMMUNITY: %.40s", g->comm_levels[g->comm_cursor].title);
            g->mode = MODE_PLAYING;
        }
        return;
    }

    if (g->mode == MODE_CONTROLS) {
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 240, 434, 220, 28)) { g->keybind_wait = -1; g->mode = MODE_KEYBINDS; return; }
            if (ui_hit(eng, 500, 434, 220, 28) || ui_hit(eng, 40, 470, 120, 30)) {
                g->mode = (g->prev_menu == MODE_PAUSED) ? MODE_PAUSED : MODE_TITLE; return;
            }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            g->mode = (g->prev_menu == MODE_PAUSED) ? MODE_PAUSED : MODE_TITLE;
        }
        return;
    }

    if (g->mode == MODE_KEYBINDS) {
        if (g->keybind_wait >= 0 && eng->input.last_vk_pressed != 0) {
            int vk = eng->input.last_vk_pressed;
            if (g->keybind_wait == 0) eng->key_left = vk;
            else if (g->keybind_wait == 1) eng->key_right = vk;
            else if (g->keybind_wait == 2) eng->key_jump = vk;
            else if (g->keybind_wait == 3) eng->key_shoot = vk;
            else if (g->keybind_wait == 4) eng->key_down = vk;
            g->keybind_wait = -1;
            write_save(g, eng);
            emp_play_sfx(eng, EMP_SFX_COIN);
            return;
        }
        if (eng->input.up_pressed) { g->keybind_cursor = (g->keybind_cursor + 4) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->keybind_cursor = (g->keybind_cursor + 1) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        for (int i = 0; i < 5; i++) {
            if (ui_hit(eng, 220, 266 + i * 32, 520, 26)) {
                g->keybind_cursor = i;
                if (eng->input.mouse_left_pressed) g->keybind_wait = i;
            }
        }
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 220, 434, 220, 28)) {
                eng->key_left = 0x25; eng->key_right = 0x27; eng->key_jump = 0x20; eng->key_shoot = 'F'; eng->key_down = 0x28;
                write_save(g, eng);
                emp_play_sfx(eng, EMP_SFX_POWERUP);
                return;
            }
            if (ui_hit(eng, 520, 434, 220, 28) || ui_hit(eng, 40, 470, 120, 30)) {
                g->mode = (g->prev_menu == MODE_PAUSED) ? MODE_PAUSED : MODE_TITLE;
                return;
            }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            g->keybind_wait = g->keybind_cursor;
        }
        return;
    }

    if (g->mode == MODE_TROPHIES) {
        if (eng->input.enter_pressed || eng->input.jump_pressed || eng->input.mouse_left_pressed) g->mode = MODE_TITLE;
        return;
    }

    if (g->mode == MODE_PAUSED) {
        if (eng->input.up_pressed) { g->pause_cursor = (g->pause_cursor + 5) % 6; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->pause_cursor = (g->pause_cursor + 1) % 6; emp_play_sfx(eng, EMP_SFX_LAND); }
        for (int i = 0; i < 6; i++) {
            if (ui_hit(eng, 260, 276 + i * 31, 440, 25)) {
                g->pause_cursor = i;
                if (eng->input.mouse_left_pressed) {
                    if (i == 1) {
                        if (eng->input.mouse_x < 480 && eng->music_vol > 0) eng->music_vol -= 10;
                        else if (eng->input.mouse_x >= 480 && eng->music_vol < 100) eng->music_vol += 10;
                    } else if (i == 2) {
                        if (eng->input.mouse_x < 480 && eng->sfx_vol > 0) { eng->sfx_vol -= 10; emp_play_sfx(eng, EMP_SFX_COIN); }
                        else if (eng->input.mouse_x >= 480 && eng->sfx_vol < 100) { eng->sfx_vol += 10; emp_play_sfx(eng, EMP_SFX_COIN); }
                    } else {
                        eng->input.enter_pressed = true;
                    }
                }
            }
        }
        if (g->pause_cursor == 1) {
            if (eng->input.left_pressed && eng->music_vol > 0) eng->music_vol -= 10;
            if (eng->input.right_pressed && eng->music_vol < 100) eng->music_vol += 10;
        } else if (g->pause_cursor == 2) {
            if (eng->input.left_pressed && eng->sfx_vol > 0) { eng->sfx_vol -= 10; emp_play_sfx(eng, EMP_SFX_COIN); }
            if (eng->input.right_pressed && eng->sfx_vol < 100) { eng->sfx_vol += 10; emp_play_sfx(eng, EMP_SFX_COIN); }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed || eng->input.pause_pressed) {
            if (g->pause_cursor == 0) g->mode = MODE_PLAYING;
            else if (g->pause_cursor == 3) { g->prev_menu = MODE_PAUSED; g->mode = MODE_CONTROLS; }
            else if (g->pause_cursor == 4) {
                if (g->ed_testing) load_editor_level(g, eng);
                else if (g->boss_rush_mode) load_boss_rush_wave(g, eng, g->boss_rush_wave);
                else load_level(g, eng, g->level_idx);
                g->mode = MODE_PLAYING;
            }
            else if (g->pause_cursor == 5) {
                g->mega_mode = false; g->endless_mode = false; g->daily_mode = false; g->ed_testing = false; g->boss_rush_mode = false; g->in_sublevel = false;
                g->mode = MODE_TITLE;
            }
        }
        return;
    }

    if (g->mode == MODE_PERMIT_LOCKED) {
        if (g->unlock_epoch <= (int64_t)time(NULL)) {
            g->mode = MODE_TITLE;
        } else if (eng->input.enter_pressed || eng->input.mouse_left_pressed) {
            g->code_len = 0; g->code_input[0] = '\0'; g->code_msg[0] = '\0';
            g->mode = MODE_REDEEM_MENU;
        }
        return;
    }

    if (g->mode == MODE_DLC_MENU) {
        if (eng->input.left_pressed && !(g->dlc_tier == 2 && g->dlc_cursor == 4)) {
            g->dlc_tier = (g->dlc_tier + 4) % 5; emp_play_sfx(eng, EMP_SFX_LAND);
        }
        if (eng->input.right_pressed && !(g->dlc_tier == 2 && g->dlc_cursor == 4)) {
            g->dlc_tier = (g->dlc_tier + 1) % 5; emp_play_sfx(eng, EMP_SFX_LAND);
        }
        if (eng->input.up_pressed) { g->dlc_cursor = (g->dlc_cursor + 5) % 6; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->dlc_cursor = (g->dlc_cursor + 1) % 6; emp_play_sfx(eng, EMP_SFX_LAND); }

        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_TITLE; return; }
            for (int t = 0; t < 5; t++) {
                if (ui_hit(eng, 70 + t * 166, 200, 158, 28)) {
                    g->dlc_tier = t; emp_play_sfx(eng, EMP_SFX_LAND); return;
                }
            }
        }
        for (int i = 0; i < 6; i++) {
            int ry = (i < 5) ? (244 + i * 38) : 444;
            int rx = (i < 5) ? 140 : 340;
            int rw = (i < 5) ? 680 : 280;
            if (ui_hit(eng, rx, ry, rw, 32)) {
                g->dlc_cursor = i;
                if (eng->input.mouse_left_pressed) {
                    if (g->dlc_tier == 2 && i == 4 && g->dlc_unlocked) {
                        if (eng->input.mouse_x < 210 && g->mega_selected > 0) { g->mega_selected--; emp_play_sfx(eng, EMP_SFX_LAND); return; }
                        if (eng->input.mouse_x > 750 && g->mega_selected < g->mega_max_level) { g->mega_selected++; emp_play_sfx(eng, EMP_SFX_LAND); return; }
                    }
                    eng->input.enter_pressed = true;
                }
            }
        }
        if (g->dlc_tier == 2 && g->dlc_cursor == 4 && g->dlc_unlocked && g->mega_max_level > 0) {
            if (eng->input.left_pressed && g->mega_selected > 0) { g->mega_selected--; emp_play_sfx(eng, EMP_SFX_LAND); }
            if (eng->input.right_pressed && g->mega_selected < g->mega_max_level) { g->mega_selected++; emp_play_sfx(eng, EMP_SFX_LAND); }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            if (g->dlc_cursor == 5) { g->mode = MODE_TITLE; return; }
            if (!g->dlc_unlocked) { emp_play_sfx(eng, EMP_SFX_HURT); return; }
            int c = g->dlc_cursor;
            g->endless_mode = false; g->mega_mode = false; g->daily_mode = false; g->ed_testing = false;
            g->boss_rush_mode = false; g->in_sublevel = false; g->roguelite_mode = false; g->weekly_mode = false;
            g->kart_mode = false; g->story_act = 0;
            if (g->dlc_tier == 0) {
                if (c < 4) { start_story_act(g, eng, c + 1); emp_play_sfx(eng, EMP_SFX_STAR); }
                else { g->codex_page = 0; g->mode = MODE_CODEX; emp_play_sfx(eng, EMP_SFX_COIN); }
            } else if (g->dlc_tier == 1) {
                if (c == 0) { g->mode = MODE_ONLINE; emp_play_sfx(eng, EMP_SFX_COIN); }
                else if (c <= 3) { g->online_gamemode = c - 1; g->mode = MODE_ONLINE; emp_play_sfx(eng, EMP_SFX_COIN); }
                else {
                    g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
                    g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0; g->boss_rush_timer = 0.0f;
                    load_boss_rush_wave(g, eng, 0);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
                }
            } else if (g->dlc_tier == 2) {
                if (c == 0) { g->mode = MODE_PROC_GEN; emp_play_sfx(eng, EMP_SFX_COIN); }
                else if (c == 1) {
                    g->roguelite_mode = true; g->roguelite_floor = 1;
                    g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
                    g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                    load_proc_level(g, eng, (uint32_t)time(NULL) + 101u, 0, 1, 1, 1, false, g->rhythm_mode);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
                } else if (c == 2) {
                    g->pg_mutator = (g->pg_mutator + 1) % 4; emp_play_sfx(eng, EMP_SFX_POWERUP);
                } else if (c == 3) {
                    g->weekly_mode = true;
                    int wk = (int)(time(NULL) / 604800) + 777;
                    g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
                    g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                    load_proc_level(g, eng, (uint32_t)wk, wk % 5, 2, 1, 2, true, g->rhythm_mode);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
                } else if (c == 4) {
                    g->mega_mode = true;
                    g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
                    g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0; g->speedrun_timer = 0.0f;
                    load_level(g, eng, g->mega_selected);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
                }
            } else if (g->dlc_tier == 3) {
                if (c == 0) {
                    g->hearts = 3; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                    load_kart_level(g, eng);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
                } else if (c == 1) {
                    g->pet_id = (g->pet_id + 1) % 4; emp_play_sfx(eng, EMP_SFX_POWERUP);
                } else if (c == 2) {
                    g->wall_jump_enabled = !g->wall_jump_enabled; emp_play_sfx(eng, EMP_SFX_COIN);
                } else if (c == 3) {
                    g->speedrun_mode = !g->speedrun_mode; emp_play_sfx(eng, EMP_SFX_COIN);
                } else if (c == 4) {
                    g->mode = MODE_BOSS_MAKER; emp_play_sfx(eng, EMP_SFX_COIN);
                }
            } else if (g->dlc_tier == 4) {
                if (c == 0) {
                    g->arc_x = 180.0f; g->arc_y = 260.0f; g->arc_vy = 0.0f;
                    g->arc_tx = 720.0f; g->arc_ty = 240.0f; g->arc_score = 0;
                    g->mode = MODE_ARCADE; emp_play_sfx(eng, EMP_SFX_COIN);
                } else if (c == 1) {
                    g->hero_skin = (g->hero_skin + 1) % 7; emp_play_sfx(eng, EMP_SFX_STAR);
                } else if (c == 2) {
                    g->rhythm_mode = !g->rhythm_mode; emp_play_sfx(eng, EMP_SFX_COIN);
                } else if (c == 3) {
                    g->mode = MODE_JUKEBOX; emp_play_sfx(eng, EMP_SFX_COIN);
                } else if (c == 4) {
                    g->mod_count = emp_list_mods(eng, g->mod_names);
                    g->mod_selected = 0;
                    g->mode = MODE_MODS; emp_play_sfx(eng, EMP_SFX_COIN);
                }
            }
        }
        return;
    }

    if (g->mode == MODE_ONLINE) {
        if (eng->input.typed_char >= '0' && eng->input.typed_char <= '9') {
            if (g->online_ip_len < 30) { g->online_ip[g->online_ip_len++] = eng->input.typed_char; g->online_ip[g->online_ip_len] = '\0'; }
        } else if (eng->input.typed_char == '.') {
            if (g->online_ip_len < 30) { g->online_ip[g->online_ip_len++] = '.'; g->online_ip[g->online_ip_len] = '\0'; }
        } else if (eng->input.typed_char == '\b' && g->online_ip_len > 0) {
            g->online_ip[--g->online_ip_len] = '\0';
        }
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            if (ui_hit(eng, 160, 224, 300, 34)) {
                emp_upnp_forward(g->online_port, g->upnp_ext_ip, sizeof(g->upnp_ext_ip), g->upnp_status, sizeof(g->upnp_status));
                emp_play_sfx(eng, EMP_SFX_POWERUP); return;
            }
            if (ui_hit(eng, 490, 224, 300, 34)) {
                g->online_gamemode = (g->online_gamemode + 1) % 3; emp_play_sfx(eng, EMP_SFX_COIN); return;
            }
            if (ui_hit(eng, 160, 276, 300, 36)) {
                g->online_is_host = true;
                g->online_active = emp_net_host(g->online_port);
                if (g->online_active) {
                    snprintf(g->upnp_status, sizeof(g->upnp_status), "HOSTING UDP:%u", g->online_port);
                    emp_play_sfx(eng, EMP_SFX_STAR);
                } else { emp_play_sfx(eng, EMP_SFX_HURT); }
                return;
            }
            if (ui_hit(eng, 490, 276, 300, 36)) {
                g->online_is_host = false;
                g->online_active = emp_net_join(g->online_ip, g->online_port);
                if (g->online_active) {
                    snprintf(g->upnp_status, sizeof(g->upnp_status), "JOINED %s:%u", g->online_ip, g->online_port);
                    emp_play_sfx(eng, EMP_SFX_STAR);
                } else { emp_play_sfx(eng, EMP_SFX_HURT); }
                return;
            }
            if (ui_hit(eng, 260, 392, 440, 40)) {
                g->hearts = 4; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                g->net_peer_seen = false;
                load_level(g, eng, g->selected_level);
                g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR); return;
            }
        }
        if (eng->input.enter_pressed) {
            g->hearts = 4; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
            load_level(g, eng, g->selected_level);
            g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
        }
        return;
    }

    if (g->mode == MODE_PROC_GEN) {
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            if (ui_hit(eng, 180, 224, 280, 30)) { g->pg_seed = (g->pg_seed * 1103515245 + 12345) & 0x7FFF; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 490, 224, 280, 30)) { g->pg_biome = (g->pg_biome + 1) % 5; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 180, 266, 280, 30)) { g->pg_diff = (g->pg_diff + 1) % 3; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 490, 266, 280, 30)) { g->pg_vert = (g->pg_vert + 1) % 3; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 180, 308, 280, 30)) { g->pg_dens = (g->pg_dens + 1) % 3; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 490, 308, 280, 30)) { g->pg_mutator = (g->pg_mutator + 1) % 4; emp_play_sfx(eng, EMP_SFX_POWERUP); return; }
            if (ui_hit(eng, 180, 350, 590, 30)) { g->pg_blender = !g->pg_blender; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 260, 400, 440, 40)) { eng->input.enter_pressed = true; }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            g->hearts = 3 + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
            g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
            load_proc_level(g, eng, (uint32_t)g->pg_seed, g->pg_biome, g->pg_diff, g->pg_vert, g->pg_dens, g->pg_blender, g->rhythm_mode);
            g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
        }
        return;
    }

    if (g->mode == MODE_ROGUELITE_DRAFT) {
        if (eng->input.mouse_left_pressed) {
            for (int i = 0; i < 3; i++) {
                if (ui_hit(eng, 180, 240 + i * 56, 600, 44)) {
                    if (i == 0) g->hearts++;
                    else if (i == 1) g->shop_flags |= SHOP_RAPID_BLASTER;
                    else g->shop_flags |= SHOP_TRIPLE_JUMP;
                    g->roguelite_floor++;
                    load_proc_level(g, eng, (uint32_t)time(NULL) + (uint32_t)g->roguelite_floor * 97u, g->roguelite_floor % 5,
                                    (g->roguelite_floor > 3) ? 2 : 1, 1, 2, g->roguelite_floor % 2 == 0, g->rhythm_mode);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_POWERUP); return;
                }
            }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            g->hearts++;
            g->roguelite_floor++;
            load_proc_level(g, eng, (uint32_t)time(NULL) + (uint32_t)g->roguelite_floor * 97u, g->roguelite_floor % 5, 1, 1, 2, true, g->rhythm_mode);
            g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_POWERUP);
        }
        return;
    }

    if (g->mode == MODE_CODEX) {
        if (eng->input.left_pressed && g->codex_page > 0) { g->codex_page--; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.right_pressed && g->codex_page < 4) { g->codex_page++; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            if (ui_hit(eng, 200, 410, 160, 30) && g->codex_page > 0) { g->codex_page--; emp_play_sfx(eng, EMP_SFX_LAND); }
            if (ui_hit(eng, 600, 410, 160, 30) && g->codex_page < 4) { g->codex_page++; emp_play_sfx(eng, EMP_SFX_LAND); }
        }
        return;
    }

    if (g->mode == MODE_ARCADE) {
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            for (int t = 0; t < 3; t++) {
                if (ui_hit(eng, 180 + t * 205, 198, 190, 28)) {
                    g->arcade_game = t; g->arc_x = 180.0f; g->arc_y = 290.0f; g->arc_vy = 0.0f;
                    g->arc_tx = 720.0f; g->arc_ty = 270.0f; g->arc_score = 0;
                    emp_play_sfx(eng, EMP_SFX_COIN); return;
                }
            }
        }
        if (g->arcade_game == 0) {
            g->arc_vy += 420.0f * dt;
            if (eng->input.jump_pressed || eng->input.mouse_left_pressed) { g->arc_vy = -190.0f; emp_play_sfx(eng, EMP_SFX_JUMP); }
            g->arc_y += g->arc_vy * dt;
            if (g->arc_y < 236.0f) g->arc_y = 236.0f;
            if (g->arc_y > 410.0f) { g->arc_y = 300.0f; g->arc_vy = 0.0f; g->arc_score = 0; }
            g->arc_tx -= 180.0f * dt;
            if (g->arc_tx < 160.0f) { g->arc_tx = 760.0f; g->arc_ty = 250.0f + (float)(rand() % 130); g->arc_score += 10; emp_play_sfx(eng, EMP_SFX_COIN); }
        } else if (g->arcade_game == 1) {
            if (eng->input.left) g->arc_x -= 220.0f * dt;
            if (eng->input.right) g->arc_x += 220.0f * dt;
            if (g->arc_x < 170.0f) g->arc_x = 170.0f;
            if (g->arc_x > 760.0f) g->arc_x = 760.0f;
            g->arc_tx += sinf(eng->time * 3.0f) * 140.0f * dt;
            if (eng->input.shoot_pressed || eng->input.jump_pressed) {
                if (fabsf(g->arc_x - g->arc_tx) < 48.0f) { g->arc_score += 25; g->arc_tx = 220.0f + (float)(rand() % 500); emp_play_sfx(eng, EMP_SFX_SQUISH); }
                else emp_play_sfx(eng, EMP_SFX_SHOOT);
            }
        } else {
            g->arc_vy += 380.0f * dt;
            g->arc_y += g->arc_vy * dt;
            g->arc_x += sinf(eng->time * 4.0f) * 120.0f * dt;
            if (g->arc_y > 410.0f) {
                g->arc_y = 240.0f; g->arc_vy = 0.0f; g->arc_score += 15; emp_play_sfx(eng, EMP_SFX_COIN);
            }
        }
        return;
    }

    if (g->mode == MODE_JUKEBOX) {
        if (eng->input.up_pressed) { g->jukebox_track = (g->jukebox_track + 4) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->jukebox_track = (g->jukebox_track + 1) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            for (int i = 0; i < 5; i++) {
                if (ui_hit(eng, 200, 240 + i * 38, 560, 32)) {
                    g->jukebox_track = i;
                    emp_play_sfx(eng, (EmpSfxId)(i % 6)); return;
                }
            }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) emp_play_sfx(eng, EMP_SFX_STAR);
        return;
    }

    if (g->mode == MODE_MODS) {
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            if (ui_hit(eng, 640, 200, 160, 28)) { g->mod_count = emp_list_mods(eng, g->mod_names); emp_play_sfx(eng, EMP_SFX_COIN); return; }
            for (int i = 0; i < g->mod_count; i++) {
                if (ui_hit(eng, 180, 244 + i * 32, 600, 26)) {
                    g->mod_selected = i;
                    load_proc_level(g, eng, (uint32_t)(9000 + i * 31), i % 5, 1, 1, 1, false, g->rhythm_mode);
                    snprintf(g->level_name, sizeof(g->level_name), "MOD: %s", g->mod_names[i]);
                    g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR); return;
                }
            }
        }
        return;
    }

    if (g->mode == MODE_BOSS_MAKER) {
        if (eng->input.mouse_left_pressed) {
            if (ui_hit(eng, 40, 470, 120, 30)) { g->mode = MODE_DLC_MENU; return; }
            if (ui_hit(eng, 200, 246, 560, 34)) { g->custom_boss_hp = 5 + ((g->custom_boss_hp - 5 + 5) % 25); emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 200, 294, 560, 34)) { g->custom_boss_spd = (g->custom_boss_spd % 3) + 1; emp_play_sfx(eng, EMP_SFX_COIN); return; }
            if (ui_hit(eng, 260, 370, 440, 42)) { eng->input.enter_pressed = true; }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            g->hearts = 4; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
            load_custom_boss_level(g, eng);
            g->mode = MODE_PLAYING; emp_play_sfx(eng, EMP_SFX_STAR);
        }
        return;
    }

    if (g->mode != MODE_PLAYING) {
        if (g->mode == MODE_VICTORY) g->credits_scroll += dt * 36.0f;
        if (g->mode == MODE_TITLE) {
            if (eng->input.up_pressed) { g->menu_cursor = (g->menu_cursor + 9) % 10; emp_play_sfx(eng, EMP_SFX_LAND); }
            if (eng->input.down_pressed) { g->menu_cursor = (g->menu_cursor + 1) % 10; emp_play_sfx(eng, EMP_SFX_LAND); }
            for (int i = 0; i < 10; i++) {
                int col = i / 5, row = i % 5;
                int bx = (col == 0) ? 130 : 490;
                int by = 266 + row * 40;
                if (ui_hit(eng, bx, by, 340, 34)) {
                    g->menu_cursor = i;
                    if (eng->input.mouse_left_pressed) {
                        if (i == 0 && eng->input.mouse_x < 168 && g->selected_level > 0) {
                            g->selected_level--; load_level(g, eng, g->selected_level); return;
                        }
                        if (i == 0 && eng->input.mouse_x > 432 && g->selected_level < g->max_unlocked_level) {
                            g->selected_level++; load_level(g, eng, g->selected_level); return;
                        }
                        eng->input.enter_pressed = true;
                    }
                }
            }
            if (eng->input.mouse_left_pressed && ui_hit(eng, 720, 54, 210, 30)) {
                g->code_len = 0; g->code_input[0] = '\0'; g->code_msg[0] = '\0';
                g->mode = MODE_REDEEM_MENU;
                return;
            }
            if (g->menu_cursor == 0 && g->max_unlocked_level > 0) {
                if (eng->input.left_pressed && g->selected_level > 0) {
                    g->selected_level--;
                    load_level(g, eng, g->selected_level);
                }
                if (eng->input.right_pressed && g->selected_level < g->max_unlocked_level) {
                    g->selected_level++;
                    load_level(g, eng, g->selected_level);
                }
            }
            if (eng->input.enter_pressed || eng->input.jump_pressed) {
                int extra_h = (g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0;
                if (g->menu_cursor == 0 || g->menu_cursor == 1) {
                    g->coop_mode = (g->menu_cursor == 1);
                    g->endless_mode = false; g->mega_mode = false; g->daily_mode = false; g->ed_testing = false; g->boss_rush_mode = false; g->in_sublevel = false;
                    g->hearts = (g->coop_mode ? 5 : 3) + extra_h;
                    g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                    g->speedrun_timer = 0.0f;
                    load_level(g, eng, g->selected_level);
                    g->mode = MODE_PLAYING;
                } else if (g->menu_cursor == 2) {
                    g->world_cursor = g->selected_level;
                    g->mode = MODE_WORLD_MAP;
                } else if (g->menu_cursor == 3) {
                    g->shop_cursor = 0;
                    g->mode = MODE_SHOP;
                } else if (g->menu_cursor == 4) {
                    g->comm_cursor = 0;
                    g->mode = MODE_COMMUNITY;
                } else if (g->menu_cursor == 5) {
                    g->ed_msg[0] = '\0';
                    g->mode = MODE_EDITOR;
                } else if (g->menu_cursor == 6) {
                    g->daily_mode = true; g->coop_mode = false; g->endless_mode = false; g->mega_mode = false; g->ed_testing = false; g->boss_rush_mode = false; g->in_sublevel = false;
                    g->hearts = 3 + extra_h; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                    g->speedrun_timer = 0.0f;
                    load_level(g, eng, 0);
                    g->mode = MODE_PLAYING;
                } else if (g->menu_cursor == 7) {
                    g->mode = MODE_TROPHIES;
                } else if (g->menu_cursor == 8) {
                    g->prev_menu = MODE_TITLE;
                    g->mode = MODE_CONTROLS;
                } else if (g->menu_cursor == 9) {
                    g->dlc_cursor = 0;
                    g->mode = MODE_DLC_MENU;
                }
            }
            return;
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed || eng->input.mouse_left_pressed) {
            if (g->mode == MODE_GAME_OVER || g->mode == MODE_VICTORY) {
                g->hearts = (g->coop_mode ? 5 : 3) + ((g->shop_flags & SHOP_EXTRA_HEART) ? 1 : 0);
                g->score = 0;
                g->coins_collected = 0;
                g->empathy_defeated = 0;
                g->speedrun_timer = 0.0f;
                g->credits_scroll = 0.0f;
                if (g->endless_mode) g->endless_wave = 1;
                if (g->ed_testing) load_editor_level(g, eng);
                else if (g->boss_rush_mode) load_boss_rush_wave(g, eng, 0);
                else load_level(g, eng, g->endless_mode ? 0 : g->level_idx);
                g->mode = MODE_PLAYING;
            } else if (g->mode == MODE_LEVEL_CLEAR) {
                if (g->ed_testing) {
                    g->ed_testing = false;
                    g->mode = MODE_EDITOR;
                } else {
                    if (g->endless_mode) g->endless_wave++;
                    load_level(g, eng, g->level_idx + 1);
                    g->mode = MODE_PLAYING;
                }
            }
        }
        return;
    }

    if (g->dialogue_active) {
        if (eng->input.enter_pressed || eng->input.jump_pressed || eng->input.mouse_left_pressed) {
            g->dialogue_active = false;
            emp_play_sfx(eng, EMP_SFX_COIN);
        }
        return;
    }

    if (eng->input.restart_pressed) {
        load_level(g, eng, g->level_idx);
        return;
    }

    if (g->speedrun_mode) g->speedrun_timer += dt;
    if (g->boss_rush_mode) g->boss_rush_timer += dt;

    /* Online UDP NetPacket Sync */
    if (g->online_active && emp_net_active()) {
        NetPacket pkt;
        pkt.magic = 0x484A4233u;
        pkt.x = g->player.x;
        pkt.y = g->player.y;
        pkt.facing = g->player.facing;
        pkt.score = g->score;
        pkt.mode_tag = g->online_gamemode;
        emp_net_send(&pkt, (int)sizeof(pkt));
        NetPacket rpkt;
        while (emp_net_recv(&rpkt, (int)sizeof(rpkt)) == (int)sizeof(rpkt)) {
            if (rpkt.magic == 0x484A4233u) {
                g->net_peer_x = rpkt.x;
                g->net_peer_y = rpkt.y;
                g->net_peer_facing = rpkt.facing;
                g->net_peer_score = rpkt.score;
                g->net_peer_seen = true;
            }
        }
    }

    /* Companion Pet Follow & Ability */
    if (g->pet_id > 0) {
        float tx = g->player.x - (float)g->player.facing * 42.0f;
        float ty = g->player.y - 14.0f + sinf(eng->time * 4.5f) * 6.0f;
        g->pet_x += (tx - g->pet_x) * fminf(1.0f, dt * 6.0f);
        g->pet_y += (ty - g->pet_y) * fminf(1.0f, dt * 6.0f);
        if (g->pet_cd > 0.0f) g->pet_cd -= dt;
        if (g->pet_id == 1 && g->pet_cd <= 0.0f && g->shot_count < MAX_SHOTS) {
            for (int i = 0; i < g->enemy_count; i++) {
                if (!g->enemies[i].dead && fabsf(g->enemies[i].x - g->pet_x) < 280.0f) {
                    PickleShot *sh = &g->shots[g->shot_count++];
                    sh->x = g->pet_x; sh->y = g->pet_y;
                    sh->vx = (g->enemies[i].x > g->pet_x ? 1.0f : -1.0f) * 460.0f;
                    sh->vy = -90.0f; sh->life = 1.6f;
                    g->pet_cd = 1.4f;
                    break;
                }
            }
        }
    }

    /* DLC Perks: G = Cycle Skins (0..6), B = Boss Rush Warp */
    if (g->dlc_unlocked) {
        if (eng->input.golden_pressed) {
            g->hero_skin = (g->hero_skin + 1) % 7;
            emp_play_sfx(eng, EMP_SFX_STAR);
            static const char *snames[7] = { "CLASSIC", "GOLDEN JELLY", "SHADES", "CYBER", "NINJA", "ASTRO", "CROWN" };
            add_popup(g, g->player.x + 24.0f, g->player.y - 16.0f, snames[g->hero_skin]);
        }
        if (eng->input.boss_rush_pressed) {
            int next_boss = ((g->level_idx / 10) + 1) * 10 - 1;
            if (next_boss <= g->level_idx) next_boss += 10;
            if (next_boss >= TOTAL_LEVELS) next_boss = 9;
            emp_play_sfx(eng, EMP_SFX_STAR);
            load_level(g, eng, next_boss);
            add_popup(g, g->player.x + 24.0f, g->player.y - 16.0f, "BOSS RUSH WARP!");
            return;
        }
    }

    /* Moving, Crumbling & Rhythm Platforms */
    bool rhythm_off = (((int)floorf(eng->time * 1.25f)) % 2) == 1;
    for (int i = 0; i < g->platform_count; i++) {
        Platform *pl = &g->platforms[i];
        emp_spring_step(&pl->jelly, 0.0f, 280.0f, 12.0f, dt);
        if (pl->style == TILE_RHYTHM) {
            pl->broken = rhythm_off;
        } else if (pl->style == TILE_MOVING) {
            pl->move_phase += dt * 1.8f;
            pl->x = pl->base_x + sinf(pl->move_phase) * pl->move_dx;
            pl->y = pl->base_y + cosf(pl->move_phase) * pl->move_dy;
        } else if (pl->style == TILE_CRUMBLE && pl->crumbling && !pl->broken) {
            pl->crumble_timer -= dt;
            if (pl->crumble_timer <= 0.0f) {
                pl->broken = true;
                g->shake_timer = 0.12f; g->shake_mag = 4.0f;
                spawn_particles(g, pl->x + pl->w * 0.5f, pl->y + 24.0f, 0, 12, 180.0f);
            }
        }
    }

    /* Update Weather Flakes */
    for (int w = 0; w < MAX_WEATHER; w++) {
        WeatherFlake *wf = &g->weather[w];
        wf->phase += dt * 2.5f;
        wf->x += (wf->vx + sinf(wf->phase) * 18.0f) * dt;
        wf->y += wf->vy * dt;
        if (wf->y > VIEW_H) { wf->y = -12.0f; wf->x = (float)(rand() % VIEW_W); }
        if (wf->x < -12.0f) wf->x = (float)VIEW_W;
    }

    if (g->shake_timer > 0.0f) g->shake_timer -= dt;

    /* Helper loop for P1 (and P2 if coop_mode) */
    for (int pidx = 0; pidx < (g->coop_mode ? 2 : 1); pidx++) {
        Player *p = (pidx == 0) ? &g->player : &g->p2;
        bool is_p2 = (pidx == 1);
        bool in_left  = is_p2 ? eng->input.p2_left : eng->input.left;
        bool in_right = is_p2 ? eng->input.p2_right : eng->input.right;
        bool in_jump  = is_p2 ? eng->input.p2_jump : eng->input.jump;
        bool in_jpress = is_p2 ? eng->input.p2_jump_pressed : eng->input.jump_pressed;
        bool in_shoot  = is_p2 ? eng->input.p2_shoot_pressed : eng->input.shoot_pressed;

        if (p->invuln > 0.0f) p->invuln -= dt;
        if (p->shoot_cd > 0.0f) p->shoot_cd -= dt;
        if (p->star > 0.0f) {
            p->star -= dt;
            if (p->star <= 0.0f) emp_set_music_track((g->level_idx + 1) % 10 == 0 ? 4 : ((g->level_idx / 20) % 4));
        }

        if (is_p2 && p->in_bubble) {
            p->bubble_timer -= dt;
            float tx = g->player.x - 36.0f;
            float ty = g->player.y - 36.0f;
            p->x += (tx - p->x) * fminf(1.0f, dt * 3.5f);
            p->y += (ty - p->y) * fminf(1.0f, dt * 3.5f);
            if (p->bubble_timer <= 0.0f || emp_aabb_overlap(p->x, p->y, p->w, p->h, g->player.x, g->player.y, g->player.w, g->player.h)) {
                p->in_bubble = false;
                p->vx = 0.0f; p->vy = -220.0f;
                p->invuln = 1.0f;
                emp_play_sfx(eng, EMP_SFX_BOING);
                spawn_particles(g, p->x + 24.0f, p->y + 24.0f, 3, 10, 160.0f);
            }
            continue;
        }

        if (p->coyote > 0.0f) p->coyote -= dt;
        if (p->jump_buf > 0.0f) p->jump_buf -= dt;
        if (in_jpress) p->jump_buf = 0.14f;

        emp_spring_step(&p->sx, 1.0f, 230.0f, 14.0f, dt);
        emp_spring_step(&p->sy, 1.0f, 230.0f, 14.0f, dt);

        if (in_shoot && p->has_blaster && p->shoot_cd <= 0.0f && g->shot_count < MAX_SHOTS) {
            p->shoot_cd = (g->shop_flags & SHOP_RAPID_BLASTER) ? 0.12f : 0.28f;
            PickleShot *sh = &g->shots[g->shot_count++];
            sh->x = p->x + (p->facing > 0 ? p->w : -16.0f);
            sh->y = p->y + 20.0f;
            sh->vx = (float)p->facing * 520.0f;
            sh->vy = -120.0f;
            sh->life = 2.0f;
            emp_play_sfx(eng, EMP_SFX_SHOOT);
        }

        float max_spd = p->star > 0.0f ? 400.0f : 325.0f;
        if (g->pg_mutator == 2) max_spd *= 1.35f;
        if (g->kart_mode) max_spd = 480.0f;
        float accel = p->grounded ? 2500.0f : 2000.0f;
        float fric  = p->grounded ? 2100.0f : 220.0f;
        if (p->grounded) {
            for (int i = 0; i < g->platform_count; i++) {
                Platform *pl = &g->platforms[i];
                if (!pl->broken && pl->style == TILE_ICE &&
                    p->x + p->w > pl->x && p->x < pl->x + pl->w && fabsf((p->y + p->h) - pl->y) < 6.0f) {
                    fric = 180.0f;
                    break;
                }
            }
        }

        if (g->kart_mode && !is_p2) {
            p->vx = 430.0f;
            p->facing = 1;
        } else if (in_left && !in_right) {
            p->vx -= accel * dt;
            if (p->vx < -max_spd) p->vx = -max_spd;
            p->facing = -1;
        } else if (in_right && !in_left) {
            p->vx += accel * dt;
            if (p->vx > max_spd) p->vx = max_spd;
            p->facing = 1;
        } else {
            if (fabsf(p->vx) <= fric * dt) p->vx = 0.0f;
            else p->vx -= (p->vx > 0 ? 1.0f : -1.0f) * fric * dt;
        }

        if (p->grounded && fabsf(p->vx) > 20.0f) {
            p->walk_phase += dt * 13.0f;
        }

        float jump_v = (g->pg_mutator == 3) ? -920.0f : -780.0f;
        if (p->jump_buf > 0.0f && p->coyote > 0.0f) {
            p->vy = jump_v;
            p->grounded = false;
            p->coyote = 0.0f;
            p->jump_buf = 0.0f;
            p->air_jumps = p->has_boots ? ((g->shop_flags & SHOP_TRIPLE_JUMP) ? 2 : 1) : 0;
            p->sx.val = 0.74f; p->sy.val = 1.32f;
            emp_play_sfx(eng, EMP_SFX_JUMP);
            spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h, 3, 6, 110.0f);
        } else if (in_jpress && !p->grounded && g->wall_jump_enabled && (in_left || in_right)) {
            p->vy = -740.0f;
            p->vx = in_left ? 300.0f : -300.0f;
            p->jump_buf = 0.0f;
            p->sx.val = 0.72f; p->sy.val = 1.32f;
            emp_play_sfx(eng, EMP_SFX_BOING);
            spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h * 0.5f, 3, 8, 130.0f);
        } else if (in_jpress && !p->grounded && p->air_jumps > 0) {
            p->air_jumps--;
            p->vy = -720.0f;
            p->jump_buf = 0.0f;
            p->sx.val = 0.72f; p->sy.val = 1.34f;
            emp_play_sfx(eng, EMP_SFX_BOING);
            spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h, 0, 10, 140.0f);
        }

        float grav = (g->pg_mutator == 1) ? 760.0f : 1280.0f;
        if (!in_jump && p->vy < -280.0f) grav = 1750.0f;
        p->vy += grav * dt;
        if (p->vy > 920.0f) p->vy = 920.0f;

        p->x += p->vx * dt;
        if (p->x < 0.0f) { p->x = 0.0f; p->vx = 0.0f; }
        if (p->x + p->w > g->level_width) { p->x = g->level_width - p->w; p->vx = 0.0f; }

        for (int i = 0; i < g->platform_count; i++) {
            Platform *pl = &g->platforms[i];
            if (pl->broken) continue;
            bool one_way = (pl->style != TILE_QBLOCK && pl->h <= 48.0f);
            if (one_way) continue;
            if (emp_aabb_overlap(p->x, p->y, p->w, p->h, pl->x, pl->y, pl->w, pl->h)) {
                float overlap_top = (p->y + p->h) - pl->y;
                if (overlap_top > 0.0f && overlap_top <= 10.0f && p->vy >= 0.0f) {
                    p->y = pl->y - p->h;
                } else {
                    if (p->vx > 0.0f) p->x = pl->x - p->w;
                    else if (p->vx < 0.0f) p->x = pl->x + pl->w;
                    p->vx = 0.0f;
                }
            }
        }

        bool was_grounded = p->grounded;
        float prev_bottom = p->y + p->h;
        p->grounded = false;
        p->y += p->vy * dt;

        for (int i = 0; i < g->platform_count; i++) {
            Platform *pl = &g->platforms[i];
            if (pl->broken) continue;
            bool one_way = (pl->style != TILE_QBLOCK && pl->h <= 48.0f);
            if (emp_aabb_overlap(p->x, p->y, p->w, p->h, pl->x, pl->y, pl->w, pl->h)) {
                if (p->vy > 0.0f && (!one_way || prev_bottom <= pl->y + 12.0f)) {
                    p->y = pl->y - p->h;
                    if (pl->style == TILE_BOUNCE) {
                        p->vy = -880.0f;
                        pl->jelly.vel = 240.0f;
                        p->sx.val = 0.68f; p->sy.val = 1.42f;
                        emp_play_sfx(eng, EMP_SFX_BOING);
                        spawn_particles(g, p->x + p->w * 0.5f, pl->y, 2, 12, 180.0f);
                    } else {
                        if (pl->style == TILE_CRUMBLE && !pl->crumbling) {
                            pl->crumbling = true;
                            pl->crumble_timer = 0.55f;
                        }
                        if (!was_grounded && p->vy > 180.0f) {
                            p->sx.val = 1.30f; p->sy.val = 0.72f;
                            pl->jelly.vel = fminf(180.0f, p->vy * 0.25f);
                            emp_play_sfx(eng, EMP_SFX_LAND);
                        }
                        p->vy = 0.0f;
                        p->grounded = true;
                        p->coyote = 0.14f;
                    }
                } else if (p->vy < 0.0f && !one_way) {
                    p->y = pl->y + pl->h;
                    p->vy = 45.0f;
                    pl->jelly.vel = -160.0f;
                    if (pl->style == TILE_QBLOCK && !pl->used) {
                        pl->used = true;
                        emp_play_sfx(eng, EMP_SFX_BONK);
                        if (pl->reward == REWARD_STAR) {
                            p->star = 8.0f;
                            emp_set_music_track(5);
                            emp_play_sfx(eng, EMP_SFX_STAR);
                            add_popup(g, pl->x + pl->w * 0.5f, pl->y - 14.0f, "JELLY STAR RUSH!");
                            spawn_particles(g, pl->x + pl->w * 0.5f, pl->y, 0, 18, 220.0f);
                        } else if (pl->reward == REWARD_BLASTER) {
                            p->has_blaster = true;
                            emp_play_sfx(eng, EMP_SFX_POWERUP);
                            add_popup(g, pl->x + pl->w * 0.5f, pl->y - 14.0f, "PICKLE BLASTER (F)!");
                            spawn_particles(g, pl->x + pl->w * 0.5f, pl->y, 0, 14, 180.0f);
                        } else if (pl->reward == REWARD_WINGS || pl->reward == REWARD_BOOTS) {
                            p->has_boots = true;
                            p->air_jumps = 1;
                            emp_play_sfx(eng, EMP_SFX_POWERUP);
                            add_popup(g, pl->x + pl->w * 0.5f, pl->y - 14.0f, "JET JELLY WINGS!");
                            spawn_particles(g, pl->x + pl->w * 0.5f, pl->y, 0, 14, 180.0f);
                        } else {
                            g->coins_collected += 3;
                            g->score += 300;
                            emp_play_sfx(eng, EMP_SFX_COIN);
                            add_popup(g, pl->x + pl->w * 0.5f, pl->y - 14.0f, "+3 COINS!");
                            spawn_particles(g, pl->x + pl->w * 0.5f, pl->y, 0, 14, 180.0f);
                        }
                    }
                }
            }
        }

        /* Fall into pit */
        if (p->y > VIEW_H + 80.0f) {
            if (is_p2 && g->hearts > 1) {
                g->hearts--;
                p->in_bubble = true;
                p->bubble_timer = 2.5f;
                emp_play_sfx(eng, EMP_SFX_HURT);
            } else {
                g->hearts--;
                g->level_took_hit = true;
                emp_play_sfx(eng, EMP_SFX_HURT);
                if (g->hearts <= 0) {
                    g->mode = MODE_GAME_OVER;
                    return;
                }
                if (g->checkpoint_active) {
                    p->x = g->checkpoint_x;
                    p->y = g->checkpoint_y - 20.0f;
                } else {
                    p->x = fmaxf(40.0f, p->x - 160.0f);
                    p->y = 80.0f;
                }
                p->vx = 0.0f; p->vy = 0.0f;
                p->invuln = 1.5f;
            }
        }
    }

    /* Co-op Head-Bounce Boost */
    if (g->coop_mode && !g->p2.in_bubble) {
        if (g->player.vy > 0.0f && emp_aabb_overlap(g->player.x + 6, g->player.y + g->player.h - 10, g->player.w - 12, 14, g->p2.x + 6, g->p2.y, g->p2.w - 12, 18)) {
            g->player.vy = -820.0f;
            emp_play_sfx(eng, EMP_SFX_BOING);
            add_popup(g, g->player.x + 24.0f, g->player.y - 10.0f, "BRO BOOST!");
        } else if (g->p2.vy > 0.0f && emp_aabb_overlap(g->p2.x + 6, g->p2.y + g->p2.h - 10, g->p2.w - 12, 14, g->player.x + 6, g->player.y, g->player.w - 12, 18)) {
            g->p2.vy = -820.0f;
            emp_play_sfx(eng, EMP_SFX_BOING);
            add_popup(g, g->p2.x + 24.0f, g->p2.y - 10.0f, "BRO BOOST!");
        }
    }

    /* Record Speedrun Ghost (P1) */
    if (g->speedrun_mode && g->ghost_frame_idx < MAX_GHOST_FRAMES) {
        g->ghost_rec[g->ghost_frame_idx].x = g->player.x;
        g->ghost_rec[g->ghost_frame_idx].y = g->player.y;
        g->ghost_rec[g->ghost_frame_idx].facing = g->player.facing;
        g->ghost_rec[g->ghost_frame_idx].active = true;
        g->ghost_frame_idx++;
        g->ghost_rec_len = g->ghost_frame_idx;
    }

    Player *p = &g->player;

    /* Warp Pipe Sublevel Enter / Exit */
    if (g->has_pipe && !g->pipe_used && eng->input.down_pressed &&
        emp_aabb_overlap(p->x, p->y, p->w, p->h, g->pipe_x - 8.0f, g->pipe_y - 16.0f, 80.0f, 96.0f)) {
        emp_play_sfx(eng, EMP_SFX_POWERUP);
        unlock_trophy(g, 6, "PIPE EXPLORER");
        if (!g->in_sublevel) {
            load_sublevel(g, eng);
            add_popup(g, g->player.x + 24.0f, g->player.y - 14.0f, "SECRET COIN VAULT!");
            return;
        } else {
            float rx = g->sub_return_x, ry = g->sub_return_y;
            int ridx = g->sub_return_idx;
            bool had_b = p->has_boots, had_bl = p->has_blaster;
            g->in_sublevel = false;
            load_level(g, eng, ridx);
            g->pipe_used = true;
            g->player.x = rx; g->player.y = ry;
            g->player.has_boots = had_b; g->player.has_blaster = had_bl;
            add_popup(g, g->player.x + 24.0f, g->player.y - 14.0f, "RETURNED TO STAGE!");
            return;
        }
    }

    /* Power-Up Item Pickup */
    if (g->boot_active && emp_aabb_overlap(p->x, p->y, p->w, p->h, g->boot_x, g->boot_y, 32.0f, 32.0f)) {
        g->boot_active = false;
        if (g->boot_type == REWARD_BLASTER) {
            p->has_blaster = true;
            emp_play_sfx(eng, EMP_SFX_POWERUP);
            add_popup(g, g->boot_x + 16.0f, g->boot_y - 10.0f, "PICKLE BLASTER (F)!");
        } else if (g->boot_type == REWARD_STAR) {
            p->star = 8.0f;
            emp_set_music_track(5);
            emp_play_sfx(eng, EMP_SFX_STAR);
            add_popup(g, g->boot_x + 16.0f, g->boot_y - 10.0f, "JELLY STAR RUSH!");
        } else {
            p->has_boots = true;
            p->air_jumps = (g->shop_flags & SHOP_TRIPLE_JUMP) ? 2 : 1;
            emp_play_sfx(eng, EMP_SFX_POWERUP);
            add_popup(g, g->boot_x + 16.0f, g->boot_y - 10.0f, "JET JELLY WINGS!");
        }
        spawn_particles(g, g->boot_x + 16.0f, g->boot_y + 16.0f, 0, 14, 180.0f);
    }

    /* Mid-Level Checkpoint Flag */
    if (g->has_checkpoint && !g->checkpoint_active &&
        emp_aabb_overlap(p->x, p->y, p->w, p->h, g->checkpoint_x, g->checkpoint_y, 32.0f, 64.0f)) {
        g->checkpoint_active = true;
        emp_play_sfx(eng, EMP_SFX_COIN);
        add_popup(g, g->checkpoint_x + 16.0f, g->checkpoint_y - 14.0f, "CHECKPOINT!");
        spawn_particles(g, g->checkpoint_x + 16.0f, g->checkpoint_y + 20.0f, 0, 14, 180.0f);
    }

    /* Coins (P1 or P2) + Magnet */
    for (int pidx = 0; pidx < (g->coop_mode ? 2 : 1); pidx++) {
        Player *cp = (pidx == 0) ? &g->player : &g->p2;
        if (cp->in_bubble) continue;
        float pcx = cp->x + cp->w * 0.5f;
        float pcy = cp->y + cp->h * 0.5f;
        for (int i = 0; i < g->coin_count; i++) {
            Coin *c = &g->coins[i];
            if (c->collected) continue;
            float dx = pcx - c->x;
            float dy = pcy - c->y;
            float d2 = dx * dx + dy * dy;
            if ((g->shop_flags & SHOP_MAGNET) && d2 < 180.0f * 180.0f && d2 > 1.0f) {
                float d = sqrtf(d2);
                c->x += (dx / d) * 280.0f * dt;
                c->y += (dy / d) * 280.0f * dt;
            }
            if (d2 < 38.0f * 38.0f) {
                c->collected = true;
                g->coins_collected++;
                g->bank_coins++;
                g->score += 100;
                emp_play_sfx(eng, EMP_SFX_COIN);
                add_popup(g, c->x, c->y - 12.0f, "+100");
                spawn_particles(g, c->x, c->y, 0, 8, 140.0f);
                if (g->coins_collected >= 25) unlock_trophy(g, 1, "COIN HOARDER");
            }
        }
    }

    /* Pickle Blaster Projectiles */
    for (int i = g->shot_count - 1; i >= 0; i--) {
        PickleShot *sh = &g->shots[i];
        sh->x += sh->vx * dt;
        sh->vy += 800.0f * dt;
        sh->y += sh->vy * dt;
        sh->life -= dt;
        if (sh->y > 436.0f) { sh->y = 436.0f; sh->vy = -340.0f; }
        for (int ei = 0; ei < g->enemy_count; ei++) {
            Enemy *e = &g->enemies[ei];
            if (e->dead) continue;
            if (emp_aabb_overlap(sh->x, sh->y, 20.0f, 20.0f, e->x, e->y, e->w, e->h)) {
                e->hp--;
                sh->life = 0.0f;
                emp_play_sfx(eng, EMP_SFX_SQUISH);
                if (e->hp <= 0) {
                    e->dead = true; e->squish_timer = 0.5f;
                    g->empathy_defeated++;
                    g->score += (e->type == ENEMY_BOSS) ? 1000 : 200;
                    spawn_particles(g, e->x + e->w * 0.5f, e->y + e->h * 0.5f, 1, 14, 210.0f);
                    unlock_trophy(g, 3, "PICKLE SNIPER");
                    if (g->boss_rush_mode && e->type == ENEMY_BOSS) {
                        if (g->boss_rush_wave + 1 < 5) {
                            load_boss_rush_wave(g, eng, g->boss_rush_wave + 1);
                            return;
                        } else {
                            unlock_trophy(g, 2, "BOSS SLAYER");
                            write_save(g, eng);
                            g->mode = MODE_VICTORY; g->credits_scroll = 0.0f;
                            return;
                        }
                    }
                } else {
                    e->hurt_flash = 0.25f;
                }
                break;
            }
        }
        if (sh->life <= 0.0f) g->shots[i] = g->shots[--g->shot_count];
    }

    /* Empathy Enemies */
    for (int i = 0; i < g->enemy_count; i++) {
        Enemy *e = &g->enemies[i];
        if (e->dead) {
            e->squish_timer -= dt;
            continue;
        }
        if (e->hurt_flash > 0.0f) e->hurt_flash -= dt;
        e->phase += dt * 6.0f;

        e->x += e->vx * dt;
        if (e->x <= e->min_x) { e->x = e->min_x; e->vx = fabsf(e->vx); }
        if (e->x + e->w >= e->max_x) { e->x = e->max_x - e->w; e->vx = -fabsf(e->vx); }

        if (e->type == ENEMY_DRONE) {
            e->y += sinf(e->phase * 0.7f) * 65.0f * dt;
        } else if (e->type == ENEMY_HOPPER || e->type == ENEMY_BOSS) {
            e->vy += 1200.0f * dt;
            e->y += e->vy * dt;
            float gy = (e->type == ENEMY_BOSS)
                ? (456.0f - e->h)
                : find_ground_y(g, e->x + e->w * 0.5f, e->y + e->h, e->h);
            if (e->y >= gy) {
                e->y = gy;
                e->vy = (e->type == ENEMY_BOSS) ? -340.0f : -360.0f;
            }
        }

        if (e->type == ENEMY_BOSS) {
            e->attack_timer += dt;
            if (e->attack_timer >= 2.2f) {
                e->attack_timer = 0.0f;
                for (int dir = -1; dir <= 1; dir += 2) {
                    if (g->shockwave_count < MAX_SHOCKWAVES) {
                        Shockwave *sw = &g->shockwaves[g->shockwave_count++];
                        sw->x = e->x + e->w * 0.5f - 14.0f;
                        sw->y = e->y + e->h - 32.0f;
                        sw->vx = (float)dir * 260.0f;
                        sw->life = 2.5f;
                    }
                }
                emp_play_sfx(eng, EMP_SFX_BONK);
                spawn_particles(g, e->x + e->w * 0.5f, e->y + e->h, 2, 10, 160.0f);
            }
        }

        for (int pidx = 0; pidx < (g->coop_mode ? 2 : 1); pidx++) {
            Player *ep = (pidx == 0) ? &g->player : &g->p2;
            if (ep->in_bubble || e->dead) continue;
            if (emp_aabb_overlap(ep->x + 4, ep->y + 4, ep->w - 8, ep->h - 4, e->x, e->y, e->w, e->h)) {
                bool is_stomp = (ep->vy > 0.0f) && ((ep->y + ep->h - ep->vy * dt) <= e->y + e->h * 0.62f);
                bool invincible_stomp = (ep->star > 0.0f || g->hero_skin == 1);
                bool shield_block = (e->type == ENEMY_SHIELD && !invincible_stomp && !is_stomp &&
                                     ((e->vx > 0.0f && ep->x > e->x) || (e->vx < 0.0f && ep->x < e->x)));
                if ((e->type == ENEMY_SPIKY || e->type == ENEMY_LAVA || shield_block) && !invincible_stomp) {
                    hurt_player_unit(g, eng, ep, pidx == 1);
                } else if (invincible_stomp || is_stomp) {
                    e->hp--;
                    ep->vy = -520.0f;
                    ep->sx.val = 1.32f; ep->sy.val = 0.68f;
                    emp_play_sfx(eng, EMP_SFX_SQUISH);
                    if (e->hp <= 0) {
                        e->dead = true;
                        e->squish_timer = 0.5f;
                        g->empathy_defeated++;
                        int pts = (e->type == ENEMY_BOSS) ? 1000 : 200;
                        g->score += pts;
                        if (e->type == ENEMY_BOSS) {
                            g->shake_timer = 0.35f; g->shake_mag = 9.0f;
                            g->coins_collected += 10;
                            g->bank_coins += 10;
                            unlock_trophy(g, 2, "BOSS SLAYER");
                            if (g->boss_rush_mode) {
                                if (g->boss_rush_wave + 1 < 5) {
                                    load_boss_rush_wave(g, eng, g->boss_rush_wave + 1);
                                    return;
                                } else {
                                    write_save(g, eng);
                                    g->mode = MODE_VICTORY; g->credits_scroll = 0.0f;
                                    return;
                                }
                            }
                        }
                        char msg[40];
                        snprintf(msg, sizeof(msg), "EMPATHY SQUISHED +%d", pts);
                        add_popup(g, e->x + e->w * 0.5f, e->y - 8.0f, msg);
                        spawn_particles(g, e->x + e->w * 0.5f, e->y + e->h * 0.5f, 1, e->type == ENEMY_BOSS ? 26 : 14, 230.0f);
                    } else {
                        e->hurt_flash = 0.28f;
                        char msg[32];
                        snprintf(msg, sizeof(msg), "BONK! %d HP LEFT", e->hp);
                        add_popup(g, e->x + e->w * 0.5f, e->y - 10.0f, msg);
                        spawn_particles(g, e->x + e->w * 0.5f, e->y + 12.0f, 2, 10, 180.0f);
                        if (e->type == ENEMY_BOSS && e->hp == 1) {
                            add_enemy(g, ENEMY_PATROL, e->x - 40.0f, 410.0f, e->min_x, e->max_x, 1.2f);
                        }
                    }
                } else {
                    hurt_player_unit(g, eng, ep, pidx == 1);
                }
            }
        }
    }

    /* Boss Shockwaves */
    for (int i = g->shockwave_count - 1; i >= 0; i--) {
        Shockwave *sw = &g->shockwaves[i];
        sw->x += sw->vx * dt;
        sw->life -= dt;
        for (int pidx = 0; pidx < (g->coop_mode ? 2 : 1); pidx++) {
            Player *sp = (pidx == 0) ? &g->player : &g->p2;
            if (!sp->in_bubble && emp_aabb_overlap(sp->x + 6, sp->y + 6, sp->w - 12, sp->h - 8, sw->x, sw->y, 28.0f, 28.0f)) {
                hurt_player_unit(g, eng, sp, pidx == 1);
                sw->life = 0.0f;
            }
        }
        if (sw->life <= 0.0f) {
            g->shockwaves[i] = g->shockwaves[--g->shockwave_count];
        }
    }

    /* Goal Flag */
    if (fabsf((p->x + p->w * 0.5f) - g->flag_x) < 40.0f && p->y + p->h > g->flag_y - 180.0f) {
        emp_play_sfx(eng, EMP_SFX_WIN);
        g->score += 500;
        if (g->score > g->best_score) g->best_score = g->score;
        unlock_trophy(g, 0, "FIRST CLEAR");
        if (!g->level_took_hit) unlock_trophy(g, 4, "UNTOUCHABLE");
        if (g->coop_mode) unlock_trophy(g, 5, "CO-OP BROS");
        if (g->daily_mode) unlock_trophy(g, 7, "DAILY HERO");
        if (g->mega_mode && g->level_idx >= 99) unlock_trophy(g, 8, "MEGA 100");
        if (g->speedrun_mode && g->speedrun_timer < 25.0f) unlock_trophy(g, 9, "SPEED DEMON");
        if (g->speedrun_mode && (g->ghost_best_len == 0 || g->ghost_rec_len < g->ghost_best_len)) {
            memcpy(g->ghost_best, g->ghost_rec, (size_t)g->ghost_rec_len * sizeof(GhostFrame));
            g->ghost_best_len = g->ghost_rec_len;
        }
        if (!g->mega_mode && !g->endless_mode && !g->daily_mode && !g->ed_testing && g->level_idx < TOTAL_LEVELS) {
            uint8_t stars = 1;
            if (g->coins_collected >= 5) stars |= 2;
            if (!g->level_took_hit) stars |= 4;
            g->level_stars[g->level_idx] |= stars;
            if (g->level_idx + 1 > g->max_unlocked_level && g->level_idx + 1 < TOTAL_LEVELS) {
                g->max_unlocked_level = g->level_idx + 1;
            }
        } else if (g->mega_mode) {
            if (g->level_idx + 1 > g->mega_max_level && g->level_idx + 1 < TOTAL_MEGA_LEVELS) {
                g->mega_max_level = g->level_idx + 1;
            }
        }
        write_save(g, eng);
        spawn_particles(g, g->flag_x, g->flag_y - 120.0f, 0, 24, 240.0f);
        if (g->roguelite_mode) {
            g->mode = MODE_ROGUELITE_DRAFT;
        } else if (g->story_act > 0 && g->story_act < 3) {
            start_story_act(g, eng, g->story_act + 1);
        } else if (g->story_act == 3 || g->story_act == 4) {
            g->story_act = 0; g->mode = MODE_VICTORY; g->credits_scroll = 0.0f;
        } else if (g->weekly_mode || g->kart_mode) {
            g->mode = MODE_LEVEL_CLEAR;
        } else if (g->endless_mode || g->daily_mode) {
            g->mode = MODE_LEVEL_CLEAR;
        } else if (g->mega_mode) {
            if (g->level_idx < TOTAL_MEGA_LEVELS - 1) g->mode = MODE_LEVEL_CLEAR;
            else { unlock_trophy(g, 11, "MEGA KING"); g->mode = MODE_VICTORY; g->credits_scroll = 0.0f; }
        } else {
            if (g->level_idx < TOTAL_LEVELS - 1) g->mode = MODE_LEVEL_CLEAR;
            else { unlock_trophy(g, 10, "JELLY KING"); g->mode = MODE_VICTORY; g->credits_scroll = 0.0f; }
        }
    }

    /* Particles */
    for (int i = g->particle_count - 1; i >= 0; i--) {
        Particle *pt = &g->particles[i];
        pt->x += pt->vx * dt;
        pt->y += pt->vy * dt;
        pt->vy += 500.0f * dt;
        pt->life -= dt;
        if (pt->life <= 0.0f) {
            g->particles[i] = g->particles[--g->particle_count];
        }
    }

    /* Popups */
    for (int i = g->popup_count - 1; i >= 0; i--) {
        Popup *pp = &g->popups[i];
        pp->y += pp->vy * dt;
        pp->life -= dt;
        if (pp->life <= 0.0f) {
            g->popups[i] = g->popups[--g->popup_count];
        }
    }

    /* Smooth Co-Op Camera */
    float focus_x = g->coop_mode ? ((g->player.x + g->p2.x) * 0.5f) : p->x;
    float target_cam = focus_x - (float)VIEW_W * 0.36f;
    if (target_cam < 0.0f) target_cam = 0.0f;
    if (target_cam > g->level_width - VIEW_W) target_cam = g->level_width - VIEW_W;
    eng->cam_x += (target_cam - eng->cam_x) * fminf(1.0f, dt * 8.0f);
    if (g->shake_timer > 0.0f) {
        eng->cam_y = ((float)(rand() % 11) - 5.0f) * (g->shake_mag * 0.2f);
    } else {
        eng->cam_y = 0.0f;
    }
}

static void game_render(EmpEngine *eng, void *user) {
    GameState *g = (GameState *)user;
    SpriteBank *s = &g->spr;

    emp_clear_gradient(eng, g->sky_top, g->sky_bot);

    for (int i = 0; i < 8; i++) {
        float span = (float)(VIEW_W + 260);
        float cx = fmodf((float)(i * 310) - eng->cam_x * 0.25f, span);
        if (cx < 0.0f) cx += span;
        cx -= 130.0f;
        float cy = 36.0f + (float)(i % 3) * 44.0f;
        emp_draw_sprite(eng, &s->cloud, cx, cy, false);
    }

    for (int i = 0; i < 7; i++) {
        float span = (float)(VIEW_W + 400);
        float hx = fmodf((float)(i * 390) - eng->cam_x * 0.45f, span);
        if (hx < 0.0f) hx += span;
        hx -= 200.0f;
        emp_draw_sprite(eng, &s->hill, hx, (float)VIEW_H - 135.0f, false);
    }

    if (g->mode == MODE_EDITOR) {
        float cam_off = (float)((g->ed_cx > 12) ? (g->ed_cx - 12) * 48 : 0);
        if (cam_off > ED_COLS * 48.0f - VIEW_W) cam_off = ED_COLS * 48.0f - VIEW_W;
        for (int c = 0; c < ED_COLS; c++) {
            int sx = c * 48 - (int)cam_off;
            if (sx < -48 || sx > VIEW_W) continue;
            for (int r = 0; r < ED_ROWS; r++) {
                int sy = r * 48;
                uint8_t b = g->editor_grid[c][r];
                if (b == 1) emp_draw_sprite(eng, &s->tile[TILE_LIME], (float)sx, (float)sy, false);
                else if (b == 2) emp_draw_sprite(eng, &s->tile[TILE_QBLOCK], (float)sx, (float)sy, false);
                else if (b == 3) emp_draw_sprite(eng, &s->tile[TILE_BOUNCE], (float)sx, (float)sy, false);
                else if (b == 4) emp_draw_sprite(eng, &s->tile[TILE_MOVING], (float)sx, (float)sy, false);
                else if (b == 5) emp_draw_sprite(eng, &s->tile[TILE_CRUMBLE], (float)sx, (float)sy, false);
                else if (b == 6) emp_draw_sprite(eng, &s->coin[0], (float)sx + 8.0f, (float)sy + 8.0f, false);
                else if (b == 7) emp_draw_sprite(eng, &s->emp_patrol[0], (float)sx, (float)sy, false);
                else if (b == 8) emp_draw_sprite(eng, &s->emp_hopper[0], (float)sx, (float)sy, false);
                else if (b == 9) emp_draw_sprite(eng, &s->emp_spiky[0], (float)sx, (float)sy, false);
                else if (b == 10) emp_draw_sprite(eng, &s->pickle_blaster, (float)sx + 8.0f, (float)sy + 8.0f, false);
                else if (b == 11) emp_draw_sprite(eng, &s->flag_banner[0], (float)sx + 8.0f, (float)sy + 8.0f, false);
            }
        }
        int cur_sx = g->ed_cx * 48 - (int)cam_off;
        int cur_sy = g->ed_cy * 48;
        emp_draw_rect_alpha(eng, cur_sx, cur_sy, 48, 48, 0x80F43F5Eu);

        static const char *BRUSHES[12] = {
            "ERASER", "LIME TILE", "Q-BLOCK", "BOUNCE PAD", "MOVING PLAT", "CRUMBLE",
            "COIN", "PATROL", "HOPPER", "SPIKY", "BLASTER", "GOAL FLAG"
        };
        emp_draw_rect_alpha(eng, 0, 0, VIEW_W, 44, 0xCC1E1B4Bu);
        char ebuf[128];
        snprintf(ebuf, sizeof(ebuf), "LEVEL EDITOR  |  BRUSH (Q/E): [%s]  |  %s", BRUSHES[g->ed_brush], g->ed_msg);
        emp_draw_text(eng, &s->font_atlas, ebuf, 14, 14, 1);
        emp_draw_rect_alpha(eng, 0, VIEW_H - 34, VIEW_W, 34, 0xCC0F172Au);
        emp_draw_text_centered(eng, &s->font_atlas, "LMB/SPACE: PLACE   RMB: ERASE   TAB: PLAYTEST   C/V: COPY/PASTE CODE   ESC: MENU", VIEW_W / 2, VIEW_H - 24, 1);
        return;
    }

    for (int w = 0; w < MAX_WEATHER; w++) {
        emp_draw_sprite(eng, &s->weather_flake, g->weather[w].x, g->weather[w].y, false);
    }

    for (int i = 0; i < g->platform_count; i++) {
        const Platform *pl = &g->platforms[i];
        if (pl->broken) {
            if (pl->style == TILE_RHYTHM) {
                emp_draw_sprite_tiled_world(eng, &s->tile_rhythm_off, pl->x, pl->y, pl->w, pl->h);
            }
            continue;
        }
        TileStyle st = pl->used ? TILE_USED : pl->style;
        float jx = (pl->style == TILE_CRUMBLE && pl->crumbling) ? (((int)(eng->time * 45.0f) & 1) ? 3.0f : -3.0f) : 0.0f;
        emp_draw_sprite_tiled_world(eng, &s->tile[st], pl->x + jx, pl->y + pl->jelly.val, pl->w, pl->h);
    }

    if (g->has_pipe) {
        emp_draw_sprite_world(eng, &s->warp_pipe, g->pipe_x, g->pipe_y, false);
    }
    if (g->has_checkpoint) {
        emp_draw_sprite_world(eng, g->checkpoint_active ? &s->checkpoint_on : &s->checkpoint_off,
                              g->checkpoint_x, g->checkpoint_y, false);
    }
    if (g->boot_active) {
        float bbob = sinf(eng->time * 4.5f) * 4.0f;
        const EmpSprite *pspr = &s->boot_powerup;
        if (g->boot_type == REWARD_BLASTER) pspr = &s->pickle_blaster;
        else if (g->boot_type == REWARD_WINGS) pspr = &s->wings_powerup;
        else if (g->boot_type == REWARD_STAR) pspr = &s->star_powerup;
        emp_draw_sprite_world(eng, pspr, g->boot_x, g->boot_y + bbob, false);
    }

    emp_draw_sprite_world(eng, &s->flag_pole, g->flag_x - 12.0f, g->flag_y - 180.0f, false);
    int bframe = ((int)(eng->time * 5.0f)) & 1;
    emp_draw_sprite_world(eng, &s->flag_banner[bframe], g->flag_x + 2.0f, g->flag_y - 166.0f, false);

    for (int i = 0; i < g->coin_count; i++) {
        const Coin *c = &g->coins[i];
        if (c->collected) continue;
        float bob = sinf(eng->time * 4.2f + c->phase) * 4.0f;
        int cf = ((int)(eng->time * 7.0f + c->phase)) & 3;
        emp_draw_sprite_world(eng, &s->coin[cf], c->x - 14.0f, c->y - 14.0f + bob, false);
    }

    for (int i = 0; i < g->enemy_count; i++) {
        const Enemy *e = &g->enemies[i];
        if (e->dead) {
            if (e->squish_timer > 0.0f) {
                emp_draw_sprite_scaled_world(eng, &s->emp_squished, e->x + e->w * 0.5f, e->y + e->h, 1.15f, 1.0f, false, 255);
            }
            continue;
        }
        int ef = ((int)(e->phase * 0.9f)) & 1;
        const EmpSprite *espr = &s->emp_patrol[ef];
        if (e->type == ENEMY_HOPPER) espr = &s->emp_hopper[ef];
        else if (e->type == ENEMY_BOSS) espr = &s->emp_boss[ef];
        else if (e->type == ENEMY_SPIKY) espr = &s->emp_spiky[ef];
        else if (e->type == ENEMY_DRONE) espr = &s->emp_drone[ef];
        else if (e->type == ENEMY_LAVA) espr = &s->emp_lava[ef];
        else if (e->type == ENEMY_SHIELD) espr = &s->emp_shield[ef];

        float sx = 1.0f + sinf(e->phase) * 0.06f;
        float sy = 1.0f - sinf(e->phase) * 0.06f;
        uint8_t alpha = (e->hurt_flash > 0.0f && (((int)(eng->time * 30.0f)) & 1)) ? 140 : 255;
        emp_draw_sprite_scaled_world(eng, espr, e->x + e->w * 0.5f, e->y + e->h, sx, sy, e->vx < 0.0f, alpha);

        const EmpSprite *badge = (e->type == ENEMY_BOSS) ? &s->badge_boss : &s->badge_empathy;
        emp_draw_sprite_world(eng, badge, e->x + e->w * 0.5f - (float)badge->w * 0.5f, e->y - 24.0f, false);
    }

    for (int i = 0; i < g->shockwave_count; i++) {
        const Shockwave *sw = &g->shockwaves[i];
        emp_draw_sprite_world(eng, &s->jelly_shockwave, sw->x, sw->y, false);
    }
    for (int i = 0; i < g->shot_count; i++) {
        const PickleShot *sh = &g->shots[i];
        emp_draw_sprite_world(eng, &s->pickle_shot, sh->x, sh->y, sh->vx < 0.0f);
    }

    /* Speedrun Ghost */
    if (g->speedrun_mode && g->ghost_best_len > 0 && g->ghost_frame_idx < g->ghost_best_len) {
        const GhostFrame *gf = &g->ghost_best[g->ghost_frame_idx];
        if (gf->active) {
            emp_draw_sprite_scaled_world(eng, &s->hero_idle, gf->x + 24.0f, gf->y + 57.0f, 1.0f, 1.0f, gf->facing < 0, 110);
        }
    }

    /* Player 2 (Co-Op Mint Jelly) */
    if (g->coop_mode) {
        const Player *p2 = &g->p2;
        if (p2->in_bubble) {
            emp_draw_sprite_world(eng, &s->p2_bubble, p2->x - 12.0f, p2->y - 10.0f, false);
        } else {
            const EmpSprite *p2s = &s->p2_idle;
            if (!p2->grounded) p2s = &s->p2_jump;
            else if (fabsf(p2->vx) > 25.0f) p2s = (((int)p2->walk_phase) & 1) ? &s->p2_run1 : &s->p2_run2;
            emp_draw_sprite_scaled_world(eng, p2s, p2->x + p2->w * 0.5f, p2->y + p2->h + 3.0f,
                                         p2->sx.val, p2->sy.val, p2->facing < 0, 255);
        }
    }

    /* Online Peer Hero */
    if (g->online_active && g->net_peer_seen) {
        emp_draw_sprite_scaled_world(eng, &s->p2_idle, g->net_peer_x + 24.0f, g->net_peer_y + 57.0f,
                                     1.0f, 1.0f, g->net_peer_facing < 0, 220);
    }

    /* Companion Pet */
    if (g->pet_id > 0) {
        const EmpSprite *pspr = (g->pet_id == 1) ? &s->pet_pickle : ((g->pet_id == 2) ? &s->pet_fairy : &s->pet_pup);
        emp_draw_sprite_world(eng, pspr, g->pet_x, g->pet_y, false);
    }

    /* Player 1 */
    const Player *p = &g->player;
    bool blink_hide = (p->invuln > 0.0f) && ((((int)(eng->time * 16.0f)) & 1) == 0);
    if (!blink_hide) {
        const EmpSprite *hspr = &s->hero_idle;
        if (g->kart_mode) hspr = &s->kart_jelly;
        else if (p->star > 0.0f || g->hero_skin == 1) hspr = &s->hero_star;
        else if (g->hero_skin == 2) hspr = &s->hero_shades;
        else if (g->hero_skin == 3) hspr = &s->skin_cyber;
        else if (g->hero_skin == 4) hspr = &s->skin_ninja;
        else if (g->hero_skin == 5) hspr = &s->skin_astro;
        else if (g->hero_skin == 6) hspr = &s->skin_crown;
        else if (!p->grounded) hspr = &s->hero_jump;
        else if (fabsf(p->vx) > 25.0f) hspr = (((int)p->walk_phase) & 1) ? &s->hero_run1 : &s->hero_run2;

        emp_draw_sprite_scaled_world(
            eng, hspr,
            p->x + p->w * 0.5f, p->y + p->h + 3.0f,
            p->sx.val, p->sy.val,
            p->facing < 0, 255
        );
    }

    if (g->dialogue_active && g->mode == MODE_PLAYING) {
        emp_draw_rect_alpha(eng, 60, VIEW_H - 130, VIEW_W - 120, 104, 0xE80F172Au);
        const EmpSprite *npc = (g->dialogue_speaker == 1) ? &s->npc_chef : &s->npc_mayor;
        emp_draw_sprite(eng, npc, 82.0f, (float)(VIEW_H - 114), false);
        emp_draw_text(eng, &s->font_atlas, g->dialogue_speaker == 1 ? "CHEF BERRY:" : "MAYOR PICKLE:", 164, VIEW_H - 112, 1);
        emp_draw_text(eng, &s->font_atlas, g->dialogue_text, 164, VIEW_H - 84, 1);
        emp_draw_text(eng, &s->font_atlas, "[CLICK OR PRESS SPACE/ENTER TO CONTINUE]", 164, VIEW_H - 50, 1);
    }

    for (int i = 0; i < g->particle_count; i++) {
        const Particle *pt = &g->particles[i];
        uint8_t a = (uint8_t)(255.0f * fmaxf(0.0f, pt->life / pt->max_life));
        emp_draw_sprite_scaled_world(eng, &s->particle[pt->sprite_idx], pt->x, pt->y + 8.0f, 0.9f, 0.9f, false, a);
    }

    for (int i = 0; i < g->popup_count; i++) {
        const Popup *pp = &g->popups[i];
        emp_draw_text_centered(eng, &s->font_atlas, pp->text, (int)(pp->x - eng->cam_x), (int)(pp->y - eng->cam_y), 1);
    }

    /* HUD */
    emp_draw_rect_alpha(eng, 0, 0, VIEW_W, 44, 0xB81E1B4Bu);
    int max_h = g->coop_mode ? 5 : 3;
    for (int i = 0; i < max_h; i++) {
        const EmpSprite *hs = (i < g->hearts) ? &s->heart_full : &s->heart_empty;
        emp_draw_sprite(eng, hs, 14.0f + (float)(i * 26), 10.0f, false);
    }
    int coin_x = g->coop_mode ? 156 : 116;
    emp_draw_sprite(eng, &s->coin[0], (float)coin_x, 8.0f, false);
    char buf[160];
    snprintf(buf, sizeof(buf), "X%02d", g->coins_collected);
    emp_draw_text(eng, &s->font_atlas, buf, coin_x + 32, 14, 1);

    snprintf(buf, sizeof(buf), "EMPATHY:%d  SCORE:%05d", g->empathy_defeated, g->score);
    emp_draw_text(eng, &s->font_atlas, buf, coin_x + 98, 14, 1);

    if (p->has_blaster) emp_draw_sprite(eng, &s->pickle_blaster, 500.0f, 6.0f, false);
    if (p->has_boots) emp_draw_sprite(eng, &s->wings_powerup, 536.0f, 6.0f, false);

    if (g->speedrun_mode) {
        int mins = (int)(g->speedrun_timer / 60.0f);
        float secs = fmodf(g->speedrun_timer, 60.0f);
        snprintf(buf, sizeof(buf), "%02d:%05.2f", mins, secs);
        emp_draw_text(eng, &s->font_atlas, buf, 574, 14, 1);
    }

    emp_draw_text(eng, &s->font_atlas, g->level_name, VIEW_W - (int)strlen(g->level_name) * 12 - 14, 14, 1);

    if (g->mode != MODE_PLAYING) {
        emp_draw_rect_alpha(eng, 0, 44, VIEW_W, VIEW_H - 44, 0xAC0F172Au);
        emp_draw_sprite(eng, &s->title_banner, (VIEW_W - s->title_banner.w) * 0.5f, 52.0f, false);
        if (g->mode != MODE_WORLD_MAP && g->mode != MODE_TROPHIES && g->mode != MODE_SHOP && g->mode != MODE_COMMUNITY && g->mode != MODE_CONTROLS && g->mode != MODE_KEYBINDS) {
            const EmpSprite *prev_spr = (g->hero_skin == 1) ? &s->hero_star : ((g->hero_skin == 2) ? &s->hero_shades : &s->hero_idle);
            emp_draw_sprite_scaled_world(eng, prev_spr, eng->cam_x + VIEW_W * 0.5f, 238.0f, 1.24f, 1.24f, false, 255);
        }

        if (g->mode == MODE_PERMIT_LOCKED) {
            int64_t rem = g->unlock_epoch - (int64_t)time(NULL);
            if (rem < 0) rem = 0;
            int64_t d = rem / 86400;
            int64_t h = (rem % 86400) / 3600;
            int64_t m = (rem % 3600) / 60;
            int64_t sec = rem % 60;
            snprintf(buf, sizeof(buf), "PERMIT LOCKED (%s) - %lldD %02lld:%02lld:%02lld",
                     g->permit_tier, (long long)d, (long long)h, (long long)m, (long long)sec);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 310, 1);
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK OR PRESS ENTER TO REDEEM A CODE", VIEW_W / 2, 356, 1);
        } else if (g->mode == MODE_TITLE) {
            /* Top-right clickable Redeem Code button */
            bool r_hov = ui_hit(eng, 720, 54, 210, 30);
            emp_draw_rect_alpha(eng, 720, 54, 210, 30, r_hov ? 0xE0EC4899u : 0xCC1E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "REDEEM CODE", 825, 61, 1);

            snprintf(buf, sizeof(buf), "PERMIT: %s  |  BANK: %d COINS  |  BEST: %05d",
                     g->permit_tier, g->bank_coins, g->best_score);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 240, 1);

            int tcount = 0;
            for (int b = 0; b < 12; b++) if (g->trophies_mask & (1u << b)) tcount++;
            char play_lbl[64], tr_lbl[48];
            snprintf(play_lbl, sizeof(play_lbl), "< PLAY 1P (LVL %d/%d) >", g->selected_level + 1, g->max_unlocked_level + 1);
            snprintf(tr_lbl, sizeof(tr_lbl), "TROPHY HALL (%d/12)", tcount);
            const char *items[10] = {
                play_lbl,
                "PLAY 2P CO-OP",
                "WORLD MAP (5 BIOMES)",
                "PICKLE MARKET (SHOP)",
                "COMMUNITY & RANKS",
                "LEVEL EDITOR",
                "DAILY CHALLENGE",
                tr_lbl,
                "CONTROLS & KEYBINDS",
                g->dlc_unlocked ? "DLC MANAGER (UNLOCKED)" : "DLC MANAGER (LOCKED)"
            };
            for (int i = 0; i < 10; i++) {
                int col = i / 5, row = i % 5;
                int bx = (col == 0) ? 130 : 490;
                int by = 266 + row * 40;
                bool sel = (i == g->menu_cursor);
                emp_draw_rect_alpha(eng, bx, by, 340, 34, sel ? 0xD8EC4899u : 0xB01E293Bu);
                emp_draw_text_centered(eng, &s->font_atlas, items[i], bx + 170, by + 9, 1);
            }
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK ANY BUTTON OR USE ARROWS + ENTER", VIEW_W / 2, 478, 1);
        } else if (g->mode == MODE_WORLD_MAP) {
            static const char *WNAMES[5] = { "WORLD 1: BERRY MEADOW", "WORLD 2: MANGO CANYON", "WORLD 3: NEON MIDNIGHT", "WORLD 4: PICKLE FORTRESS", "WORLD 5: EMPATHY CITADEL" };
            int w = (g->world_cursor / 20) % 5;
            emp_draw_rect_alpha(eng, 140, 224, 150, 28, ui_hit(eng, 140, 224, 150, 28) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "< PREV WORLD", 215, 230, 1);
            emp_draw_rect_alpha(eng, 670, 224, 150, 28, ui_hit(eng, 670, 224, 150, 28) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "NEXT WORLD >", 745, 230, 1);
            snprintf(buf, sizeof(buf), "%s (LVL %d)", WNAMES[w], g->world_cursor + 1);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 230, 1);
            for (int i = 0; i < 20; i++) {
                int lvl = w * 20 + i;
                int col = i % 5, row = i / 5;
                int nx = 210 + col * 130;
                int ny = 270 + row * 48;
                bool unlocked = (lvl <= g->max_unlocked_level);
                bool done = (g->level_stars[lvl] & 1) != 0;
                emp_draw_sprite(eng, done ? &s->map_node_done : &s->map_node, (float)nx, (float)ny, false);
                if (lvl == g->world_cursor) {
                    emp_draw_rect_alpha(eng, nx - 6, ny - 6, 44, 44, 0x80F43F5Eu);
                }
                snprintf(buf, sizeof(buf), "%d%s", lvl + 1, unlocked ? "" : "X");
                emp_draw_text(eng, &s->font_atlas, buf, nx + 38, ny + 8, 1);
            }
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, ui_hit(eng, 40, 470, 120, 30) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK A LEVEL NODE TO PLAY!", VIEW_W / 2, 478, 1);
        } else if (g->mode == MODE_SHOP) {
            snprintf(buf, sizeof(buf), "PICKLE MARKET  |  YOUR BANK: %d COINS", g->bank_coins);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 228, 1);
            static const char *SNAMES[5] = {
                "COIN MAGNET (AUTO-PULL COINS) - 25C",
                "EXTRA HEART (+1 MAX HEART) - 40C",
                "TRIPLE-JUMP WINGS (+1 AIR JUMP) - 35C",
                "RAPID PICKLE BLASTER (2X FIRE) - 50C",
                "GOLDEN TRAIL PARTICLES - 30C"
            };
            static const uint32_t SFLAGS[5] = { SHOP_MAGNET, SHOP_EXTRA_HEART, SHOP_TRIPLE_JUMP, SHOP_RAPID_BLASTER, SHOP_GOLD_TRAIL };
            for (int i = 0; i < 5; i++) {
                int iy = 264 + i * 36;
                bool owned = (g->shop_flags & SFLAGS[i]) != 0;
                bool sel = (i == g->shop_cursor);
                emp_draw_rect_alpha(eng, 180, iy, 600, 30, sel ? 0xD8EC4899u : 0xB01E293Bu);
                snprintf(buf, sizeof(buf), "%s  [%s]", SNAMES[i], owned ? "OWNED" : "BUY");
                emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, iy + 7, 1);
            }
            emp_draw_sprite(eng, &s->magnet_powerup, 136.0f, 264.0f, false);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, ui_hit(eng, 40, 470, 120, 30) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK ANY PERK TO BUY!", VIEW_W / 2, 478, 1);
        } else if (g->mode == MODE_COMMUNITY) {
            snprintf(buf, sizeof(buf), "COMMUNITY LEVELS  (%s)  |  BEST: %05d", g->comm_status, g->best_score);
            emp_draw_text_centered(eng, &s->font_atlas, buf, 410, 228, 1);
            emp_draw_rect_alpha(eng, 680, 224, 140, 26, ui_hit(eng, 680, 224, 140, 26) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "REFRESH", 750, 229, 1);
            for (int i = 0; i < g->comm_count; i++) {
                int iy = 270 + i * 44;
                bool sel = (i == g->comm_cursor);
                emp_draw_rect_alpha(eng, 180, iy, 600, 36, sel ? 0xD8EC4899u : 0xB01E293Bu);
                snprintf(buf, sizeof(buf), "%s  (%s)  [CLICK TO PLAY]", g->comm_levels[i].title, g->comm_levels[i].author);
                emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, iy + 10, 1);
            }
            emp_draw_text_centered(eng, &s->font_atlas, "LEADERBOARD: #1 HALXO (98500)  #2 JELLYKING (74200)", VIEW_W / 2, 422, 1);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, ui_hit(eng, 40, 470, 120, 30) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_CONTROLS) {
            emp_draw_text_centered(eng, &s->font_atlas, "CONTROLS & POWER-UP GUIDE", VIEW_W / 2, 224, 1);
            emp_draw_text_centered(eng, &s->font_atlas, "P1: MOVE (ARROWS/WASD)  JUMP (SPACE)  BLASTER (F)  PIPE (DOWN)", VIEW_W / 2, 262, 1);
            emp_draw_text_centered(eng, &s->font_atlas, "P2 CO-OP: MOVE (J/L)  JUMP (I)  BLASTER (R-SHIFT)  + GAMEPADS!", VIEW_W / 2, 294, 1);
            emp_draw_sprite(eng, &s->pickle_blaster, 200.0f, 328.0f, false);
            emp_draw_text(eng, &s->font_atlas, "BLASTER: SHOOT PICKLES", 242, 336, 1);
            emp_draw_sprite(eng, &s->wings_powerup, 520.0f, 328.0f, false);
            emp_draw_text(eng, &s->font_atlas, "WINGS: DOUBLE JUMP", 562, 336, 1);
            emp_draw_sprite(eng, &s->warp_pipe, 200.0f, 366.0f, false);
            emp_draw_text(eng, &s->font_atlas, "PIPE: PRESS DOWN FOR BONUS VAULT!", 276, 390, 1);

            emp_draw_rect_alpha(eng, 240, 434, 220, 28, ui_hit(eng, 240, 434, 220, 28) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "REBIND KEYS", 350, 440, 1);
            emp_draw_rect_alpha(eng, 500, 434, 220, 28, ui_hit(eng, 500, 434, 220, 28) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 610, 440, 1);
        } else if (g->mode == MODE_KEYBINDS) {
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK AN ACTION THEN PRESS ANY KEY TO REBIND", VIEW_W / 2, 228, 1);
            const char *klabels[5] = { "MOVE LEFT", "MOVE RIGHT", "JUMP", "PICKLE BLASTER", "PIPE / DOWN" };
            int kvals[5] = { eng->key_left, eng->key_right, eng->key_jump, eng->key_shoot, eng->key_down };
            for (int i = 0; i < 5; i++) {
                int iy = 266 + i * 32;
                bool sel = (i == g->keybind_cursor);
                emp_draw_rect_alpha(eng, 220, iy, 520, 26, sel ? 0xD8EC4899u : 0xB01E293Bu);
                if (g->keybind_wait == i) {
                    snprintf(buf, sizeof(buf), "%s : [PRESS A KEY...]", klabels[i]);
                } else {
                    snprintf(buf, sizeof(buf), "%s : [VK 0x%02X]", klabels[i], kvals[i]);
                }
                emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, iy + 5, 1);
            }
            emp_draw_rect_alpha(eng, 220, 434, 220, 28, ui_hit(eng, 220, 434, 220, 28) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "RESET DEFAULTS", 330, 440, 1);
            emp_draw_rect_alpha(eng, 520, 434, 220, 28, ui_hit(eng, 520, 434, 220, 28) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 630, 440, 1);
        } else if (g->mode == MODE_TROPHIES) {
            static const char *TNAMES[12] = {
                "1. FIRST CLEAR", "2. COIN HOARDER (25)", "3. BOSS SLAYER", "4. PICKLE SNIPER",
                "5. UNTOUCHABLE CLEAR", "6. CO-OP BROS", "7. PIPE EXPLORER", "8. DAILY HERO",
                "9. MEGA 100", "10. SPEED DEMON (<25S)", "11. JELLY KING (100)", "12. MEGA KING (2500)"
            };
            emp_draw_text_centered(eng, &s->font_atlas, "TROPHY HALL", VIEW_W / 2, 224, 1);
            for (int i = 0; i < 12; i++) {
                int col = i % 2, row = i / 2;
                int tx = 140 + col * 360;
                int ty = 260 + row * 34;
                bool got = (g->trophies_mask & (1u << i)) != 0;
                if (got) emp_draw_sprite(eng, &s->trophy_gold, (float)tx, (float)(ty - 6), false);
                snprintf(buf, sizeof(buf), "%s %s", TNAMES[i], got ? "[UNLOCKED]" : "[LOCKED]");
                emp_draw_text(eng, &s->font_atlas, buf, tx + 38, ty, 1);
            }
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK OR PRESS ENTER TO RETURN", VIEW_W / 2, 476, 1);
        } else if (g->mode == MODE_DLC_MENU) {
            static const char *TIER_TABS[5] = { "1:STORY", "2:ONLINE", "3:PROC+ROGU", "4:VEH+PETS", "5:ARCADE+" };
            for (int t = 0; t < 5; t++) {
                bool tsel = (g->dlc_tier == t);
                emp_draw_rect_alpha(eng, 70 + t * 166, 200, 158, 28, tsel ? 0xE0EC4899u : 0xB01E293Bu);
                emp_draw_text_centered(eng, &s->font_atlas, TIER_TABS[t], 70 + t * 166 + 79, 206, 1);
            }
            static const char *SKIN_NAMES[7] = { "CLASSIC", "GOLDEN", "SHADES", "CYBER", "NINJA", "ASTRO", "CROWN" };
            static const char *PET_NAMES[4] = { "NONE", "MINI PICKLE", "COIN FAIRY", "SHIELD PUP" };
            static const char *MUT_NAMES[4] = { "NONE", "LOW GRAV", "TURBO", "MEGA JUMP" };
            char d0[72], d1[72], d2[72], d3[72], d4[72];
            if (!g->dlc_unlocked) {
                snprintf(d0, sizeof(d0), "REDEEM A DLC CODE IN MAIN MENU TO UNLOCK ALL 25 DLCS!");
                snprintf(d1, sizeof(d1), "[LOCKED]"); snprintf(d2, sizeof(d2), "[LOCKED]");
                snprintf(d3, sizeof(d3), "[LOCKED]"); snprintf(d4, sizeof(d4), "[LOCKED]");
            } else if (g->dlc_tier == 0) {
                snprintf(d0, sizeof(d0), "DLC 1: STORY ACT 1 - PICKLE INVASION");
                snprintf(d1, sizeof(d1), "DLC 2: STORY ACT 2 - CHEF BERRY'S KITCHEN");
                snprintf(d2, sizeof(d2), "DLC 3: STORY ACT 3 - EMPATHY CITADEL FINALE");
                snprintf(d3, sizeof(d3), "DLC 4: MINT JELLY SIDE STORY (ACT 4)");
                snprintf(d4, sizeof(d4), "DLC 5: LOST LORE CODEX (5 CHAPTERS)");
            } else if (g->dlc_tier == 1) {
                snprintf(d0, sizeof(d0), "DLC 6: UPNP AUTO PORT-FORWARD & LOBBY");
                snprintf(d1, sizeof(d1), "DLC 7: ONLINE CO-OP CAMPAIGN");
                snprintf(d2, sizeof(d2), "DLC 8: ONLINE PVP SPEED RACE");
                snprintf(d3, sizeof(d3), "DLC 9: ONLINE ARENA BRAWL");
                snprintf(d4, sizeof(d4), "DLC 10: BOSS RUSH GAUNTLET (5 BOSSES)");
            } else if (g->dlc_tier == 2) {
                snprintf(d0, sizeof(d0), "DLC 11: PROCEDURAL LEVEL STUDIO");
                snprintf(d1, sizeof(d1), "DLC 12: JELLY DESCENT ROGUELITE");
                snprintf(d2, sizeof(d2), "DLC 13: CHAOS MUTATOR [%s]", MUT_NAMES[g->pg_mutator]);
                snprintf(d3, sizeof(d3), "DLC 14: WEEKLY MARATHON SEED");
                snprintf(d4, sizeof(d4), "DLC 15: MEGA PACK < LVL %d/%d >", g->mega_selected + 1, TOTAL_MEGA_LEVELS);
            } else if (g->dlc_tier == 3) {
                snprintf(d0, sizeof(d0), "DLC 16: JELLY KART TURBO GP");
                snprintf(d1, sizeof(d1), "DLC 17: COMPANION PET [%s]", PET_NAMES[g->pet_id]);
                snprintf(d2, sizeof(d2), "DLC 18: WALL-JUMP & GRAPPLE [%s]", g->wall_jump_enabled ? "ON" : "OFF");
                snprintf(d3, sizeof(d3), "DLC 19: ICE & SPEEDRUN TIMER [%s]", g->speedrun_mode ? "ON" : "OFF");
                snprintf(d4, sizeof(d4), "DLC 20: CUSTOM BOSS MAKER");
            } else {
                snprintf(d0, sizeof(d0), "DLC 21: PICKLE ARCADE HALL (3 GAMES)");
                snprintf(d1, sizeof(d1), "DLC 22: HERO WARDROBE [%s]", SKIN_NAMES[g->hero_skin]);
                snprintf(d2, sizeof(d2), "DLC 23: BEAT-SYNC RHYTHM [%s]", g->rhythm_mode ? "ON" : "OFF");
                snprintf(d3, sizeof(d3), "DLC 24: CHIPTUNE JUKEBOX");
                snprintf(d4, sizeof(d4), "DLC 25: CUSTOM PACK LOADER (MODS/)");
            }
            const char *ditems[6] = { d0, d1, d2, d3, d4, "BACK TO MAIN MENU" };
            for (int i = 0; i < 6; i++) {
                int ry = (i < 5) ? (244 + i * 38) : 444;
                int rx = (i < 5) ? 140 : 340;
                int rw = (i < 5) ? 680 : 280;
                bool sel = (i == g->dlc_cursor);
                emp_draw_rect_alpha(eng, rx, ry, rw, 32, sel ? 0xD8EC4899u : 0xB01E293Bu);
                emp_draw_text_centered(eng, &s->font_atlas, ditems[i], VIEW_W / 2, ry + 8, 1);
            }
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, ui_hit(eng, 40, 470, 120, 30) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_ONLINE) {
            static const char *OMODES[3] = { "CO-OP CAMPAIGN", "PVP SPEED RACE", "ARENA BRAWL" };
            emp_draw_text_centered(eng, &s->font_atlas, "ONLINE UPNP MULTIPLAYER LOBBY", VIEW_W / 2, 188, 1);
            emp_draw_rect_alpha(eng, 160, 224, 300, 34, ui_hit(eng, 160, 224, 300, 34) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "UPNP AUTO PORT-FORWARD", 310, 233, 1);
            emp_draw_rect_alpha(eng, 490, 224, 300, 34, ui_hit(eng, 490, 224, 300, 34) ? 0xD8EC4899u : 0xB01E293Bu);
            snprintf(buf, sizeof(buf), "MODE: %s", OMODES[g->online_gamemode]);
            emp_draw_text_centered(eng, &s->font_atlas, buf, 640, 233, 1);
            emp_draw_rect_alpha(eng, 160, 276, 300, 36, ui_hit(eng, 160, 276, 300, 36) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "HOST GAME (UDP 7777)", 310, 286, 1);
            emp_draw_rect_alpha(eng, 490, 276, 300, 36, ui_hit(eng, 490, 276, 300, 36) ? 0xD8EC4899u : 0xB01E293Bu);
            snprintf(buf, sizeof(buf), "JOIN IP: %s", g->online_ip);
            emp_draw_text_centered(eng, &s->font_atlas, buf, 640, 286, 1);
            snprintf(buf, sizeof(buf), "STATUS: %s  |  EXT IP: %s", g->upnp_status, g->upnp_ext_ip[0] ? g->upnp_ext_ip : "LOCAL");
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 340, 1);
            emp_draw_rect_alpha(eng, 260, 392, 440, 40, ui_hit(eng, 260, 392, 440, 40) ? 0xD8EC4899u : 0xB010B981u);
            emp_draw_text_centered(eng, &s->font_atlas, "LAUNCH ONLINE MATCH!", VIEW_W / 2, 404, 1);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, ui_hit(eng, 40, 470, 120, 30) ? 0xD8EC4899u : 0xB01E293Bu);
            emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_PROC_GEN) {
            static const char *BIOMES[5] = { "GRASSLAND", "ICE", "NEON", "VOLCANO", "RHYTHM" };
            static const char *DIFFS[3] = { "CHILL", "NORMAL", "CHAOS" };
            static const char *MUTS[4] = { "NONE", "LOW GRAV", "TURBO", "MEGA JUMP" };
            emp_draw_text_centered(eng, &s->font_atlas, "PROCEDURAL LEVEL GENERATOR STUDIO", VIEW_W / 2, 188, 1);
            snprintf(buf, sizeof(buf), "SEED: %d (CLICK)", g->pg_seed);
            emp_draw_rect_alpha(eng, 180, 224, 280, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, 320, 231, 1);
            snprintf(buf, sizeof(buf), "BIOME: %s", BIOMES[g->pg_biome]);
            emp_draw_rect_alpha(eng, 490, 224, 280, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, 630, 231, 1);
            snprintf(buf, sizeof(buf), "DIFFICULTY: %s", DIFFS[g->pg_diff]);
            emp_draw_rect_alpha(eng, 180, 266, 280, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, 320, 273, 1);
            snprintf(buf, sizeof(buf), "VERTICALITY: %d", g->pg_vert + 1);
            emp_draw_rect_alpha(eng, 490, 266, 280, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, 630, 273, 1);
            snprintf(buf, sizeof(buf), "ENEMY DENSITY: %d", g->pg_dens + 1);
            emp_draw_rect_alpha(eng, 180, 308, 280, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, 320, 315, 1);
            snprintf(buf, sizeof(buf), "MUTATOR: %s", MUTS[g->pg_mutator]);
            emp_draw_rect_alpha(eng, 490, 308, 280, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, 630, 315, 1);
            snprintf(buf, sizeof(buf), "BIOME BLENDER: %s", g->pg_blender ? "ON (MULTI-BIOME)" : "OFF");
            emp_draw_rect_alpha(eng, 180, 350, 590, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 357, 1);
            emp_draw_rect_alpha(eng, 260, 400, 440, 40, 0xD810B981u); emp_draw_text_centered(eng, &s->font_atlas, "GENERATE & PLAY!", VIEW_W / 2, 412, 1);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_ROGUELITE_DRAFT) {
            snprintf(buf, sizeof(buf), "JELLY DESCENT - FLOOR %d CLEAR! PICK A PERK:", g->roguelite_floor);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 196, 1);
            static const char *PERKS[3] = { "+1 EXTRA HEART (HEAL)", "RAPID PICKLE BLASTER", "TRIPLE JET-JELLY JUMP" };
            for (int i = 0; i < 3; i++) {
                emp_draw_rect_alpha(eng, 180, 240 + i * 56, 600, 44, ui_hit(eng, 180, 240 + i * 56, 600, 44) ? 0xD8EC4899u : 0xB01E293Bu);
                emp_draw_text_centered(eng, &s->font_atlas, PERKS[i], VIEW_W / 2, 254 + i * 56, 1);
            }
        } else if (g->mode == MODE_CODEX) {
            static const char *CTITLES[5] = {
                "CH 1: THE GREAT PICKLE RIFT", "CH 2: MAYOR PICKLE'S OATH",
                "CH 3: CHEF BERRY'S SECRET SAUCE", "CH 4: MINT JELLY'S SHADOW", "CH 5: THE EMPATHY ENGINE"
            };
            static const char *CBODY[5] = {
                "LONG AGO, PICKLES AND JELLIES SHARED THE KINGDOM IN HARMONY.",
                "WHEN EMPATHY ROBOTS INVADED, MAYOR PICKLE SWORE TO PROTECT THE REALM.",
                "CHEF BERRY INFUSED GOLDEN JELLY WITH ULTRA BOUNCE ENERGY.",
                "MINT JELLY SCOUTED THE CITADEL FROM THE ICE PEAKS ALONE.",
                "WITH 25 DLCS UNITED, HANDSOME JELLY BROS STAND UNSTOPPABLE!"
            };
            emp_draw_text_centered(eng, &s->font_atlas, "LOST LORE CODEX", VIEW_W / 2, 196, 2);
            emp_draw_rect_alpha(eng, 120, 244, 720, 140, 0xCC0F172Au);
            emp_draw_text_centered(eng, &s->font_atlas, CTITLES[g->codex_page], VIEW_W / 2, 268, 1);
            emp_draw_text_centered(eng, &s->font_atlas, CBODY[g->codex_page], VIEW_W / 2, 318, 1);
            emp_draw_rect_alpha(eng, 200, 410, 160, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "< PREV", 280, 417, 1);
            emp_draw_rect_alpha(eng, 600, 410, 160, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "NEXT >", 680, 417, 1);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_ARCADE) {
            static const char *AGAMES[3] = { "FLAPPY JELLY", "SPACE PICKLE", "STAR PACHINKO" };
            for (int t = 0; t < 3; t++) {
                emp_draw_rect_alpha(eng, 180 + t * 205, 198, 190, 28, g->arcade_game == t ? 0xD8EC4899u : 0xB01E293Bu);
                emp_draw_text_centered(eng, &s->font_atlas, AGAMES[t], 180 + t * 205 + 95, 204, 1);
            }
            emp_draw_rect_alpha(eng, 140, 232, 680, 200, 0xD0090D16u);
            emp_draw_sprite(eng, &s->hero_idle, g->arc_x, g->arc_y, false);
            emp_draw_sprite(eng, &s->emp_drone[0], g->arc_tx, g->arc_ty, false);
            snprintf(buf, sizeof(buf), "ARCADE SCORE: %d   (SPACE/CLICK TO PLAY)", g->arc_score);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 446, 1);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_JUKEBOX) {
            static const char *TRACKS[5] = {
                "1. GRASSLAND BOUNCE (8-BIT)", "2. ICE CAVERN CHILL", "3. NEON CYBER RUSH",
                "4. VOLCANO BOSS METAL", "5. PICKLE STAR FANFARE"
            };
            emp_draw_text_centered(eng, &s->font_atlas, "CHIPTUNE JUKEBOX", VIEW_W / 2, 196, 2);
            for (int i = 0; i < 5; i++) {
                emp_draw_rect_alpha(eng, 200, 240 + i * 38, 560, 32, g->jukebox_track == i ? 0xD8EC4899u : 0xB01E293Bu);
                emp_draw_text_centered(eng, &s->font_atlas, TRACKS[i], VIEW_W / 2, 248 + i * 38, 1);
            }
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_MODS) {
            emp_draw_text_centered(eng, &s->font_atlas, "CUSTOM PACK LOADER (MODS/*.EMP)", VIEW_W / 2, 196, 1);
            emp_draw_rect_alpha(eng, 640, 200, 160, 28, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "REFRESH", 720, 206, 1);
            if (g->mod_count == 0) {
                emp_draw_text_centered(eng, &s->font_atlas, "NO .EMP MODS FOUND IN MODS/ FOLDER YET", VIEW_W / 2, 300, 1);
            } else {
                for (int i = 0; i < g->mod_count; i++) {
                    emp_draw_rect_alpha(eng, 180, 244 + i * 32, 600, 26, 0xB01E293Bu);
                    emp_draw_text_centered(eng, &s->font_atlas, g->mod_names[i], VIEW_W / 2, 249 + i * 32, 1);
                }
            }
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_BOSS_MAKER) {
            emp_draw_text_centered(eng, &s->font_atlas, "CUSTOM BOSS MAKER", VIEW_W / 2, 196, 2);
            snprintf(buf, sizeof(buf), "BOSS HP: %d (CLICK TO CYCLE)", g->custom_boss_hp);
            emp_draw_rect_alpha(eng, 200, 246, 560, 34, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 255, 1);
            snprintf(buf, sizeof(buf), "BOSS SPEED: %dX (CLICK TO CYCLE)", g->custom_boss_spd);
            emp_draw_rect_alpha(eng, 200, 294, 560, 34, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 303, 1);
            emp_draw_rect_alpha(eng, 260, 370, 440, 42, 0xD8EC4899u); emp_draw_text_centered(eng, &s->font_atlas, "FIGHT CUSTOM BOSS!", VIEW_W / 2, 383, 1);
            emp_draw_rect_alpha(eng, 40, 470, 120, 30, 0xB01E293Bu); emp_draw_text_centered(eng, &s->font_atlas, "BACK", 100, 477, 1);
        } else if (g->mode == MODE_PAUSED) {
            emp_draw_text_centered(eng, &s->font_atlas, "PAUSED", VIEW_W / 2, 244, 2);
            char mus_lbl[64], sfx_lbl[64];
            snprintf(mus_lbl, sizeof(mus_lbl), "-  MUSIC VOLUME: [%d%%]  +", eng->music_vol);
            snprintf(sfx_lbl, sizeof(sfx_lbl), "-  SFX VOLUME: [%d%%]  +", eng->sfx_vol);
            const char *pitems[6] = {
                "RESUME GAME",
                mus_lbl,
                sfx_lbl,
                "CONTROLS & KEYBINDS",
                "RESTART LEVEL",
                "QUIT TO MAIN MENU"
            };
            for (int i = 0; i < 6; i++) {
                int iy = 276 + i * 31;
                if (i == g->pause_cursor) {
                    emp_draw_rect_alpha(eng, 260, iy, 440, 25, 0xC0EC4899u);
                    emp_draw_text_centered(eng, &s->font_atlas, pitems[i], VIEW_W / 2, iy + 4, 1);
                } else {
                    emp_draw_rect_alpha(eng, 260, iy, 440, 25, 0x801E293Bu);
                    emp_draw_text_centered(eng, &s->font_atlas, pitems[i], VIEW_W / 2, iy + 4, 1);
                }
            }
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK ANY BUTTON   |   P/ESC: RESUME", VIEW_W / 2, 476, 1);
        } else if (g->mode == MODE_REDEEM_MENU) {
            emp_draw_text_centered(eng, &s->font_atlas, "ENTER PICKLE PAPER PERMIT OR DLC CODE:", VIEW_W / 2, 290, 1);
            emp_draw_rect_alpha(eng, VIEW_W / 2 - 230, 322, 460, 38, 0xE01E293Bu);
            snprintf(buf, sizeof(buf), "%s%s", g->code_input, (((int)(eng->time * 2.5f)) & 1) ? "_" : " ");
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 333, 1);
            if (g->code_msg[0]) {
                emp_draw_text_centered(eng, &s->font_atlas, g->code_msg, VIEW_W / 2, 382, 1);
            }
            emp_draw_text_centered(eng, &s->font_atlas, "TYPE CODE + PRESS ENTER TO REDEEM   ESC: BACK", VIEW_W / 2, 466, 1);
        } else if (g->mode == MODE_LEVEL_CLEAR) {
            if (g->daily_mode) snprintf(buf, sizeof(buf), "DAILY CHALLENGE CLEAR!");
            else if (g->endless_mode) snprintf(buf, sizeof(buf), "ENDLESS WAVE %d CLEAR!", g->endless_wave);
            else if (g->mega_mode) snprintf(buf, sizeof(buf), "MEGA LEVEL %d/%d CLEAR!", g->level_idx + 1, TOTAL_MEGA_LEVELS);
            else snprintf(buf, sizeof(buf), "LEVEL %d/%d CLEAR!", g->level_idx + 1, TOTAL_LEVELS);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 344, 2);
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK OR PRESS ENTER FOR NEXT LEVEL", VIEW_W / 2, 410, 1);
        } else if (g->mode == MODE_GAME_OVER) {
            emp_draw_text_centered(eng, &s->font_atlas, "TOO MUCH EMPATHY! GAME OVER", VIEW_W / 2, 344, 2);
            emp_draw_text_centered(eng, &s->font_atlas, "CLICK OR PRESS ENTER TO TRY AGAIN", VIEW_W / 2, 410, 1);
        } else if (g->mode == MODE_VICTORY) {
            char score_line[96];
            snprintf(score_line, sizeof(score_line), "FINAL SCORE: %d   COINS: %d   EMPATHY: %d",
                     g->score, g->coins_collected, g->empathy_defeated);
            const char *credits[9] = {
                g->boss_rush_mode ? "BOSS RUSH GAUNTLET COMPLETE!" : (g->mega_mode ? "2500 MEGA LEVELS COMPLETE!" : "100 LEVELS COMPLETE! KING OF JELLY!"),
                "EMPATHY KING DEFEATED!",
                score_line,
                "ENGINE: EMPATHY 2D ENGINE (C11)",
                "SPRITES: 100% HANDSOME JELLY PIXEL ART",
                "PERMIT SYSTEM: PICKLE PAPER PORTAL",
                "SPECIAL THANKS: ALL JELLY HEROES!",
                "THANKS FOR PLAYING HANDSOME JELLY BROS!",
                "CLICK OR PRESS ENTER TO PLAY AGAIN"
            };
            float base_y = 460.0f - g->credits_scroll;
            if (base_y < 140.0f) base_y = 140.0f;
            for (int i = 0; i < 9; i++) {
                int cy = (int)base_y + i * 32;
                if (cy >= 268 && cy <= 468) {
                    emp_draw_text_centered(eng, &s->font_atlas, credits[i], VIEW_W / 2, cy, (i == 0) ? 2 : 1);
                }
            }
            emp_draw_sprite(eng, &s->badge_boss, 110.0f, 320.0f + sinf(eng->time * 3.0f) * 8.0f, false);
            emp_draw_sprite(eng, &s->coin[((int)(eng->time * 8.0f)) & 3], (float)(VIEW_W - 142), 320.0f + cosf(eng->time * 3.0f) * 8.0f, false);
        }

        emp_draw_text_centered(eng, &s->font_atlas, EMP_ENGINE_NAME " V" EMP_ENGINE_VERSION, VIEW_W / 2, VIEW_H - 30, 1);
    }
}

static void game_shutdown(EmpEngine *eng, void *user) {
    (void)eng;
    GameState *g = (GameState *)user;
    SpriteBank *s = &g->spr;
    emp_net_close();
    emp_free_sprite(&s->hero_idle); emp_free_sprite(&s->hero_run1); emp_free_sprite(&s->hero_run2);
    emp_free_sprite(&s->hero_jump); emp_free_sprite(&s->hero_star); emp_free_sprite(&s->hero_shades);
    emp_free_sprite(&s->skin_cyber); emp_free_sprite(&s->skin_ninja);
    emp_free_sprite(&s->skin_astro); emp_free_sprite(&s->skin_crown);
    emp_free_sprite(&s->p2_idle); emp_free_sprite(&s->p2_run1); emp_free_sprite(&s->p2_run2);
    emp_free_sprite(&s->p2_jump); emp_free_sprite(&s->p2_bubble);
    emp_free_sprite(&s->npc_mayor); emp_free_sprite(&s->npc_chef);
    emp_free_sprite(&s->pet_pickle); emp_free_sprite(&s->pet_fairy); emp_free_sprite(&s->pet_pup);
    emp_free_sprite(&s->kart_jelly);
    for (int i = 0; i < 2; i++) {
        emp_free_sprite(&s->emp_patrol[i]);
        emp_free_sprite(&s->emp_hopper[i]);
        emp_free_sprite(&s->emp_boss[i]);
        emp_free_sprite(&s->emp_spiky[i]);
        emp_free_sprite(&s->emp_drone[i]);
        emp_free_sprite(&s->emp_lava[i]);
        emp_free_sprite(&s->emp_shield[i]);
        emp_free_sprite(&s->flag_banner[i]);
    }
    emp_free_sprite(&s->jelly_shockwave); emp_free_sprite(&s->boot_powerup);
    emp_free_sprite(&s->checkpoint_off); emp_free_sprite(&s->checkpoint_on);
    emp_free_sprite(&s->pickle_blaster); emp_free_sprite(&s->pickle_shot);
    emp_free_sprite(&s->wings_powerup); emp_free_sprite(&s->star_powerup);
    emp_free_sprite(&s->magnet_powerup);
    emp_free_sprite(&s->warp_pipe); emp_free_sprite(&s->trophy_gold);
    emp_free_sprite(&s->map_node); emp_free_sprite(&s->map_node_done);
    emp_free_sprite(&s->weather_flake);
    emp_free_sprite(&s->emp_squished);
    emp_free_sprite(&s->badge_empathy); emp_free_sprite(&s->badge_boss);
    for (int i = 0; i < 4; i++) {
        emp_free_sprite(&s->coin[i]);
        emp_free_sprite(&s->particle[i]);
    }
    for (int i = 0; i < 11; i++) emp_free_sprite(&s->tile[i]);
    emp_free_sprite(&s->tile_rhythm_off);
    emp_free_sprite(&s->cloud); emp_free_sprite(&s->hill);
    emp_free_sprite(&s->flag_pole);
    emp_free_sprite(&s->heart_full); emp_free_sprite(&s->heart_empty);
    emp_free_sprite(&s->font_atlas); emp_free_sprite(&s->title_banner);
}

int main(void) {
    EmpEngine eng;
    GameState *state = (GameState *)calloc(1, sizeof(GameState));
    if (!state) return 1;
    EmpCallbacks cb = {
        .on_init = game_init,
        .on_update = game_update,
        .on_render = game_render,
        .on_shutdown = game_shutdown
    };
    int rc = emp_run(&eng, "Handsome Jelly Bros v3.0 — 25-DLC Mega Expansion", VIEW_W, VIEW_H, cb, state);
    free(state);
    return rc;
}
