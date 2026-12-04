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
    TILE_USED
} TileStyle;

typedef enum RewardType {
    REWARD_NONE = 0,
    REWARD_COINS,
    REWARD_STAR,
    REWARD_BOOTS
} RewardType;

typedef enum EnemyType {
    ENEMY_PATROL = 0,
    ENEMY_HOPPER,
    ENEMY_BOSS,
    ENEMY_SPIKY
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
    MODE_PAUSED
} GameMode;

#define TOTAL_MEGA_LEVELS 2500

typedef struct Platform {
    float x, y, w, h;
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
    int air_jumps;
} Player;

typedef struct SpriteBank {
    EmpSprite hero_idle, hero_run1, hero_run2, hero_jump, hero_star, hero_shades;
    EmpSprite emp_patrol[2], emp_hopper[2], emp_boss[2], emp_spiky[2], emp_squished;
    EmpSprite badge_empathy, badge_boss;
    EmpSprite coin[4];
    EmpSprite tile[7];
    EmpSprite cloud, hill;
    EmpSprite flag_pole, flag_banner[2];
    EmpSprite heart_full, heart_empty;
    EmpSprite particle[4];
    EmpSprite jelly_shockwave, boot_powerup, checkpoint_off, checkpoint_on;
    EmpSprite font_atlas;
    EmpSprite title_banner;
} SpriteBank;

#define MAX_SHOCKWAVES 16

