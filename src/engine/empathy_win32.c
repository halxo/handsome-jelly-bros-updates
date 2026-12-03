#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

#include "empathy.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static uint8_t *g_sfx_wavs[EMP_SFX_COUNT] = {0};

static uint8_t *build_wav_tone(float f0, float f1, float dur_sec, int wave_type, float vol) {
    const int rate = 22050;
    int samples = (int)(rate * dur_sec);
    if (samples < 64) samples = 64;
    uint32_t data_bytes = (uint32_t)(samples * 2);
    uint32_t file_bytes = 44 + data_bytes;

    uint8_t *buf = (uint8_t *)malloc(file_bytes);
    if (!buf) return NULL;

    /* Standard 44-byte PCM WAV header */
    memcpy(buf + 0, "RIFF", 4);
    uint32_t riff_sz = file_bytes - 8;
    memcpy(buf + 4, &riff_sz, 4);
    memcpy(buf + 8, "WAVEfmt ", 8);
    uint32_t fmt_sz = 16;
    uint16_t audio_fmt = 1;
    uint16_t channels = 1;
    uint32_t sr = (uint32_t)rate;
    uint32_t byte_rate = sr * 2;
    uint16_t block_align = 2;
    uint16_t bps = 16;
    memcpy(buf + 16, &fmt_sz, 4);
    memcpy(buf + 20, &audio_fmt, 2);
    memcpy(buf + 22, &channels, 2);
    memcpy(buf + 24, &sr, 4);
    memcpy(buf + 28, &byte_rate, 4);
    memcpy(buf + 32, &block_align, 2);
    memcpy(buf + 34, &bps, 2);
    memcpy(buf + 36, "data", 4);
    memcpy(buf + 40, &data_bytes, 4);

    int16_t *pcm = (int16_t *)(buf + 44);
    double phase = 0.0;
    for (int i = 0; i < samples; i++) {
        float t = (float)i / (float)samples;
        float freq = f0 + (f1 - f0) * t;
        phase += (2.0 * M_PI * (double)freq) / (double)rate;
        float s = 0.0f;
        if (wave_type == 0) {
            s = sinf((float)phase);
        } else if (wave_type == 1) {
            s = sinf((float)phase) >= 0.0f ? 0.7f : -0.7f;
        } else {
            /* triangle */
            double cyc = fmod(phase / (2.0 * M_PI), 1.0);
            s = (float)(cyc < 0.5 ? (4.0 * cyc - 1.0) : (3.0 - 4.0 * cyc));
        }
        float env = (1.0f - t) * (1.0f - t);
        int v = (int)(s * env * vol * 32000.0f);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        pcm[i] = (int16_t)v;
    }
    return buf;
}

void emp_audio_init(void) {
    g_sfx_wavs[EMP_SFX_JUMP]   = build_wav_tone(260.0f, 600.0f, 0.15f, 2, 0.35f);
    g_sfx_wavs[EMP_SFX_BOING]  = build_wav_tone(210.0f, 820.0f, 0.24f, 0, 0.40f);
    g_sfx_wavs[EMP_SFX_LAND]   = build_wav_tone(180.0f,  90.0f, 0.08f, 0, 0.25f);
    g_sfx_wavs[EMP_SFX_COIN]   = build_wav_tone(987.0f, 1318.0f, 0.16f, 1, 0.25f);
    g_sfx_wavs[EMP_SFX_SQUISH] = build_wav_tone(440.0f, 120.0f, 0.15f, 1, 0.35f);
    g_sfx_wavs[EMP_SFX_BONK]   = build_wav_tone(220.0f, 460.0f, 0.12f, 1, 0.30f);
    g_sfx_wavs[EMP_SFX_STAR]   = build_wav_tone(523.0f, 1046.0f, 0.35f, 2, 0.35f);
    g_sfx_wavs[EMP_SFX_HURT]   = build_wav_tone(310.0f, 100.0f, 0.25f, 1, 0.38f);
    g_sfx_wavs[EMP_SFX_WIN]    = build_wav_tone(523.0f, 1318.0f, 0.45f, 2, 0.40f);
}

void emp_audio_shutdown(void) {
    PlaySoundA(NULL, NULL, 0);
    for (int i = 0; i < EMP_SFX_COUNT; i++) {
        free(g_sfx_wavs[i]);
        g_sfx_wavs[i] = NULL;
    }
}

