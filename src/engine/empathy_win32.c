#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <wininet.h>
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

#define NUM_MUSIC_TRACKS 6
static SfxClip g_sfx[EMP_SFX_COUNT] = {0};
static SfxVoice g_voices[MAX_SFX_VOICES] = {0};
static int16_t *g_music_tracks[NUM_MUSIC_TRACKS] = {0};
static int g_music_track_len[NUM_MUSIC_TRACKS] = {0};
static int g_cur_track = 0;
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

static void build_chiptune_track(int idx, const float lead_hz[32], const float bass_hz[32], int steps_per_sec) {
    const int step_samps = AUDIO_RATE / steps_per_sec;
    g_music_track_len[idx] = step_samps * 32;
    g_music_tracks[idx] = (int16_t *)calloc((size_t)g_music_track_len[idx], sizeof(int16_t));
    if (!g_music_tracks[idx]) return;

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
                mix += sq * env * 2100.0f;
            }
            if (bf > 0.0f) {
                bp += (2.0 * M_PI * (double)bf) / (double)AUDIO_RATE;
                double cyc = fmod(bp / (2.0 * M_PI), 1.0);
                float tri = (float)(cyc < 0.5 ? (4.0 * cyc - 1.0) : (3.0 - 4.0 * cyc));
                mix += tri * (1.0f - t * 0.4f) * 2500.0f;
            }
            int v = (int)mix;
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            g_music_tracks[idx][st * step_samps + i] = (int16_t)v;
        }
    }
}

static void build_all_chiptune_tracks(void) {
    static const float l0[32] = { 523.25f,0,659.25f,783.99f, 659.25f,0,523.25f,587.33f, 659.25f,659.25f,0,523.25f, 587.33f,0,392.00f,0, 523.25f,0,659.25f,783.99f, 880.00f,0,783.99f,659.25f, 587.33f,659.25f,523.25f,0, 392.00f,440.00f,493.88f,0 };
    static const float b0[32] = { 130.81f,0,196.00f,0, 130.81f,0,196.00f,0, 146.83f,0,196.00f,0, 196.00f,0,146.83f,0, 130.81f,0,196.00f,0, 174.61f,0,130.81f,0, 196.00f,0,130.81f,0, 196.00f,0,146.83f,0 };
    static const float l1[32] = { 587.33f,0,659.25f,698.46f, 880.00f,0,698.46f,659.25f, 587.33f,0,523.25f,587.33f, 659.25f,0,440.00f,0, 587.33f,698.46f,880.00f,0, 987.77f,880.00f,698.46f,659.25f, 587.33f,523.25f,440.00f,0, 523.25f,587.33f,659.25f,0 };
    static const float b1[32] = { 146.83f,0,220.00f,0, 146.83f,0,220.00f,0, 130.81f,0,196.00f,0, 146.83f,0,220.00f,0, 146.83f,0,220.00f,0, 174.61f,0,130.81f,0, 146.83f,0,220.00f,0, 196.00f,0,146.83f,0 };
    static const float l2[32] = { 440.00f,523.25f,659.25f,0, 880.00f,783.99f,659.25f,0, 587.33f,659.25f,523.25f,0, 493.88f,440.00f,392.00f,0, 440.00f,523.25f,659.25f,783.99f, 880.00f,0,1046.50f,880.00f, 783.99f,659.25f,587.33f,523.25f, 493.88f,587.33f,659.25f,0 };
    static const float b2[32] = { 110.00f,110.00f,164.81f,0, 110.00f,110.00f,164.81f,0, 146.83f,146.83f,220.00f,0, 130.81f,0,196.00f,0, 110.00f,110.00f,164.81f,0, 174.61f,0,220.00f,0, 164.81f,0,146.83f,0, 130.81f,0,164.81f,0 };
    static const float l3[32] = { 329.63f,349.23f,440.00f,0, 493.88f,440.00f,349.23f,329.63f, 659.25f,0,587.33f,523.25f, 493.88f,440.00f,392.00f,0, 329.63f,440.00f,493.88f,659.25f, 698.46f,659.25f,587.33f,493.88f, 440.00f,392.00f,349.23f,329.63f, 293.66f,329.63f,392.00f,0 };
    static const float b3[32] = { 82.41f,0,164.81f,0, 82.41f,0,164.81f,0, 87.31f,0,174.61f,0, 98.00f,0,164.81f,0, 82.41f,0,164.81f,0, 110.00f,0,87.31f,0, 98.00f,0,87.31f,0, 82.41f,0,123.47f,0 };
    static const float l4[32] = { 440.00f,0,466.16f,440.00f, 523.25f,0,466.16f,440.00f, 587.33f,0,523.25f,466.16f, 440.00f,392.00f,349.23f,0, 659.25f,0,698.46f,659.25f, 587.33f,523.25f,466.16f,440.00f, 523.25f,587.33f,659.25f,698.46f, 880.00f,0,659.25f,0 };
    static const float b4[32] = { 110.00f,110.00f,220.00f,110.00f, 110.00f,110.00f,220.00f,110.00f, 116.54f,116.54f,233.08f,116.54f, 130.81f,130.81f,196.00f,130.81f, 110.00f,110.00f,220.00f,110.00f, 146.83f,146.83f,220.00f,146.83f, 164.81f,164.81f,246.94f,164.81f, 220.00f,0,164.81f,0 };
    static const float l5[32] = { 523.25f,659.25f,783.99f,1046.50f, 783.99f,659.25f,523.25f,783.99f, 587.33f,698.46f,880.00f,1174.66f, 880.00f,698.46f,587.33f,880.00f, 659.25f,783.99f,987.77f,1318.51f, 987.77f,783.99f,659.25f,987.77f, 1046.50f,987.77f,880.00f,783.99f, 659.25f,783.99f,1046.50f,0 };
    static const float b5[32] = { 130.81f,261.63f,196.00f,261.63f, 130.81f,261.63f,196.00f,261.63f, 146.83f,293.66f,220.00f,293.66f, 146.83f,293.66f,220.00f,293.66f, 164.81f,329.63f,246.94f,329.63f, 164.81f,329.63f,246.94f,329.63f, 196.00f,392.00f,261.63f,392.00f, 130.81f,261.63f,196.00f,0 };

    build_chiptune_track(0, l0, b0, 7);
    build_chiptune_track(1, l1, b1, 7);
    build_chiptune_track(2, l2, b2, 8);
    build_chiptune_track(3, l3, b3, 8);
    build_chiptune_track(4, l4, b4, 10);
    build_chiptune_track(5, l5, b5, 12);
}

