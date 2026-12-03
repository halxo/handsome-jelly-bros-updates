#ifndef _WIN32

#include "empathy.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void emp_audio_init(void) {}
void emp_audio_shutdown(void) {}
void emp_play_sfx(EmpEngine *eng, EmpSfxId id) {
    (void)eng; (void)id;
}

int emp_run(EmpEngine *eng, const char *title, int width, int height, EmpCallbacks cb, void *user) {
    (void)title;
    memset(eng, 0, sizeof(*eng));
    eng->width = width;
    eng->height = height;
    eng->running = true;
    eng->framebuffer = (uint32_t *)calloc((size_t)width * (size_t)height, sizeof(uint32_t));
    if (!eng->framebuffer) return 1;
    snprintf(eng->base_dir, sizeof(eng->base_dir), ".");

    if (cb.on_init && !cb.on_init(eng, user)) {
        fprintf(stderr, "Empathy headless init failed!\n");
        free(eng->framebuffer);
        return 1;
    }

    const float dt = 1.0f / 60.0f;

    /* Frame 1: Title screen */
    if (cb.on_update) cb.on_update(eng, dt, user);
    if (cb.on_render) cb.on_render(eng, user);
    emp_save_framebuffer_tga(eng, "preview_title.tga");

    /* Press Enter to start game */
    eng->input.enter_pressed = true;
    if (cb.on_update) cb.on_update(eng, dt, user);
    eng->input.enter_pressed = false;

    /* Simulate running right & jumping to collect coins and stomp Empathy */
    for (int f = 0; f < 130; f++) {
        eng->time += dt;
        eng->input.right = true;
        eng->input.jump_pressed = (f == 25 || f == 80);
        eng->input.jump = (f >= 25 && f < 45) || (f >= 80 && f < 100);
        if (cb.on_update) cb.on_update(eng, dt, user);
        if (cb.on_render) cb.on_render(eng, user);
        if (f == 40) {
            emp_save_framebuffer_tga(eng, "preview_gameplay.tga");
        }
    }
    emp_save_framebuffer_tga(eng, "preview_action.tga");

    if (cb.on_shutdown) cb.on_shutdown(eng, user);
    free(eng->framebuffer);
    return 0;
}

#endif /* !_WIN32 */