typedef struct GameState {
    SpriteBank spr;
    GameMode mode;
    int level_idx; /* 0..99 or 0..2499 in Mega Mode */
    int hearts;
    int coins_collected;
    int empathy_defeated;
    int score;

    bool dlc_unlocked;
    int hero_skin; /* 0=classic, 1=golden, 2=shades */
    bool speedrun_mode;
    float speedrun_timer;
    bool endless_mode;
    int endless_wave;
    bool mega_mode;
    int mega_max_level;
    int mega_selected;
    float credits_scroll;
    int64_t unlock_epoch;
    char permit_code[64];
    char permit_tier[32];

    int menu_cursor;
    int dlc_cursor;
    int pause_cursor;
    char code_input[48];
    int code_len;
    char code_msg[80];

    int max_unlocked_level;
    int selected_level;
    int best_score;

    char level_name[64];
    uint32_t sky_top;
    uint32_t sky_bot;
    float level_width;
    float flag_x, flag_y;

    bool has_checkpoint;
    bool checkpoint_active;
    float checkpoint_x, checkpoint_y;

    bool boot_active;
    float boot_x, boot_y;

    Platform platforms[MAX_PLATFORMS];
    int platform_count;
    Coin coins[MAX_COINS];
    int coin_count;
    Enemy enemies[MAX_ENEMIES];
    int enemy_count;
    Shockwave shockwaves[MAX_SHOCKWAVES];
    int shockwave_count;
    Particle particles[MAX_PARTICLES];
    int particle_count;
    Popup popups[MAX_POPUPS];
    int popup_count;

    Player player;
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
    g->particle_count = 0;
    g->popup_count = 0;
    g->has_checkpoint = false;
    g->checkpoint_active = false;
    g->boot_active = false;
    eng->cam_x = 0;
    eng->cam_y = 0;

    static const uint32_t SKY_TOPS[6] = {
        0xFF7DD3FCu, 0xFFA78BFAu, 0xFFF472B6u, 0xFF38BDF8u, 0xFF818CF8u, 0xFFFB7185u
    };
    static const uint32_t SKY_BOTS[6] = {
        0xFFFEF08Au, 0xFFFBCFE8u, 0xFFFDE047u, 0xFFBAE6FDu, 0xFFF5D0FEu, 0xFFFED7AAu
    };
    static const char *THEMES[6] = {
        "JELLY MEADOW", "EMPATHY HEIGHTS", "BERRY CANYON",
        "BLUEBERRY BAY", "MANGO SUNSET", "CITADEL"
    };

    int theme = ((idx + (g->mega_mode ? 3 : 0)) / 5) % 6;
    g->sky_top = SKY_TOPS[theme];
    g->sky_bot = SKY_BOTS[theme];
    if (g->endless_mode) {
        snprintf(g->level_name, sizeof(g->level_name), "ENDLESS WAVE %d", g->endless_wave);
    } else if (g->mega_mode) {
        snprintf(g->level_name, sizeof(g->level_name), "MEGA %d/%d: %s", idx + 1, TOTAL_MEGA_LEVELS, THEMES[theme]);
    } else {
        snprintf(g->level_name, sizeof(g->level_name), "LVL %d/%d: %s", idx + 1, TOTAL_LEVELS, THEMES[theme]);
    }

    uint32_t seed = g->mega_mode
        ? ((uint32_t)(idx + 1) * 1664525u + 1013904223u)
        : ((uint32_t)(idx + 1) * 2654435761u + 1337u);
    float speed_mult = fminf(2.1f, 1.0f + (float)idx * (g->mega_mode ? 0.0012f : 0.008f));
    bool is_boss_level = ((idx + 1) % 10 == 0);
    bool is_mega_king = (!g->mega_mode && !g->endless_mode && idx == 99) || (g->mega_mode && idx == TOTAL_MEGA_LEVELS - 1);

    TileStyle ground_style = (TileStyle)(theme % 4);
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
        TileStyle st = make_bounce ? TILE_BOUNCE : plat_styles[(s + theme) % 4];
        float ph = make_bounce ? 32.0f : ((next_y >= 440.0f) ? 96.0f : 48.0f);

        add_platform(g, next_x, next_y, pw, ph, st, REWARD_NONE);

        if (s == 1 && !make_bounce) {
            g->boot_active = true;
            g->boot_x = next_x + pw * 0.5f - 16.0f;
            g->boot_y = next_y - 42.0f;
        }
        if (s == segments / 2) {
            g->has_checkpoint = true;
            g->checkpoint_x = next_x + pw * 0.5f - 16.0f;
            g->checkpoint_y = next_y - 64.0f;
        }

        int ncoins = 2 + (int)(lvl_rng(&seed) % 3);
        for (int c = 0; c < ncoins; c++) {
            float cx = next_x + 32.0f + (float)c * 44.0f;
            if (cx < next_x + pw - 20.0f) {
                add_coin(g, cx, next_y - (make_bounce ? 96.0f : 44.0f));
            }
        }

        if (s % 2 == 0 && next_y >= 300.0f) {
            RewardType rew = (s == 2) ? REWARD_BOOTS : ((s == 6) ? REWARD_STAR : REWARD_COINS);
            add_platform(g, next_x + pw * 0.5f - 24.0f, next_y - 118.0f, 48.0f, 48.0f, TILE_QBLOCK, rew);
        }

        if (!make_bounce && pw >= 192.0f && s != segments / 2) {
            uint32_t er = (lvl_rng(&seed) + (uint32_t)idx);
            EnemyType et = ENEMY_PATROL;
            if ((g->mega_mode || idx >= 2) && (er % 4 == 0)) et = ENEMY_SPIKY;
            else if (er % 3 == 0) et = ENEMY_HOPPER;
            add_enemy(g, et, next_x + pw * 0.5f - 23.0f, next_y - 46.0f,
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
        if (is_mega_king && g->enemy_count > 0) {
            g->enemies[g->enemy_count - 1].hp = 6;
            g->enemies[g->enemy_count - 1].max_hp = 6;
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
}

static void hurt_player(GameState *g, EmpEngine *eng) {
    Player *p = &g->player;
    if (p->invuln > 0.0f || p->star > 0.0f) return;
    g->hearts--;
    emp_play_sfx(eng, EMP_SFX_HURT);
    p->invuln = 1.5f;
    p->vy = -340.0f;
    p->sx.val = 1.35f; p->sy.val = 0.65f;
    spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h * 0.5f, 2, 14, 210.0f);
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

static bool game_init(EmpEngine *eng, void *user) {
    GameState *g = (GameState *)user;
    memset(g, 0, sizeof(*g));
    SpriteBank *s = &g->spr;

    bool ok = true;
    ok &= emp_load_sprite(eng, "assets/sprites/hero_idle.tga", &s->hero_idle);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_run1.tga", &s->hero_run1);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_run2.tga", &s->hero_run2);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_jump.tga", &s->hero_jump);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_star.tga", &s->hero_star);
    ok &= emp_load_sprite(eng, "assets/sprites/hero_shades.tga", &s->hero_shades);

    ok &= emp_load_sprite(eng, "assets/sprites/empathy_patrol1.tga", &s->emp_patrol[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_patrol2.tga", &s->emp_patrol[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_hopper1.tga", &s->emp_hopper[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_hopper2.tga", &s->emp_hopper[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_boss1.tga", &s->emp_boss[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_boss2.tga", &s->emp_boss[1]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_spiky1.tga", &s->emp_spiky[0]);
    ok &= emp_load_sprite(eng, "assets/sprites/empathy_spiky2.tga", &s->emp_spiky[1]);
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
    ok &= emp_load_sprite(eng, "assets/sprites/jelly_shockwave.tga", &s->jelly_shockwave);
    ok &= emp_load_sprite(eng, "assets/sprites/boot_powerup.tga",    &s->boot_powerup);
    ok &= emp_load_sprite(eng, "assets/sprites/checkpoint_off.tga",  &s->checkpoint_off);
    ok &= emp_load_sprite(eng, "assets/sprites/checkpoint_on.tga",   &s->checkpoint_on);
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
    snprintf(g->permit_code, sizeof(g->permit_code), "NONE");
    snprintf(g->permit_tier, sizeof(g->permit_tier), "STANDARD");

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
            int max_lvl = 0, best = 0, mega_max = 0;
            if (fscanf(sf, "%d %d %d", &max_lvl, &best, &mega_max) >= 1) {
                if (max_lvl >= 0 && max_lvl < TOTAL_LEVELS) g->max_unlocked_level = max_lvl;
                if (best > 0) g->best_score = best;
                if (mega_max >= 0 && mega_max < TOTAL_MEGA_LEVELS) g->mega_max_level = mega_max;
            }
            fclose(sf);
        }
        g->selected_level = g->max_unlocked_level;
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
        fprintf(sf, "%d %d %d\n", g->max_unlocked_level, g->best_score, g->mega_max_level);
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

static void game_update(EmpEngine *eng, float dt, void *user) {
    GameState *g = (GameState *)user;

    if (eng->input.mute_pressed && g->mode != MODE_REDEEM_MENU) eng->muted = !eng->muted;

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

    if (eng->input.escape_pressed || (eng->input.pause_pressed && g->mode == MODE_PLAYING)) {
        if (g->mode == MODE_PLAYING) {
            g->pause_cursor = 0;
            g->mode = MODE_PAUSED;
            return;
        }
        if (g->mode == MODE_PAUSED) {
            g->mode = MODE_PLAYING;
            return;
        }
        if (g->mode == MODE_DLC_MENU) {
            g->mode = MODE_TITLE;
            return;
        }
        eng->running = false;
        return;
    }

    if (g->mode == MODE_PAUSED) {
        if (eng->input.up_pressed) { g->pause_cursor = (g->pause_cursor + 4) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->pause_cursor = (g->pause_cursor + 1) % 5; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (g->pause_cursor == 1) {
            if (eng->input.left_pressed && eng->music_vol > 0) eng->music_vol -= 10;
            if (eng->input.right_pressed && eng->music_vol < 100) eng->music_vol += 10;
        } else if (g->pause_cursor == 2) {
            if (eng->input.left_pressed && eng->sfx_vol > 0) { eng->sfx_vol -= 10; emp_play_sfx(eng, EMP_SFX_COIN); }
            if (eng->input.right_pressed && eng->sfx_vol < 100) { eng->sfx_vol += 10; emp_play_sfx(eng, EMP_SFX_COIN); }
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed || eng->input.pause_pressed) {
            if (g->pause_cursor == 0) g->mode = MODE_PLAYING;
            else if (g->pause_cursor == 3) { load_level(g, eng, g->level_idx); g->mode = MODE_PLAYING; }
            else if (g->pause_cursor == 4) { g->mega_mode = false; g->endless_mode = false; g->mode = MODE_TITLE; }
        }
        return;
    }

    if (g->mode == MODE_PERMIT_LOCKED) {
        if (g->unlock_epoch <= (int64_t)time(NULL)) {
            g->mode = MODE_TITLE;
        } else if (eng->input.enter_pressed) {
            g->code_len = 0; g->code_input[0] = '\0'; g->code_msg[0] = '\0';
            g->mode = MODE_REDEEM_MENU;
        }
        return;
    }

    if (g->mode == MODE_DLC_MENU) {
        if (eng->input.up_pressed) { g->dlc_cursor = (g->dlc_cursor + 5) % 6; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (eng->input.down_pressed) { g->dlc_cursor = (g->dlc_cursor + 1) % 6; emp_play_sfx(eng, EMP_SFX_LAND); }
        if (g->dlc_cursor == 4 && g->dlc_unlocked && g->mega_max_level > 0) {
            if (eng->input.left_pressed && g->mega_selected > 0) g->mega_selected--;
            if (eng->input.right_pressed && g->mega_selected < g->mega_max_level) g->mega_selected++;
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            if (g->dlc_cursor == 5) {
                g->mode = MODE_TITLE;
            } else if (!g->dlc_unlocked) {
                emp_play_sfx(eng, EMP_SFX_HURT);
            } else if (g->dlc_cursor == 0) {
                g->hero_skin = (g->hero_skin + 1) % 3;
                emp_play_sfx(eng, EMP_SFX_STAR);
            } else if (g->dlc_cursor == 1) {
                g->endless_mode = false; g->mega_mode = false;
                g->hearts = 3; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                g->speedrun_timer = 0.0f;
                load_level(g, eng, 9);
                g->mode = MODE_PLAYING;
                emp_play_sfx(eng, EMP_SFX_STAR);
            } else if (g->dlc_cursor == 2) {
                g->speedrun_mode = !g->speedrun_mode;
                emp_play_sfx(eng, EMP_SFX_COIN);
            } else if (g->dlc_cursor == 3) {
                g->endless_mode = true; g->mega_mode = false;
                g->endless_wave = 1;
                g->hearts = 3; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                g->speedrun_timer = 0.0f;
                load_level(g, eng, 0);
                g->mode = MODE_PLAYING;
                emp_play_sfx(eng, EMP_SFX_STAR);
            } else if (g->dlc_cursor == 4) {
                g->mega_mode = true; g->endless_mode = false;
                g->hearts = 3; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                g->speedrun_timer = 0.0f;
                load_level(g, eng, g->mega_selected);
                g->mode = MODE_PLAYING;
                emp_play_sfx(eng, EMP_SFX_STAR);
            }
        }
        return;
    }

    if (g->mode != MODE_PLAYING) {
        if (g->mode == MODE_VICTORY) g->credits_scroll += dt * 36.0f;
        if (g->mode == MODE_TITLE) {
            if (eng->input.up_pressed) { g->menu_cursor = (g->menu_cursor + 3) % 4; emp_play_sfx(eng, EMP_SFX_LAND); }
            if (eng->input.down_pressed) { g->menu_cursor = (g->menu_cursor + 1) % 4; emp_play_sfx(eng, EMP_SFX_LAND); }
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
                if (g->menu_cursor == 0) {
                    g->endless_mode = false; g->mega_mode = false;
                    g->hearts = 3; g->score = 0; g->coins_collected = 0; g->empathy_defeated = 0;
                    g->speedrun_timer = 0.0f;
                    load_level(g, eng, g->selected_level);
                    g->mode = MODE_PLAYING;
                } else if (g->menu_cursor == 1) {
                    g->dlc_cursor = 0;
                    g->mode = MODE_DLC_MENU;
                } else if (g->menu_cursor == 2) {
                    g->code_len = 0; g->code_input[0] = '\0'; g->code_msg[0] = '\0';
                    g->mode = MODE_REDEEM_MENU;
                } else {
                    eng->running = false;
                }
            }
            return;
        }
        if (eng->input.enter_pressed || eng->input.jump_pressed) {
            if (g->mode == MODE_GAME_OVER || g->mode == MODE_VICTORY) {
                g->hearts = 3;
                g->score = 0;
                g->coins_collected = 0;
                g->empathy_defeated = 0;
                g->speedrun_timer = 0.0f;
                g->credits_scroll = 0.0f;
                if (g->endless_mode) g->endless_wave = 1;
                load_level(g, eng, g->endless_mode ? 0 : g->level_idx);
                g->mode = MODE_PLAYING;
            } else if (g->mode == MODE_LEVEL_CLEAR) {
                if (g->endless_mode) g->endless_wave++;
                load_level(g, eng, g->level_idx + 1);
                g->mode = MODE_PLAYING;
            }
        }
        return;
    }

    if (eng->input.restart_pressed) {
        load_level(g, eng, g->level_idx);
        return;
    }

    if (g->speedrun_mode) g->speedrun_timer += dt;

    /* DLC Perks: G = Cycle Skins (Classic / Golden / Shades), B = Boss Rush Warp */
    if (g->dlc_unlocked) {
        if (eng->input.golden_pressed) {
            g->hero_skin = (g->hero_skin + 1) % 3;
            emp_play_sfx(eng, EMP_SFX_STAR);
            const char *snames[3] = { "CLASSIC SKIN", "GOLDEN JELLY ON!", "SUNGLASSES HANDSOME!" };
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

    Player *p = &g->player;
    if (p->invuln > 0.0f) p->invuln -= dt;
    if (p->star > 0.0f) p->star -= dt;
    if (p->coyote > 0.0f) p->coyote -= dt;
    if (p->jump_buf > 0.0f) p->jump_buf -= dt;
    if (eng->input.jump_pressed) p->jump_buf = 0.14f;

    emp_spring_step(&p->sx, 1.0f, 230.0f, 14.0f, dt);
    emp_spring_step(&p->sy, 1.0f, 230.0f, 14.0f, dt);

    for (int i = 0; i < g->platform_count; i++) {
        emp_spring_step(&g->platforms[i].jelly, 0.0f, 280.0f, 12.0f, dt);
    }

    float max_spd = p->star > 0.0f ? 400.0f : 325.0f;
    float accel = p->grounded ? 2500.0f : 2000.0f;
    float fric  = p->grounded ? 2100.0f : 220.0f;

    if (eng->input.left && !eng->input.right) {
        p->vx -= accel * dt;
        if (p->vx < -max_spd) p->vx = -max_spd;
        p->facing = -1;
    } else if (eng->input.right && !eng->input.left) {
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

    /* High, responsive Super Mario Jump + Double Jump Boots */
    if (p->jump_buf > 0.0f && p->coyote > 0.0f) {
        p->vy = -780.0f;
        p->grounded = false;
        p->coyote = 0.0f;
        p->jump_buf = 0.0f;
        p->air_jumps = p->has_boots ? 1 : 0;
        p->sx.val = 0.74f; p->sy.val = 1.32f;
        emp_play_sfx(eng, EMP_SFX_JUMP);
        spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h, 3, 6, 110.0f);
    } else if (eng->input.jump_pressed && !p->grounded && p->air_jumps > 0) {
        p->air_jumps--;
        p->vy = -720.0f;
        p->jump_buf = 0.0f;
        p->sx.val = 0.72f; p->sy.val = 1.34f;
        emp_play_sfx(eng, EMP_SFX_BOING);
        spawn_particles(g, p->x + p->w * 0.5f, p->y + p->h, 0, 10, 140.0f);
    }

    /* Gentle variable jump cut */
    float grav = 1280.0f;
    if (!eng->input.jump && p->vy < -280.0f) {
        grav = 1750.0f;
    }
    p->vy += grav * dt;
    if (p->vy > 920.0f) p->vy = 920.0f;

    /* Move X with forgiving ledge-step forgiveness */
    p->x += p->vx * dt;
    if (p->x < 0.0f) { p->x = 0.0f; p->vx = 0.0f; }
    if (p->x + p->w > g->level_width) { p->x = g->level_width - p->w; p->vx = 0.0f; }

    for (int i = 0; i < g->platform_count; i++) {
        Platform *pl = &g->platforms[i];
        bool one_way = (pl->style != TILE_QBLOCK && pl->h <= 48.0f);
        if (one_way) continue; /* Allow jumping freely through floating platforms */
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

    /* Move Y */
    bool was_grounded = p->grounded;
    float prev_bottom = p->y + p->h;
    p->grounded = false;
    p->y += p->vy * dt;

    for (int i = 0; i < g->platform_count; i++) {
        Platform *pl = &g->platforms[i];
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
                        p->star = 7.5f;
                        emp_play_sfx(eng, EMP_SFX_STAR);
                        add_popup(g, pl->x + pl->w * 0.5f, pl->y - 14.0f, "JELLY STAR!");
                        spawn_particles(g, pl->x + pl->w * 0.5f, pl->y, 0, 18, 220.0f);
                    } else if (pl->reward == REWARD_BOOTS) {
                        p->has_boots = true;
                        p->air_jumps = 1;
                        emp_play_sfx(eng, EMP_SFX_STAR);
                        add_popup(g, pl->x + pl->w * 0.5f, pl->y - 14.0f, "DOUBLE JUMP BOOTS!");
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
        g->hearts--;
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

    /* Double-Jump Boots Pickup */
    if (g->boot_active && emp_aabb_overlap(p->x, p->y, p->w, p->h, g->boot_x, g->boot_y, 32.0f, 32.0f)) {
        g->boot_active = false;
        p->has_boots = true;
        p->air_jumps = 1;
        emp_play_sfx(eng, EMP_SFX_STAR);
        add_popup(g, g->boot_x + 16.0f, g->boot_y - 10.0f, "DOUBLE JUMP BOOTS!");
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

    /* Coins */
    float pcx = p->x + p->w * 0.5f;
    float pcy = p->y + p->h * 0.5f;
    for (int i = 0; i < g->coin_count; i++) {
        Coin *c = &g->coins[i];
        if (c->collected) continue;
        float dx = pcx - c->x;
        float dy = pcy - c->y;
        if (dx * dx + dy * dy < 38.0f * 38.0f) {
            c->collected = true;
            g->coins_collected++;
            g->score += 100;
            emp_play_sfx(eng, EMP_SFX_COIN);
            add_popup(g, c->x, c->y - 12.0f, "+100");
            spawn_particles(g, c->x, c->y, 0, 8, 140.0f);
        }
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

        if (e->type == ENEMY_HOPPER || e->type == ENEMY_BOSS) {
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

        /* Boss Empathy Shockwave Attack */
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

        if (emp_aabb_overlap(p->x + 4, p->y + 4, p->w - 8, p->h - 4, e->x, e->y, e->w, e->h)) {
            bool is_stomp = (p->vy > 0.0f) && ((p->y + p->h - p->vy * dt) <= e->y + e->h * 0.62f);
            bool invincible_stomp = (p->star > 0.0f || g->hero_skin == 1);
            if (e->type == ENEMY_SPIKY && !invincible_stomp) {
                hurt_player(g, eng);
            } else if (invincible_stomp || is_stomp) {
                e->hp--;
                p->vy = eng->input.jump ? -640.0f : -460.0f;
                p->sx.val = 1.32f; p->sy.val = 0.68f;
                emp_play_sfx(eng, EMP_SFX_SQUISH);
                if (e->hp <= 0) {
                    e->dead = true;
                    e->squish_timer = 0.5f;
                    g->empathy_defeated++;
                    int pts = (e->type == ENEMY_BOSS) ? 1000 : 200;
                    g->score += pts;
                    char msg[40];
                    snprintf(msg, sizeof(msg), "EMPATHY SQUISHED +%d", pts);
                    add_popup(g, e->x + e->w * 0.5f, e->y - 8.0f, msg);
                    spawn_particles(g, e->x + e->w * 0.5f, e->y + e->h * 0.5f, 1, e->type == ENEMY_BOSS ? 26 : 14, 230.0f);
                    if (e->type == ENEMY_BOSS) g->coins_collected += 10;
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
                hurt_player(g, eng);
            }
        }
    }

    /* Boss Shockwaves */
    for (int i = g->shockwave_count - 1; i >= 0; i--) {
        Shockwave *sw = &g->shockwaves[i];
        sw->x += sw->vx * dt;
        sw->life -= dt;
        if (emp_aabb_overlap(p->x + 6, p->y + 6, p->w - 12, p->h - 8, sw->x, sw->y, 28.0f, 28.0f)) {
            hurt_player(g, eng);
            sw->life = 0.0f;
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
        if (g->mega_mode) {
            if (g->level_idx + 1 > g->mega_max_level && g->level_idx + 1 < TOTAL_MEGA_LEVELS) {
                g->mega_max_level = g->level_idx + 1;
            }
        } else if (!g->endless_mode && g->level_idx + 1 > g->max_unlocked_level && g->level_idx + 1 < TOTAL_LEVELS) {
            g->max_unlocked_level = g->level_idx + 1;
        }
        write_save(g, eng);
        spawn_particles(g, g->flag_x, g->flag_y - 120.0f, 0, 24, 240.0f);
        if (g->endless_mode) {
            g->mode = MODE_LEVEL_CLEAR;
        } else if (g->mega_mode) {
            if (g->level_idx < TOTAL_MEGA_LEVELS - 1) g->mode = MODE_LEVEL_CLEAR;
            else { g->mode = MODE_VICTORY; g->credits_scroll = 0.0f; }
        } else {
            if (g->level_idx < TOTAL_LEVELS - 1) g->mode = MODE_LEVEL_CLEAR;
            else { g->mode = MODE_VICTORY; g->credits_scroll = 0.0f; }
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

    /* Smooth camera */
    float target_cam = p->x - (float)VIEW_W * 0.36f;
    if (target_cam < 0.0f) target_cam = 0.0f;
    if (target_cam > g->level_width - VIEW_W) target_cam = g->level_width - VIEW_W;
    eng->cam_x += (target_cam - eng->cam_x) * fminf(1.0f, dt * 8.0f);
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

    for (int i = 0; i < g->platform_count; i++) {
        const Platform *pl = &g->platforms[i];
        TileStyle st = pl->used ? TILE_USED : pl->style;
        emp_draw_sprite_tiled_world(eng, &s->tile[st], pl->x, pl->y + pl->jelly.val, pl->w, pl->h);
    }

    if (g->has_checkpoint) {
        emp_draw_sprite_world(eng, g->checkpoint_active ? &s->checkpoint_on : &s->checkpoint_off,
                              g->checkpoint_x, g->checkpoint_y, false);
    }
    if (g->boot_active) {
        float bbob = sinf(eng->time * 4.5f) * 4.0f;
        emp_draw_sprite_world(eng, &s->boot_powerup, g->boot_x, g->boot_y + bbob, false);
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

    const Player *p = &g->player;
    bool blink_hide = (p->invuln > 0.0f) && ((((int)(eng->time * 16.0f)) & 1) == 0);
    if (!blink_hide) {
        const EmpSprite *hspr = &s->hero_idle;
        if (p->star > 0.0f || g->hero_skin == 1) hspr = &s->hero_star;
        else if (g->hero_skin == 2) hspr = &s->hero_shades;
        else if (!p->grounded) hspr = &s->hero_jump;
        else if (fabsf(p->vx) > 25.0f) hspr = (((int)p->walk_phase) & 1) ? &s->hero_run1 : &s->hero_run2;

        emp_draw_sprite_scaled_world(
            eng, hspr,
            p->x + p->w * 0.5f, p->y + p->h + 3.0f,
            p->sx.val, p->sy.val,
            p->facing < 0, 255
        );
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
    for (int i = 0; i < 3; i++) {
        const EmpSprite *hs = (i < g->hearts) ? &s->heart_full : &s->heart_empty;
        emp_draw_sprite(eng, hs, 14.0f + (float)(i * 28), 10.0f, false);
    }
    emp_draw_sprite(eng, &s->coin[0], 116.0f, 8.0f, false);
    char buf[96];
    snprintf(buf, sizeof(buf), "X%02d", g->coins_collected);
    emp_draw_text(eng, &s->font_atlas, buf, 148, 14, 1);

    snprintf(buf, sizeof(buf), "EMPATHY:%d  SCORE:%05d", g->empathy_defeated, g->score);
    emp_draw_text(eng, &s->font_atlas, buf, 214, 14, 1);

    if (g->speedrun_mode) {
        int mins = (int)(g->speedrun_timer / 60.0f);
        float secs = fmodf(g->speedrun_timer, 60.0f);
        snprintf(buf, sizeof(buf), "%02d:%05.2f", mins, secs);
        emp_draw_text(eng, &s->font_atlas, buf, 530, 14, 1);
    }

    emp_draw_text(eng, &s->font_atlas, g->level_name, VIEW_W - (int)strlen(g->level_name) * 12 - 14, 14, 1);

    if (g->mode != MODE_PLAYING) {
        emp_draw_rect_alpha(eng, 0, 44, VIEW_W, VIEW_H - 44, 0xAC0F172Au);
        emp_draw_sprite(eng, &s->title_banner, (VIEW_W - s->title_banner.w) * 0.5f, 62.0f, false);
        const EmpSprite *prev_spr = (g->hero_skin == 1) ? &s->hero_star : ((g->hero_skin == 2) ? &s->hero_shades : &s->hero_idle);
        emp_draw_sprite_scaled_world(eng, prev_spr, eng->cam_x + VIEW_W * 0.5f, 256.0f, 1.32f, 1.32f, false, 255);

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
            emp_draw_text_centered(eng, &s->font_atlas, "PRESS ENTER TO REDEEM A NEW PERMIT OR DLC CODE", VIEW_W / 2, 356, 1);
        } else if (g->mode == MODE_TITLE) {
            snprintf(buf, sizeof(buf), "PERMIT: %s  |  DLC: %s  |  BEST: %05d",
                     g->permit_tier, g->dlc_unlocked ? "ALL UNLOCKED" : "NONE", g->best_score);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 278, 1);

            char play_lbl[64];
            snprintf(play_lbl, sizeof(play_lbl), "PLAY GAME (LVL %d/%d)", g->selected_level + 1, g->max_unlocked_level + 1);
            const char *items[4] = {
                play_lbl,
                g->dlc_unlocked ? "DLC MANAGER (UNLOCKED!)" : "DLC MANAGER (LOCKED)",
                "REDEEM PERMIT / DLC CODE",
                "QUIT GAME"
            };
            for (int i = 0; i < 4; i++) {
                int iy = 316 + i * 36;
                if (i == g->menu_cursor) {
                    emp_draw_rect_alpha(eng, VIEW_W / 2 - 220, iy - 6, 440, 28, 0xC0EC4899u);
                    snprintf(buf, sizeof(buf), "> %s <", items[i]);
                    emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, iy, 1);
                } else {
                    emp_draw_text_centered(eng, &s->font_atlas, items[i], VIEW_W / 2, iy, 1);
                }
            }
            emp_draw_text_centered(eng, &s->font_atlas, "UP/DOWN: SELECT   LEFT/RIGHT: LEVEL   ENTER: CONFIRM", VIEW_W / 2, 474, 1);
        } else if (g->mode == MODE_DLC_MENU) {
            emp_draw_text_centered(eng, &s->font_atlas,
                g->dlc_unlocked ? "DLC MANAGER - ALL DLC ACTIVE!" : "DLC MANAGER - REDEEM A DLC CODE FIRST!",
                VIEW_W / 2, 266, 1);

            static const char *SKIN_NAMES[3] = { "CLASSIC", "GOLDEN JELLY", "SUNGLASSES" };
            char skin_lbl[64], spd_lbl[64], mega_lbl[64];
            snprintf(skin_lbl, sizeof(skin_lbl), "HERO SKIN: [%s]", !g->dlc_unlocked ? "LOCKED" : SKIN_NAMES[g->hero_skin]);
            snprintf(spd_lbl, sizeof(spd_lbl), "SPEEDRUN TIMER: [%s]", !g->dlc_unlocked ? "LOCKED" : (g->speedrun_mode ? "ON" : "OFF"));
            if (g->dlc_unlocked) {
                snprintf(mega_lbl, sizeof(mega_lbl), "MEGA PACK: LVL %d/%d", g->mega_selected + 1, TOTAL_MEGA_LEVELS);
            } else {
                snprintf(mega_lbl, sizeof(mega_lbl), "MEGA PACK 2500 LVLS: [LOCKED]");
            }
            const char *ditems[6] = {
                skin_lbl,
                g->dlc_unlocked ? "LAUNCH BOSS RUSH (LVL 10)" : "BOSS RUSH MODE: [LOCKED]",
                spd_lbl,
                g->dlc_unlocked ? "LAUNCH ENDLESS MODE" : "ENDLESS MODE: [LOCKED]",
                mega_lbl,
                "BACK TO MAIN MENU"
            };
            for (int i = 0; i < 6; i++) {
                int iy = 294 + i * 29;
                if (i == g->dlc_cursor) {
                    emp_draw_rect_alpha(eng, VIEW_W / 2 - 230, iy - 4, 460, 24, 0xC0EC4899u);
                    snprintf(buf, sizeof(buf), "> %s <", ditems[i]);
                    emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, iy, 1);
                } else {
                    emp_draw_text_centered(eng, &s->font_atlas, ditems[i], VIEW_W / 2, iy, 1);
                }
            }
            emp_draw_text_centered(eng, &s->font_atlas, "L/R: SELECT MEGA LVL   ENTER/SPACE: LAUNCH   ESC: BACK", VIEW_W / 2, 476, 1);
        } else if (g->mode == MODE_PAUSED) {
            emp_draw_text_centered(eng, &s->font_atlas, "PAUSED", VIEW_W / 2, 268, 2);
            char mus_lbl[64], sfx_lbl[64];
            snprintf(mus_lbl, sizeof(mus_lbl), "MUSIC VOLUME: [%d%%]", eng->music_vol);
            snprintf(sfx_lbl, sizeof(sfx_lbl), "SFX VOLUME: [%d%%]", eng->sfx_vol);
            const char *pitems[5] = {
                "RESUME GAME",
                mus_lbl,
                sfx_lbl,
                "RESTART LEVEL",
                "QUIT TO MAIN MENU"
            };
            for (int i = 0; i < 5; i++) {
                int iy = 312 + i * 31;
                if (i == g->pause_cursor) {
                    emp_draw_rect_alpha(eng, VIEW_W / 2 - 220, iy - 4, 440, 25, 0xC0EC4899u);
                    snprintf(buf, sizeof(buf), "> %s <", pitems[i]);
                    emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, iy, 1);
                } else {
                    emp_draw_text_centered(eng, &s->font_atlas, pitems[i], VIEW_W / 2, iy, 1);
                }
            }
            emp_draw_text_centered(eng, &s->font_atlas, "LEFT/RIGHT: VOLUME   ENTER: SELECT   P/ESC: RESUME", VIEW_W / 2, 476, 1);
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
            if (g->endless_mode) snprintf(buf, sizeof(buf), "ENDLESS WAVE %d CLEAR!", g->endless_wave);
            else if (g->mega_mode) snprintf(buf, sizeof(buf), "MEGA LEVEL %d/%d CLEAR!", g->level_idx + 1, TOTAL_MEGA_LEVELS);
            else snprintf(buf, sizeof(buf), "LEVEL %d/%d CLEAR!", g->level_idx + 1, TOTAL_LEVELS);
            emp_draw_text_centered(eng, &s->font_atlas, buf, VIEW_W / 2, 344, 2);
            emp_draw_text_centered(eng, &s->font_atlas, "PRESS SPACE OR ENTER FOR NEXT LEVEL", VIEW_W / 2, 410, 1);
        } else if (g->mode == MODE_GAME_OVER) {
            emp_draw_text_centered(eng, &s->font_atlas, "TOO MUCH EMPATHY! GAME OVER", VIEW_W / 2, 344, 2);
            emp_draw_text_centered(eng, &s->font_atlas, "PRESS SPACE OR ENTER TO TRY AGAIN", VIEW_W / 2, 410, 1);
        } else if (g->mode == MODE_VICTORY) {
            char score_line[96];
            snprintf(score_line, sizeof(score_line), "FINAL SCORE: %d   COINS: %d   EMPATHY: %d",
                     g->score, g->coins_collected, g->empathy_defeated);
            const char *credits[9] = {
                g->mega_mode ? "2500 MEGA LEVELS COMPLETE!" : "100 LEVELS COMPLETE! KING OF JELLY!",
                "EMPATHY KING DEFEATED!",
                score_line,
                "ENGINE: EMPATHY 2D ENGINE (C11)",
                "SPRITES: 100% HANDSOME JELLY PIXEL ART",
                "PERMIT SYSTEM: PICKLE PAPER PORTAL",
                "SPECIAL THANKS: ALL JELLY HEROES!",
                "THANKS FOR PLAYING HANDSOME JELLY BROS!",
                "PRESS SPACE OR ENTER TO PLAY AGAIN"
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
    emp_free_sprite(&s->hero_idle); emp_free_sprite(&s->hero_run1); emp_free_sprite(&s->hero_run2);
    emp_free_sprite(&s->hero_jump); emp_free_sprite(&s->hero_star); emp_free_sprite(&s->hero_shades);
    for (int i = 0; i < 2; i++) {
        emp_free_sprite(&s->emp_patrol[i]);
        emp_free_sprite(&s->emp_hopper[i]);
        emp_free_sprite(&s->emp_boss[i]);
        emp_free_sprite(&s->emp_spiky[i]);
        emp_free_sprite(&s->flag_banner[i]);
    }
    emp_free_sprite(&s->jelly_shockwave); emp_free_sprite(&s->boot_powerup);
    emp_free_sprite(&s->checkpoint_off); emp_free_sprite(&s->checkpoint_on);
    emp_free_sprite(&s->emp_squished);
    emp_free_sprite(&s->badge_empathy); emp_free_sprite(&s->badge_boss);
    for (int i = 0; i < 4; i++) {
        emp_free_sprite(&s->coin[i]);
        emp_free_sprite(&s->particle[i]);
    }
    for (int i = 0; i < 7; i++) emp_free_sprite(&s->tile[i]);
    emp_free_sprite(&s->cloud); emp_free_sprite(&s->hill);
    emp_free_sprite(&s->flag_pole);
    emp_free_sprite(&s->heart_full); emp_free_sprite(&s->heart_empty);
    emp_free_sprite(&s->font_atlas); emp_free_sprite(&s->title_banner);
}

int main(void) {
    EmpEngine eng;
    GameState state;
    EmpCallbacks cb = {
        .on_init = game_init,
        .on_update = game_update,
        .on_render = game_render,
        .on_shutdown = game_shutdown
    };
    return emp_run(&eng, "Handsome Jelly Bros — Empathy 2D Engine (100 Levels)", VIEW_W, VIEW_H, cb, &state);
}