void emp_set_music_track(int track_id) {
    if (track_id < 0 || track_id >= NUM_MUSIC_TRACKS) track_id = 0;
    if (g_cur_track != track_id) {
        EnterCriticalSection(&g_audio_cs);
        g_cur_track = track_id;
        g_music_pos = 0;
        LeaveCriticalSection(&g_audio_cs);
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
    int16_t *m_pcm = g_music_tracks[g_cur_track];
    int m_len = g_music_track_len[g_cur_track];
    for (int i = 0; i < count; i++) {
        int32_t acc = 0;
        if (m_pcm && m_len > 0 && mvol > 0) {
            acc += (m_pcm[g_music_pos] * mvol) / 100;
            g_music_pos = (g_music_pos + 1) % m_len;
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
    g_sfx[EMP_SFX_JUMP]    = build_pcm_tone(260.0f, 600.0f, 0.15f, 2, 0.35f);
    g_sfx[EMP_SFX_BOING]   = build_pcm_tone(210.0f, 820.0f, 0.24f, 0, 0.40f);
    g_sfx[EMP_SFX_LAND]    = build_pcm_tone(180.0f,  90.0f, 0.08f, 0, 0.22f);
    g_sfx[EMP_SFX_COIN]    = build_pcm_tone(987.0f, 1318.0f, 0.16f, 1, 0.25f);
    g_sfx[EMP_SFX_SQUISH]  = build_pcm_tone(440.0f, 120.0f, 0.15f, 1, 0.35f);
    g_sfx[EMP_SFX_BONK]    = build_pcm_tone(220.0f, 460.0f, 0.12f, 1, 0.30f);
    g_sfx[EMP_SFX_STAR]    = build_pcm_tone(523.0f, 1046.0f, 0.35f, 2, 0.35f);
    g_sfx[EMP_SFX_HURT]    = build_pcm_tone(310.0f, 100.0f, 0.25f, 1, 0.38f);
    g_sfx[EMP_SFX_WIN]     = build_pcm_tone(523.0f, 1318.0f, 0.45f, 2, 0.40f);
    g_sfx[EMP_SFX_SHOOT]   = build_pcm_tone(720.0f, 260.0f, 0.12f, 1, 0.30f);
    g_sfx[EMP_SFX_POWERUP] = build_pcm_tone(440.0f, 1175.0f, 0.32f, 2, 0.36f);
    build_all_chiptune_tracks();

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
    for (int i = 0; i < NUM_MUSIC_TRACKS; i++) {
        free(g_music_tracks[i]);
        g_music_tracks[i] = NULL;
        g_music_track_len[i] = 0;
    }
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

bool emp_set_clipboard(const char *text) {
    if (!text || !OpenClipboard(NULL)) return false;
    EmptyClipboard();
    size_t len = strlen(text) + 1;
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len);
    if (!hMem) { CloseClipboard(); return false; }
    memcpy(GlobalLock(hMem), text, len);
    GlobalUnlock(hMem);
    SetClipboardData(CF_TEXT, hMem);
    CloseClipboard();
    return true;
}

bool emp_get_clipboard(char *out, int max_len) {
    if (!out || max_len <= 1 || !OpenClipboard(NULL)) return false;
    HANDLE hData = GetClipboardData(CF_TEXT);
    if (!hData) { CloseClipboard(); return false; }
    const char *psz = (const char *)GlobalLock(hData);
    if (!psz) { CloseClipboard(); return false; }
    strncpy(out, psz, (size_t)(max_len - 1));
    out[max_len - 1] = '\0';
    GlobalUnlock(hData);
    CloseClipboard();
    return true;
}

bool emp_http_get(const char *url, char *out, int max_len) {
    if (!url || !out || max_len <= 1) return false;
    out[0] = '\0';
    HINTERNET hNet = InternetOpenA("HandsomeJellyBros/2.1", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hNet) return false;
    HINTERNET hUrl = InternetOpenUrlA(hNet, url, NULL, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (!hUrl) { InternetCloseHandle(hNet); return false; }
    DWORD total = 0, rd = 0;
    while (total < (DWORD)(max_len - 1) && InternetReadFile(hUrl, out + total, (DWORD)(max_len - 1) - total, &rd) && rd > 0) {
        total += rd;
    }
    out[total] = '\0';
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    return total > 0;
}

static bool g_wsa_inited = false;
static SOCKET g_net_sock = INVALID_SOCKET;
static struct sockaddr_in g_net_peer;
static bool g_net_has_peer = false;
static bool g_net_is_host = false;

static void ensure_wsa(void) {
    if (!g_wsa_inited) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) g_wsa_inited = true;
    }
}

static bool http_post_soap(const char *host, uint16_t port, const char *path, const char *action, const char *body, char *out, int max_len) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    DWORD tv = 2000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = inet_addr(host);
    if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) { closesocket(s); return false; }

    char req[2048];
    int blen = (int)strlen(body);
    int rlen = snprintf(req, sizeof(req),
        "POST %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
        "SOAPAction: \"%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
        path, host, (unsigned)port, action, blen, body);
    send(s, req, rlen, 0);
    int tot = 0, r = 0;
    while (tot < max_len - 1 && (r = recv(s, out + tot, max_len - 1 - tot, 0)) > 0) tot += r;
    out[tot] = '\0';
    closesocket(s);
    return tot > 0;
}

