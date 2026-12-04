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

static EmpEngine *g_eng = NULL;

#define AUDIO_RATE      22050
#define AUDIO_BUF_SAMPS 1024
#define AUDIO_NUM_BUFS  3
#define MAX_SFX_VOICES  8

typedef struct {
    int16_t *samples;
    int len;
} SfxClip;

typedef struct {
    int sfx_id;
    int pos;
    bool active;
} SfxVoice;

static SfxClip g_sfx[EMP_SFX_COUNT] = {0};
static SfxVoice g_voices[MAX_SFX_VOICES] = {0};
static int16_t *g_music_pcm = NULL;
static int g_music_len = 0;
static int g_music_pos = 0;

static HWAVEOUT g_waveout = NULL;
static WAVEHDR g_whdr[AUDIO_NUM_BUFS];
static int16_t g_wbuf[AUDIO_NUM_BUFS][AUDIO_BUF_SAMPS];
static CRITICAL_SECTION g_audio_cs;
static HANDLE g_audio_thread = NULL;
static volatile bool g_audio_running = false;

static SfxClip build_pcm_tone(float f0, float f1, float dur_sec, int wave_type, float vol) {
    SfxClip clip = {0};
    int samples = (int)(AUDIO_RATE * dur_sec);
    if (samples < 64) samples = 64;
    int16_t *pcm = (int16_t *)malloc((size_t)samples * sizeof(int16_t));
    if (!pcm) return clip;

    double phase = 0.0;
    for (int i = 0; i < samples; i++) {
        float t = (float)i / (float)samples;
        float freq = f0 + (f1 - f0) * t;
        phase += (2.0 * M_PI * (double)freq) / (double)AUDIO_RATE;
        float s = 0.0f;
        if (wave_type == 0) {
            s = sinf((float)phase);
        } else if (wave_type == 1) {
            s = sinf((float)phase) >= 0.0f ? 0.7f : -0.7f;
        } else {
            double cyc = fmod(phase / (2.0 * M_PI), 1.0);
            s = (float)(cyc < 0.5 ? (4.0 * cyc - 1.0) : (3.0 - 4.0 * cyc));
        }
        float env = (1.0f - t) * (1.0f - t);
        int v = (int)(s * env * vol * 28000.0f);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        pcm[i] = (int16_t)v;
    }
    clip.samples = pcm;
    clip.len = samples;
    return clip;
}

static void build_chiptune_loop(void) {
    /* Cheerful 32-step Mario-style jelly chiptune loop (C major / G7) */
    static const float lead_hz[32] = {
        523.25f, 0, 659.25f, 783.99f,  659.25f, 0, 523.25f, 587.33f,
        659.25f, 659.25f, 0, 523.25f,  587.33f, 0, 392.00f, 0,
        523.25f, 0, 659.25f, 783.99f,  880.00f, 0, 783.99f, 659.25f,
        587.33f, 659.25f, 523.25f, 0,  392.00f, 440.00f, 493.88f, 0
    };
    static const float bass_hz[32] = {
        130.81f, 0, 196.00f, 0, 130.81f, 0, 196.00f, 0,
        146.83f, 0, 196.00f, 0, 196.00f, 0, 146.83f, 0,
        130.81f, 0, 196.00f, 0, 174.61f, 0, 130.81f, 0,
        196.00f, 0, 130.81f, 0, 196.00f, 0, 146.83f, 0
    };

    const int step_samps = AUDIO_RATE / 7; /* ~142ms per eighth note */
    g_music_len = step_samps * 32;
    g_music_pcm = (int16_t *)calloc((size_t)g_music_len, sizeof(int16_t));
    if (!g_music_pcm) return;

    double lp = 0.0, bp = 0.0;
    for (int st = 0; st < 32; st++) {
        float lf = lead_hz[st];
        float bf = bass_hz[st];
        for (int i = 0; i < step_samps; i++) {
            float t = (float)i / (float)step_samps;
            float env = (t < 0.06f) ? (t / 0.06f) : (1.0f - t * 0.65f);
            float mix = 0.0f;
            if (lf > 0.0f) {
                lp += (2.0 * M_PI * (double)lf) / (double)AUDIO_RATE;
                float sq = (sinf((float)lp) >= 0.0f) ? 1.0f : -1.0f;
                mix += sq * env * 2200.0f;
            }
            if (bf > 0.0f) {
                bp += (2.0 * M_PI * (double)bf) / (double)AUDIO_RATE;
                double cyc = fmod(bp / (2.0 * M_PI), 1.0);
                float tri = (float)(cyc < 0.5 ? (4.0 * cyc - 1.0) : (3.0 - 4.0 * cyc));
                mix += tri * (1.0f - t * 0.4f) * 2600.0f;
            }
            int v = (int)mix;
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            g_music_pcm[st * step_samps + i] = (int16_t)v;
        }
    }
}