void emp_play_sfx(EmpEngine *eng, EmpSfxId id) {
    if (!eng || eng->muted) return;
    if (id < 0 || id >= EMP_SFX_COUNT) return;
    if (g_sfx_wavs[id]) {
        PlaySoundA((LPCSTR)g_sfx_wavs[id], NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
}

static EmpEngine *g_eng = NULL;

static LRESULT CALLBACK emp_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            if (g_eng) g_eng->running = false;
            PostQuitMessage(0);
            return 0;
        case WM_KEYDOWN:
            if (g_eng) {
                bool was_down = (lParam & (1 << 30)) != 0;
                if (wParam == VK_LEFT || wParam == 'A') {
                    if (!was_down) g_eng->input.left_pressed = true;
                    g_eng->input.left = true;
                }
                if (wParam == VK_RIGHT || wParam == 'D') {
                    if (!was_down) g_eng->input.right_pressed = true;
                    g_eng->input.right = true;
                }
                if (wParam == VK_SPACE || wParam == VK_UP || wParam == 'W') {
                    if (!was_down) g_eng->input.jump_pressed = true;
                    g_eng->input.jump = true;
                }
                if (wParam == VK_UP && !was_down)     g_eng->input.up_pressed = true;
                if (wParam == VK_DOWN && !was_down)   g_eng->input.down_pressed = true;
                if (wParam == VK_BACK && !was_down)   g_eng->input.backspace_pressed = true;
                if (wParam == VK_RETURN && !was_down) g_eng->input.enter_pressed = true;
                if (wParam == 'R' && !was_down)       g_eng->input.restart_pressed = true;
                if (wParam == 'M' && !was_down)       g_eng->input.mute_pressed = true;
                if (wParam == 'G' && !was_down)       g_eng->input.golden_pressed = true;
                if (wParam == 'B' && !was_down)       g_eng->input.boss_rush_pressed = true;
                if (wParam == VK_ESCAPE && !was_down) g_eng->input.escape_pressed = true;
            }
            return 0;
        case WM_CHAR:
            if (g_eng && wParam >= 32 && wParam < 127) {
                g_eng->input.typed_char = (char)wParam;
            }
            return 0;
        case WM_KEYUP:
            if (g_eng) {
                if (wParam == VK_LEFT || wParam == 'A')  g_eng->input.left = false;
                if (wParam == VK_RIGHT || wParam == 'D') g_eng->input.right = false;
                if (wParam == VK_SPACE || wParam == VK_UP || wParam == 'W') g_eng->input.jump = false;
            }
            return 0;
        case WM_KILLFOCUS:
            if (g_eng) {
                g_eng->input.left = false;
                g_eng->input.right = false;
                g_eng->input.jump = false;
            }
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int emp_run(EmpEngine *eng, const char *title, int width, int height, EmpCallbacks cb, void *user) {
    memset(eng, 0, sizeof(*eng));
    eng->width = width;
    eng->height = height;
    eng->running = true;
    eng->framebuffer = (uint32_t *)calloc((size_t)width * (size_t)height, sizeof(uint32_t));
    if (!eng->framebuffer) return 1;

    /* Resolve executable directory for asset loading */
    GetModuleFileNameA(NULL, eng->base_dir, sizeof(eng->base_dir));
    char *slash = strrchr(eng->base_dir, '\\');
    if (slash) *slash = '\0';

    g_eng = eng;
    emp_audio_init();

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = emp_wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = "EmpathyEngineWindowClass";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(101));
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    RegisterClassA(&wc);

    RECT rc = {0, 0, width, height};
    DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    AdjustWindowRect(&rc, style, FALSE);

    int win_w = rc.right - rc.left;
    int win_h = rc.bottom - rc.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - win_w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - win_h) / 2;

    HWND hwnd = CreateWindowExA(
        0, wc.lpszClassName, title, style,
        sx, sy, win_w, win_h,
        NULL, NULL, hInst, NULL
    );
    if (!hwnd) {
        free(eng->framebuffer);
        return 1;
    }

    if (cb.on_init && !cb.on_init(eng, user)) {
        MessageBoxA(hwnd, "Empathy Engine failed to load 2D sprite assets.\nMake sure the 'assets/sprites' folder is next to HandsomeJellyBros.exe.", "Empathy Engine Error", MB_ICONERROR | MB_OK);
        DestroyWindow(hwnd);
        free(eng->framebuffer);
        return 1;
    }

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; /* top-down DIB */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC hdc = GetDC(hwnd);
    LARGE_INTEGER freq, prev, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    MSG msg;
    while (eng->running) {
        eng->input.left_pressed = false;
        eng->input.right_pressed = false;
        eng->input.up_pressed = false;
        eng->input.down_pressed = false;
        eng->input.jump_pressed = false;
        eng->input.enter_pressed = false;
        eng->input.restart_pressed = false;
        eng->input.mute_pressed = false;
        eng->input.golden_pressed = false;
        eng->input.boss_rush_pressed = false;
        eng->input.backspace_pressed = false;
        eng->input.escape_pressed = false;
        eng->input.typed_char = 0;

        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                eng->running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!eng->running) break;

        QueryPerformanceCounter(&now);
        float dt = (float)(now.QuadPart - prev.QuadPart) / (float)freq.QuadPart;
        prev = now;
        if (dt > 0.033f) dt = 0.033f;
        if (dt < 0.001f) dt = 0.001f;

        eng->time += dt;
        if (cb.on_update) cb.on_update(eng, dt, user);
        if (cb.on_render) cb.on_render(eng, user);

        RECT client;
        GetClientRect(hwnd, &client);
        int cw = client.right - client.left;
        int ch = client.bottom - client.top;
        StretchDIBits(
            hdc,
            0, 0, cw, ch,
            0, 0, width, height,
            eng->framebuffer, &bmi, DIB_RGB_COLORS, SRCCOPY
        );

        Sleep(1);
    }

    if (cb.on_shutdown) cb.on_shutdown(eng, user);
    ReleaseDC(hwnd, hdc);
    emp_audio_shutdown();
    free(eng->framebuffer);
    return 0;
}

#endif /* _WIN32 */