bool emp_upnp_forward(uint16_t port, char *out_ext_ip, int ip_len, char *out_status, int st_len) {
    ensure_wsa();
    if (out_ext_ip && ip_len > 0) snprintf(out_ext_ip, (size_t)ip_len, "UNKNOWN");

    /* Get local LAN IP */
    char local_ip[64] = "127.0.0.1";
    char hname[128] = {0};
    if (gethostname(hname, sizeof(hname)) == 0) {
        struct hostent *he = gethostbyname(hname);
        if (he && he->h_addr_list[0]) {
            struct in_addr addr;
            memcpy(&addr, he->h_addr_list[0], sizeof(addr));
            snprintf(local_ip, sizeof(local_ip), "%s", inet_ntoa(addr));
        }
    }

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        if (out_status) snprintf(out_status, (size_t)st_len, "UPNP SOCKET ERROR");
        return false;
    }
    DWORD tv = 1500;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));

    const char *msearch =
        "M-SEARCH * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\n"
        "MX: 2\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    struct sockaddr_in mcast = {0};
    mcast.sin_family = AF_INET;
    mcast.sin_port = htons(1900);
    mcast.sin_addr.s_addr = inet_addr("239.255.255.250");
    sendto(s, msearch, (int)strlen(msearch), 0, (struct sockaddr *)&mcast, sizeof(mcast));

    char resp[2048] = {0};
    int rn = recvfrom(s, resp, sizeof(resp) - 1, 0, NULL, NULL);
    closesocket(s);
    if (rn <= 0) {
        if (out_ext_ip) snprintf(out_ext_ip, (size_t)ip_len, "%s", local_ip);
        if (out_status) snprintf(out_status, (size_t)st_len, "NO UPNP ROUTER (LAN: %s)", local_ip);
        return false;
    }

    char loc[256] = {0};
    const char *lp = strstr(resp, "LOCATION:");
    if (!lp) lp = strstr(resp, "Location:");
    if (!lp) lp = strstr(resp, "location:");
    if (lp) {
        lp += 9;
        while (*lp == ' ') lp++;
        int i = 0;
        while (*lp && *lp != '\r' && *lp != '\n' && i < 250) loc[i++] = *lp++;
        loc[i] = '\0';
    }
    if (!loc[0]) {
        if (out_status) snprintf(out_status, (size_t)st_len, "UPNP LOCATION MISSING");
        return false;
    }

    /* Parse http://host:port/path */
    char gw_host[64] = {0}, gw_path[128] = "/";
    uint16_t gw_port = 80;
    if (strncmp(loc, "http://", 7) == 0) {
        const char *p = loc + 7;
        const char *colon = strchr(p, ':');
        const char *slash = strchr(p, '/');
        if (colon && (!slash || colon < slash)) {
            int hl = (int)(colon - p);
            if (hl > 0 && hl < 63) { memcpy(gw_host, p, (size_t)hl); gw_host[hl] = '\0'; }
            gw_port = (uint16_t)atoi(colon + 1);
        } else if (slash) {
            int hl = (int)(slash - p);
            if (hl > 0 && hl < 63) { memcpy(gw_host, p, (size_t)hl); gw_host[hl] = '\0'; }
        }
        if (slash) snprintf(gw_path, sizeof(gw_path), "%s", slash);
    }

    char xml[8192] = {0};
    if (!emp_http_get(loc, xml, sizeof(xml))) {
        if (out_status) snprintf(out_status, (size_t)st_len, "UPNP XML FETCH FAILED");
        return false;
    }

    char ctrl_path[192] = "/ipc";
    const char *svc = strstr(xml, "WANIPConnection");
    if (!svc) svc = strstr(xml, "WANPPPConnection");
    const char *svc_type = strstr(xml, "WANPPPConnection") ? "urn:schemas-upnp-org:service:WANPPPConnection:1" : "urn:schemas-upnp-org:service:WANIPConnection:1";
    if (svc) {
        const char *cu = strstr(svc, "<controlURL>");
        const char *ce = cu ? strstr(cu, "</controlURL>") : NULL;
        if (cu && ce) {
            cu += 12;
            int cl = (int)(ce - cu);
            if (cl > 0 && cl < 190) { memcpy(ctrl_path, cu, (size_t)cl); ctrl_path[cl] = '\0'; }
        }
    }

    char soap_body[1024], soap_resp[2048];
    snprintf(soap_body, sizeof(soap_body),
        "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
        "<u:AddPortMapping xmlns:u=\"%s\"><NewRemoteHost></NewRemoteHost>"
        "<NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>"
        "<NewInternalPort>%u</NewInternalPort><NewInternalClient>%s</NewInternalClient>"
        "<NewEnabled>1</NewEnabled><NewPortMappingDescription>HandsomeJellyBros</NewPortMappingDescription>"
        "<NewLeaseDuration>0</NewLeaseDuration></u:AddPortMapping></s:Body></s:Envelope>",
        svc_type, (unsigned)port, (unsigned)port, local_ip);
    char act[128];
    snprintf(act, sizeof(act), "%s#AddPortMapping", svc_type);
    bool mapped = http_post_soap(gw_host, gw_port, ctrl_path, act, soap_body, soap_resp, sizeof(soap_resp));

    /* Query external IP */
    snprintf(soap_body, sizeof(soap_body),
        "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
        "<u:GetExternalIPAddress xmlns:u=\"%s\"></u:GetExternalIPAddress></s:Body></s:Envelope>", svc_type);
    snprintf(act, sizeof(act), "%s#GetExternalIPAddress", svc_type);
    if (http_post_soap(gw_host, gw_port, ctrl_path, act, soap_body, soap_resp, sizeof(soap_resp))) {
        const char *ip1 = strstr(soap_resp, "<NewExternalIPAddress>");
        const char *ip2 = ip1 ? strstr(ip1, "</NewExternalIPAddress>") : NULL;
        if (ip1 && ip2) {
            ip1 += 22;
            int il = (int)(ip2 - ip1);
            if (il > 0 && il < ip_len) { memcpy(out_ext_ip, ip1, (size_t)il); out_ext_ip[il] = '\0'; }
        }
    }
    if (out_status) {
        snprintf(out_status, (size_t)st_len, mapped ? "UPNP PORT %u OPEN!" : "UPNP MAPPING REJECTED", (unsigned)port);
    }
    return mapped;
}