static void mix_audio_buffer(int16_t *out, int count) {
    bool muted = (g_eng && g_eng->muted);
    if (muted) {
        memset(out, 0, (size_t)count * sizeof(int16_t));
        return;
    }

    int mvol = g_eng ? g_eng->music_vol : 100;
    int svol = g_eng ? g_eng->sfx_vol : 100;

    EnterCriticalSection(&g_audio_cs);
    for (int i = 0; i < count; i++) {
        int32_t acc = 0;
        if (g_music_pcm && g_music_len > 0 && mvol > 0) {
            acc += (g_music_pcm[g_music_pos] * mvol) / 100;
            g_music_pos = (g_music_pos + 1) % g_music_len;
        }
        for (int v = 0; v < MAX_SFX_VOICES; v++) {
            if (!g_voices[v].active) continue;
            SfxClip *c = &g_sfx[g_voices[v].sfx_id];
            if (g_voices[v].pos < c->len) {
                acc += (c->samples[g_voices[v].pos++] * svol) / 100;
            } else {
                g_voices[v].active = false;
            }
        }
        if (acc > 32767) acc = 32767;
        if (acc < -32768) acc = -32768;
        out[i] = (int16_t)acc;
    }
    LeaveCriticalSection(&g_audio_cs);
}

static DWORD WINAPI audio_thread_proc(LPVOID param) {
    (void)param;
    while (g_audio_running) {
        for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
            if (g_whdr[i].dwFlags & WHDR_DONE) {
                mix_audio_buffer(g_wbuf[i], AUDIO_BUF_SAMPS);
                waveOutWrite(g_waveout, &g_whdr[i], sizeof(WAVEHDR));
            }
        }
        Sleep(10);
    }
    return 0;
}

void emp_audio_init(void) {
    InitializeCriticalSection(&g_audio_cs);
    g_sfx[EMP_SFX_JUMP]   = build_pcm_tone(260.0f, 600.0f, 0.15f, 2, 0.35f);
    g_sfx[EMP_SFX_BOING]  = build_pcm_tone(210.0f, 820.0f, 0.24f, 0, 0.40f);
    g_sfx[EMP_SFX_LAND]   = build_pcm_tone(180.0f,  90.0f, 0.08f, 0, 0.22f);
    g_sfx[EMP_SFX_COIN]   = build_pcm_tone(987.0f, 1318.0f, 0.16f, 1, 0.25f);
    g_sfx[EMP_SFX_SQUISH] = build_pcm_tone(440.0f, 120.0f, 0.15f, 1, 0.35f);
    g_sfx[EMP_SFX_BONK]   = build_pcm_tone(220.0f, 460.0f, 0.12f, 1, 0.30f);
    g_sfx[EMP_SFX_STAR]   = build_pcm_tone(523.0f, 1046.0f, 0.35f, 2, 0.35f);
    g_sfx[EMP_SFX_HURT]   = build_pcm_tone(310.0f, 100.0f, 0.25f, 1, 0.38f);
    g_sfx[EMP_SFX_WIN]    = build_pcm_tone(523.0f, 1318.0f, 0.45f, 2, 0.40f);
    build_chiptune_loop();

    WAVEFORMATEX wfx = {0};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = AUDIO_RATE;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = AUDIO_RATE * 2;

    if (waveOutOpen(&g_waveout, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
        g_audio_running = true;
        for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
            memset(&g_whdr[i], 0, sizeof(WAVEHDR));
            g_whdr[i].lpData = (LPSTR)g_wbuf[i];
            g_whdr[i].dwBufferLength = AUDIO_BUF_SAMPS * sizeof(int16_t);
            waveOutPrepareHeader(g_waveout, &g_whdr[i], sizeof(WAVEHDR));
            mix_audio_buffer(g_wbuf[i], AUDIO_BUF_SAMPS);
            waveOutWrite(g_waveout, &g_whdr[i], sizeof(WAVEHDR));
        }
        g_audio_thread = CreateThread(NULL, 0, audio_thread_proc, NULL, 0, NULL);
    }
}

void emp_audio_shutdown(void) {
    if (g_audio_running) {
        g_audio_running = false;
        if (g_audio_thread) {
            WaitForSingleObject(g_audio_thread, 1000);
            CloseHandle(g_audio_thread);
            g_audio_thread = NULL;
        }
    }
    if (g_waveout) {
        waveOutReset(g_waveout);
        for (int i = 0; i < AUDIO_NUM_BUFS; i++) {
            waveOutUnprepareHeader(g_waveout, &g_whdr[i], sizeof(WAVEHDR));
        }
        waveOutClose(g_waveout);
        g_waveout = NULL;
    }
    for (int i = 0; i < EMP_SFX_COUNT; i++) {
        free(g_sfx[i].samples);
        g_sfx[i].samples = NULL;
    }
    free(g_music_pcm);
    g_music_pcm = NULL;
    DeleteCriticalSection(&g_audio_cs);
}

void emp_play_sfx(EmpEngine *eng, EmpSfxId id) {
    if (!eng || eng->muted || !g_waveout) return;
    if (id < 0 || id >= EMP_SFX_COUNT || !g_sfx[id].samples) return;
    EnterCriticalSection(&g_audio_cs);
    for (int v = 0; v < MAX_SFX_VOICES; v++) {
        if (!g_voices[v].active) {
            g_voices[v].sfx_id = id;
            g_voices[v].pos = 0;
            g_voices[v].active = true;
            break;
        }
    }
    LeaveCriticalSection(&g_audio_cs);
}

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
                if (wParam == 'P' && !was_down)       g_eng->input.pause_pressed = true;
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
    eng->music_vol = 100;
    eng->sfx_vol = 100;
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
        eng->input.pause_pressed = false;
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