bool emp_net_host(uint16_t port) {
    emp_net_close();
    ensure_wsa();
    g_net_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_net_sock == INVALID_SOCKET) return false;
    u_long nb = 1;
    ioctlsocket(g_net_sock, FIONBIO, &nb);
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = INADDR_ANY;
    if (bind(g_net_sock, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        emp_net_close();
        return false;
    }
    g_net_is_host = true;
    g_net_has_peer = false;
    return true;
}

bool emp_net_join(const char *ip, uint16_t port) {
    if (!ip || !ip[0]) return false;
    emp_net_close();
    ensure_wsa();
    g_net_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_net_sock == INVALID_SOCKET) return false;
    u_long nb = 1;
    ioctlsocket(g_net_sock, FIONBIO, &nb);
    memset(&g_net_peer, 0, sizeof(g_net_peer));
    g_net_peer.sin_family = AF_INET;
    g_net_peer.sin_port = htons(port);
    g_net_peer.sin_addr.s_addr = inet_addr(ip);
    g_net_is_host = false;
    g_net_has_peer = true;
    return true;
}

void emp_net_close(void) {
    if (g_net_sock != INVALID_SOCKET) {
        closesocket(g_net_sock);
        g_net_sock = INVALID_SOCKET;
    }
    g_net_has_peer = false;
}

bool emp_net_send(const void *data, int len) {
    if (g_net_sock == INVALID_SOCKET || !g_net_has_peer || !data || len <= 0) return false;
    return sendto(g_net_sock, (const char *)data, len, 0, (struct sockaddr *)&g_net_peer, sizeof(g_net_peer)) > 0;
}

int emp_net_recv(void *data, int max_len) {
    if (g_net_sock == INVALID_SOCKET || !data || max_len <= 0) return 0;
    struct sockaddr_in from = {0};
    int flen = sizeof(from);
    int r = recvfrom(g_net_sock, (char *)data, max_len, 0, (struct sockaddr *)&from, &flen);
    if (r > 0 && g_net_is_host) {
        g_net_peer = from;
        g_net_has_peer = true;
    }
    return (r > 0) ? r : 0;
}

bool emp_net_active(void) {
    return g_net_sock != INVALID_SOCKET;
}

int emp_list_mods(const EmpEngine *eng, char names[8][64]) {
    char pat[600];
    snprintf(pat, sizeof(pat), "%s\\mods\\*", eng->base_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int count = 0;
    do {
        if (fd.cFileName[0] == '.') continue;
        if (count < 8) {
            snprintf(names[count], 64, "%.63s", fd.cFileName);
            count++;
        }
    } while (FindNextFileA(h, &fd) && count < 8);
    FindClose(h);
    return count;
}

static LRESULT CALLBACK emp_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            if (g_eng) g_eng->running = false;
            PostQuitMessage(0);
            return 0;
        case WM_MOUSEMOVE:
            if (g_eng) {
                g_eng->input.mouse_x = (int)(short)LOWORD(lParam);
                g_eng->input.mouse_y = (int)(short)HIWORD(lParam);
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (g_eng) {
                g_eng->input.mouse_x = (int)(short)LOWORD(lParam);
                g_eng->input.mouse_y = (int)(short)HIWORD(lParam);
                g_eng->input.mouse_left = true;
                g_eng->input.mouse_left_pressed = true;
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_eng) g_eng->input.mouse_left = false;
            return 0;
        case WM_RBUTTONDOWN:
            if (g_eng) {
                g_eng->input.mouse_x = (int)(short)LOWORD(lParam);
                g_eng->input.mouse_y = (int)(short)HIWORD(lParam);
                g_eng->input.mouse_right = true;
            }
            return 0;
        case WM_RBUTTONUP:
            if (g_eng) g_eng->input.mouse_right = false;
            return 0;
        case WM_KEYDOWN:
            if (g_eng) {
                bool was_down = (lParam & (1 << 30)) != 0;
                if (!was_down) g_eng->input.last_vk_pressed = (int)wParam;
                if (wParam == VK_LEFT || wParam == 'A' || (g_eng->key_left && wParam == (WPARAM)g_eng->key_left)) {
                    if (!was_down) g_eng->input.left_pressed = true;
                    g_eng->input.left = true;
                }
                if (wParam == VK_RIGHT || wParam == 'D' || (g_eng->key_right && wParam == (WPARAM)g_eng->key_right)) {
                    if (!was_down) g_eng->input.right_pressed = true;
                    g_eng->input.right = true;
                }
                if (wParam == VK_SPACE || wParam == VK_UP || wParam == 'W' || (g_eng->key_jump && wParam == (WPARAM)g_eng->key_jump)) {
                    if (!was_down) g_eng->input.jump_pressed = true;
                    g_eng->input.jump = true;
                }
                if (wParam == VK_DOWN || wParam == 'S' || (g_eng->key_down && wParam == (WPARAM)g_eng->key_down)) {
                    if (!was_down) g_eng->input.down_pressed = true;
                    g_eng->input.down = true;
                }
                if ((wParam == 'F' || wParam == VK_LSHIFT || (g_eng->key_shoot && wParam == (WPARAM)g_eng->key_shoot)) && !was_down) g_eng->input.shoot_pressed = true;
                if (wParam == 'J') g_eng->input.p2_left = true;
                if (wParam == 'L') g_eng->input.p2_right = true;
                if (wParam == 'I') {
                    if (!was_down) g_eng->input.p2_jump_pressed = true;
                    g_eng->input.p2_jump = true;
                }
                if (wParam == VK_RSHIFT && !was_down) g_eng->input.p2_shoot_pressed = true;
                if (wParam == VK_TAB && !was_down)    g_eng->input.tab_pressed = true;
                if (wParam == VK_UP && !was_down)     g_eng->input.up_pressed = true;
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
                if (wParam == VK_LEFT || wParam == 'A' || (g_eng->key_left && wParam == (WPARAM)g_eng->key_left))  g_eng->input.left = false;
                if (wParam == VK_RIGHT || wParam == 'D' || (g_eng->key_right && wParam == (WPARAM)g_eng->key_right)) g_eng->input.right = false;
                if (wParam == VK_SPACE || wParam == VK_UP || wParam == 'W' || (g_eng->key_jump && wParam == (WPARAM)g_eng->key_jump)) g_eng->input.jump = false;
                if (wParam == VK_DOWN || wParam == 'S' || (g_eng->key_down && wParam == (WPARAM)g_eng->key_down))  g_eng->input.down = false;
                if (wParam == 'J') g_eng->input.p2_left = false;
                if (wParam == 'L') g_eng->input.p2_right = false;
                if (wParam == 'I') g_eng->input.p2_jump = false;
            }
            return 0;
        case WM_KILLFOCUS:
            if (g_eng) {
                g_eng->input.left = false;
                g_eng->input.right = false;
                g_eng->input.jump = false;
                g_eng->input.down = false;
                g_eng->input.p2_left = false;
                g_eng->input.p2_right = false;
                g_eng->input.p2_jump = false;
                g_eng->input.mouse_left = false;
                g_eng->input.mouse_right = false;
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
    eng->key_left = VK_LEFT;
    eng->key_right = VK_RIGHT;
    eng->key_jump = VK_SPACE;
    eng->key_shoot = 'F';
    eng->key_down = VK_DOWN;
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
    DWORD prev_pad1_btns = 0, prev_pad2_btns = 0;
    while (eng->running) {
        eng->input.left_pressed = false;
        eng->input.right_pressed = false;
        eng->input.up_pressed = false;
        eng->input.down_pressed = false;
        eng->input.jump_pressed = false;
        eng->input.shoot_pressed = false;
        eng->input.p2_jump_pressed = false;
        eng->input.p2_shoot_pressed = false;
        eng->input.tab_pressed = false;
        eng->input.enter_pressed = false;
        eng->input.restart_pressed = false;
        eng->input.mute_pressed = false;
        eng->input.golden_pressed = false;
        eng->input.boss_rush_pressed = false;
        eng->input.backspace_pressed = false;
        eng->input.pause_pressed = false;
        eng->input.escape_pressed = false;
        eng->input.mouse_left_pressed = false;
        eng->input.last_vk_pressed = 0;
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

        /* Poll WinMM Gamepads (Controller 1 -> P1, Controller 2 -> P2) */
        JOYINFOEX ji1 = {0};
        ji1.dwSize = sizeof(JOYINFOEX);
        ji1.dwFlags = JOY_RETURNALL;
        if (joyGetPosEx(JOYSTICKID1, &ji1) == JOYERR_NOERROR) {
            if (ji1.dwXpos < 20000) eng->input.left = true;
            else if (ji1.dwXpos > 45000) eng->input.right = true;
            bool j1 = (ji1.dwButtons & JOY_BUTTON1) != 0;
            bool s1 = (ji1.dwButtons & JOY_BUTTON2) != 0;
            if (j1) {
                if (!(prev_pad1_btns & JOY_BUTTON1)) eng->input.jump_pressed = true;
                eng->input.jump = true;
            }
            if (s1 && !(prev_pad1_btns & JOY_BUTTON2)) eng->input.shoot_pressed = true;
            if ((ji1.dwButtons & JOY_BUTTON8) && !(prev_pad1_btns & JOY_BUTTON8)) eng->input.pause_pressed = true;
            prev_pad1_btns = ji1.dwButtons;
        }
        JOYINFOEX ji2 = {0};
        ji2.dwSize = sizeof(JOYINFOEX);
        ji2.dwFlags = JOY_RETURNALL;
        if (joyGetPosEx(JOYSTICKID2, &ji2) == JOYERR_NOERROR) {
            if (ji2.dwXpos < 20000) eng->input.p2_left = true;
            else if (ji2.dwXpos > 45000) eng->input.p2_right = true;
            bool j2 = (ji2.dwButtons & JOY_BUTTON1) != 0;
            bool s2 = (ji2.dwButtons & JOY_BUTTON2) != 0;
            if (j2) {
                if (!(prev_pad2_btns & JOY_BUTTON1)) eng->input.p2_jump_pressed = true;
                eng->input.p2_jump = true;
            }
            if (s2 && !(prev_pad2_btns & JOY_BUTTON2)) eng->input.p2_shoot_pressed = true;
            prev_pad2_btns = ji2.dwButtons;
        }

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
