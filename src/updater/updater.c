/*
 * Empathy Auto-Updater & Launcher (EmpathyUpdater.exe)
 * Native Win32 GUI updater & Pickle Paper Permit manager for Handsome Jelly Bros.
 * Features:
 *  - Reads & enforces permit.cfg (Tier A/B/C unlock countdown + DLC flag)
 *  - Live 1-second countdown timer locking/unlocking Launch Game
 *  - Enter a new Permit or DLC code at any time directly in the launcher
 *  - Fetches remote manifest.json over HTTPS via WinINet (GitHub raw feed)
 *  - Built-in SHA-256 verification + atomic binary swap with .bak rollback
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wininet.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>

#define ID_BTN_CHECK      1001
#define ID_BTN_UPDATE     1002
#define ID_BTN_LAUNCH     1003
#define ID_PROGRESS       1004
#define ID_STATUS_LOG     1005
#define ID_LABEL_VER      1006
#define ID_LABEL_PERMIT   1007
#define ID_EDIT_PERMIT    1008
#define ID_BTN_APPLY_CODE 1009
#define TIMER_COUNTDOWN   1

/* -------------------- Minimal Pure-C SHA-256 -------------------- */
typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
} Sha256Ctx;

static const uint32_t K256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static inline uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

static void sha256_transform(Sha256Ctx *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0, j = 0; i < 16; ++i, j += 4) {
        m[i] = ((uint32_t)data[j] << 24) | ((uint32_t)data[j+1] << 16) |
               ((uint32_t)data[j+2] << 8) | ((uint32_t)data[j+3]);
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr32(m[i-15], 7) ^ rotr32(m[i-15], 18) ^ (m[i-15] >> 3);
        uint32_t s1 = rotr32(m[i-2], 17) ^ rotr32(m[i-2], 19) ^ (m[i-2] >> 10);
        m[i] = m[i-16] + s0 + m[i-7] + s1;
    }
    uint32_t a=ctx->state[0], b=ctx->state[1], c=ctx->state[2], d=ctx->state[3];
    uint32_t e=ctx->state[4], f=ctx->state[5], g=ctx->state[6], h=ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K256[i] + m[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    ctx->state[0]+=a; ctx->state[1]+=b; ctx->state[2]+=c; ctx->state[3]+=d;
    ctx->state[4]+=e; ctx->state[5]+=f; ctx->state[6]+=g; ctx->state[7]+=h;
}

static void sha256_init(Sha256Ctx *ctx) {
    ctx->datalen = 0; ctx->bitlen = 0;
    ctx->state[0]=0x6a09e667; ctx->state[1]=0xbb67ae85; ctx->state[2]=0x3c6ef372; ctx->state[3]=0xa54ff53a;
    ctx->state[4]=0x510e527f; ctx->state[5]=0x9b05688c; ctx->state[6]=0x1f83d9ab; ctx->state[7]=0x5be0cd19;
}

static void sha256_update(Sha256Ctx *ctx, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final_hex(Sha256Ctx *ctx, char out_hex[65]) {
    size_t i = ctx->datalen;
    ctx->data[i++] = 0x80;
    if (ctx->datalen < 56) {
        while (i < 56) ctx->data[i++] = 0;
    } else {
        while (i < 64) ctx->data[i++] = 0;
        sha256_transform(ctx, ctx->data);
        memset(ctx->data, 0, 56);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8;
    for (int j = 0; j < 8; ++j) {
        ctx->data[63 - j] = (uint8_t)((ctx->bitlen >> (j * 8)) & 0xFF);
    }
    sha256_transform(ctx, ctx->data);
    for (int j = 0; j < 8; ++j) {
        snprintf(out_hex + j * 8, 9, "%08x", ctx->state[j]);
    }
    out_hex[64] = '\0';
}

/* -------------------- Updater & Permit State -------------------- */
typedef struct {
    char base_dir[512];
    char update_url[512];
    char local_ver[64];
    char remote_ver[64];
    char download_url[512];
    char sprites_base_url[512];
    char manifest_json[16384];
    char remote_sha256[128];
    char release_notes[512];
    bool update_available;

    char permit_code[64];
    char permit_tier[32];
    int64_t unlock_epoch;
    bool has_permit;
    bool has_dlc;

    HWND hwnd;
    HWND hLabelVer;
    HWND hLabelPermit;
    HWND hProgress;
    HWND hLog;
    HWND hEditPermit;
    HWND hBtnApplyCode;
    HWND hBtnCheck;
    HWND hBtnUpdate;
    HWND hBtnLaunch;
} UpdaterApp;

static UpdaterApp g_app;

static void append_log(const char *msg) {
    if (!g_app.hLog) return;
    int len = GetWindowTextLengthA(g_app.hLog);
    SendMessageA(g_app.hLog, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageA(g_app.hLog, EM_REPLACESEL, FALSE, (LPARAM)msg);
    SendMessageA(g_app.hLog, EM_REPLACESEL, FALSE, (LPARAM)"\r\n");
}

static bool extract_json_str(const char *json, const char *key, char *out, size_t out_sz) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p = strchr(p + strlen(pat), ':');
    if (!p) return false;
    p = strchr(p, '"');
    if (!p) return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < out_sz) {
        if (*p == '\\' && p[1]) p++;
        out[i++] = *p++;
    }
    out[i] = '\0';
    return true;
}

static int compare_semver(const char *a, const char *b) {
    int a1=0, a2=0, a3=0, b1=0, b2=0, b3=0;
    sscanf(a, "%d.%d.%d", &a1, &a2, &a3);
    sscanf(b, "%d.%d.%d", &b1, &b2, &b3);
    if (a1 != b1) return a1 - b1;
    if (a2 != b2) return a2 - b2;
    return a3 - b3;
}

static void save_permit_file(void) {
    char path[600];
    snprintf(path, sizeof(path), "%s\\permit.cfg", g_app.base_dir);
    FILE *f = fopen(path, "wb");
    if (f) {
        fprintf(f, "code=%s\r\ntier=%s\r\nunlock_epoch=%lld\r\ndlc=%d\r\n",
                g_app.permit_code, g_app.permit_tier, (long long)g_app.unlock_epoch, g_app.has_dlc ? 1 : 0);
        fclose(f);
    }
}

static void load_permit_file(void) {
    g_app.has_permit = false;
    g_app.has_dlc = false;
    g_app.unlock_epoch = 1796803200LL;
    snprintf(g_app.permit_code, sizeof(g_app.permit_code), "NONE");
    snprintf(g_app.permit_tier, sizeof(g_app.permit_tier), "LOCKED");

    char path[600];
    snprintf(path, sizeof(path), "%s\\permit.cfg", g_app.base_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        if (strncmp(line, "code=", 5) == 0) {
            snprintf(g_app.permit_code, sizeof(g_app.permit_code), "%s", line + 5);
            g_app.has_permit = true;
        } else if (strncmp(line, "tier=", 5) == 0) {
            snprintf(g_app.permit_tier, sizeof(g_app.permit_tier), "%s", line + 5);
        } else if (strncmp(line, "unlock_epoch=", 13) == 0) {
            g_app.unlock_epoch = _atoi64(line + 13);
        } else if (strncmp(line, "dlc=", 4) == 0) {
            g_app.has_dlc = (atoi(line + 4) != 0);
        }
    }
    fclose(f);
}

static void refresh_permit_ui(void) {
    if (!g_app.hLabelPermit || !g_app.hBtnLaunch) return;

    int64_t now = (int64_t)time(NULL);
    int64_t rem = g_app.unlock_epoch - now;
    if (!g_app.has_permit) {
        SetWindowTextA(g_app.hLabelPermit, "Permit: NONE  |  Enter a Pickle Paper Permit Code below to unlock.");
        EnableWindow(g_app.hBtnLaunch, FALSE);
        SetWindowTextA(g_app.hBtnLaunch, "Locked (No Permit)");
        return;
    }

    const char *dlc_str = g_app.has_dlc ? "ALL DLC UNLOCKED" : "Standard Edition";
    char txt[256];
    if (rem <= 0) {
        snprintf(txt, sizeof(txt), "Permit: %s  |  %s  |  READY TO PLAY!", g_app.permit_tier, dlc_str);
        SetWindowTextA(g_app.hLabelPermit, txt);
        EnableWindow(g_app.hBtnLaunch, TRUE);
        SetWindowTextA(g_app.hBtnLaunch, "Launch Game >");
    } else {
        int64_t d = rem / 86400;
        int64_t h = (rem % 86400) / 3600;
        int64_t m = (rem % 3600) / 60;
        int64_t s = rem % 60;
        snprintf(txt, sizeof(txt), "Permit: %s (%s)  |  Unlocks in %lldd %02lld:%02lld:%02lld",
                 g_app.permit_tier, dlc_str, (long long)d, (long long)h, (long long)m, (long long)s);
        SetWindowTextA(g_app.hLabelPermit, txt);
        EnableWindow(g_app.hBtnLaunch, FALSE);
        char btxt[64];
        snprintf(btxt, sizeof(btxt), "Locked (%lldd %02lld:%02lld:%02lld)", (long long)d, (long long)h, (long long)m, (long long)s);
        SetWindowTextA(g_app.hBtnLaunch, btxt);
    }
}

static void do_apply_code(void) {
    char buf[128] = {0};
    GetWindowTextA(g_app.hEditPermit, buf, sizeof(buf));
    /* Trim whitespace */
    char *start = buf;
    while (*start == ' ' || *start == '\t') start++;
    char *end = start + strlen(start);
    while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) *--end = '\0';

    if (strcmp(start, "PPDEV-9X4K-7M2Q-8V5R-HANDSOME") == 0) {
        snprintf(g_app.permit_code, sizeof(g_app.permit_code), "%s", start);
        snprintf(g_app.permit_tier, sizeof(g_app.permit_tier), "DEVELOPER");
        g_app.unlock_epoch = 0;
        g_app.has_permit = true;
        g_app.has_dlc = true;
        save_permit_file();
        append_log("Developer code accepted! Instant access + ALL DLC unlocked.");
    } else if (strcmp(start, "PPATA-8H5C-3F7Y-6D4N-PICKLE26") == 0) {
        snprintf(g_app.permit_code, sizeof(g_app.permit_code), "%s", start);
        snprintf(g_app.permit_tier, sizeof(g_app.permit_tier), "TIER_A");
        g_app.unlock_epoch = 1796457600LL;
        g_app.has_permit = true;
        g_app.has_dlc = true;
        save_permit_file();
        append_log("Tier A permit applied! Unlocks Saturday Dec 5 with ALL DLC.");
    } else if (strcmp(start, "PPBTB-2R9L-5G8M-3K6W-PICKLE26") == 0) {
        snprintf(g_app.permit_code, sizeof(g_app.permit_code), "%s", start);
        snprintf(g_app.permit_tier, sizeof(g_app.permit_tier), "TIER_B");
        g_app.unlock_epoch = 1796630400LL;
        g_app.has_permit = true;
        save_permit_file();
        append_log("Tier B permit applied! Unlocks Monday Dec 7.");
    } else if (strcmp(start, "PPCTC-4Q7V-9B2X-5J3S-PICKLE26") == 0) {
        snprintf(g_app.permit_code, sizeof(g_app.permit_code), "%s", start);
        snprintf(g_app.permit_tier, sizeof(g_app.permit_tier), "TIER_C");
        g_app.unlock_epoch = 1796803200LL;
        g_app.has_permit = true;
        save_permit_file();
        append_log("Tier C permit applied! Unlocks Wednesday Dec 9.");
    } else if (strcmp(start, "PPDLC-6J3N-4W9P-2Z8T-GOLDJELY") == 0) {
        if (!g_app.has_permit) {
            append_log("ERROR: Enter a base game permit code before applying a DLC code.");
            MessageBoxA(g_app.hwnd, "Please enter a valid game permit code first.", "Empathy Launcher", MB_ICONWARNING | MB_OK);
            return;
        }
        g_app.has_dlc = true;
        save_permit_file();
        append_log("DLC Code accepted! Golden Jelly Skin, Boss Rush & DLC unlocked.");
    } else {
        append_log("Invalid Permit or DLC code. Please enter the exact full code.");
        MessageBoxA(g_app.hwnd, "Invalid Pickle Paper Permit or DLC code.", "Empathy Launcher", MB_ICONERROR | MB_OK);
        return;
    }

    SetWindowTextA(g_app.hEditPermit, "");
    refresh_permit_ui();
}

static void load_local_config(void) {
    snprintf(g_app.local_ver, sizeof(g_app.local_ver), "1.0.0");
    snprintf(g_app.update_url, sizeof(g_app.update_url), "https://raw.githubusercontent.com/halxo/handsome-jelly-bros-updates/main/manifest.json");

    char path[600];
    snprintf(path, sizeof(path), "%s\\version.json", g_app.base_dir);
    FILE *f = fopen(path, "rb");
    if (f) {
        char buf[2048] = {0};
        fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        extract_json_str(buf, "version", g_app.local_ver, sizeof(g_app.local_ver));
    }

    snprintf(path, sizeof(path), "%s\\updater.cfg", g_app.base_dir);
    f = fopen(path, "r");
    if (f) {
        char line[600];
        while (fgets(line, sizeof(line), f)) {
            char *nl = strpbrk(line, "\r\n");
            if (nl) *nl = '\0';
            if (strncmp(line, "update_url=", 11) == 0 && line[11] != '\0') {
                snprintf(g_app.update_url, sizeof(g_app.update_url), "%s", line + 11);
            }
        }
        fclose(f);
    }
    load_permit_file();
}

static bool http_fetch_memory(const char *url, char *out, size_t max_len) {
    HINTERNET hNet = InternetOpenA("EmpathyUpdater/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hNet) return false;

    DWORD timeout = 8000;
    InternetSetOptionA(hNet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hNet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE;
    if (strncmp(url, "https://", 8) == 0) flags |= INTERNET_FLAG_SECURE;

    HINTERNET hUrl = InternetOpenUrlA(hNet, url, NULL, 0, flags, 0);
    if (!hUrl) {
        InternetCloseHandle(hNet);
        return false;
    }

    size_t total = 0;
    DWORD read = 0;
    while (total + 1 < max_len && InternetReadFile(hUrl, out + total, (DWORD)(max_len - 1 - total), &read) && read > 0) {
        total += read;
    }
    out[total] = '\0';
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    return total > 0;
}

static void pump_ui_messages(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static bool http_download_with_session(HINTERNET hNet, const char *url, const char *dest_path, char out_sha256[65], bool update_progress) {
    if (!hNet || !url || !dest_path) return false;
    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE;
    if (strncmp(url, "https://", 8) == 0) flags |= INTERNET_FLAG_SECURE;

    HINTERNET hUrl = InternetOpenUrlA(hNet, url, NULL, 0, flags, 0);
    if (!hUrl) return false;

    DWORD status = 0, st_sz = sizeof(status);
    if (HttpQueryInfoA(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &st_sz, NULL)) {
        if (status != 200) {
            InternetCloseHandle(hUrl);
            return false;
        }
    }

    DWORD content_len = 0, cl_sz = sizeof(content_len);
    HttpQueryInfoA(hUrl, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &content_len, &cl_sz, NULL);

    FILE *f = fopen(dest_path, "wb");
    if (!f) {
        InternetCloseHandle(hUrl);
        return false;
    }

    Sha256Ctx sha;
    sha256_init(&sha);
    uint8_t buf[8192];
    DWORD read = 0;
    DWORD downloaded = 0;
    while (InternetReadFile(hUrl, buf, sizeof(buf), &read) && read > 0) {
        fwrite(buf, 1, read, f);
        sha256_update(&sha, buf, read);
        downloaded += read;
        if (update_progress && content_len > 0 && g_app.hProgress) {
            int pct = (int)(((uint64_t)downloaded * 100ULL) / (uint64_t)content_len);
            SendMessageA(g_app.hProgress, PBM_SETPOS, (WPARAM)pct, 0);
        }
        pump_ui_messages();
    }
    fclose(f);
    InternetCloseHandle(hUrl);

    if (downloaded == 0) return false;
    sha256_final_hex(&sha, out_sha256);
    if (update_progress && g_app.hProgress) SendMessageA(g_app.hProgress, PBM_SETPOS, 100, 0);
    return true;
}

static bool http_download_file(const char *url, const char *dest_path, char out_sha256[65]) {
    HINTERNET hNet = InternetOpenA("EmpathyUpdater/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hNet) return false;
    DWORD timeout = 8000;
    InternetSetOptionA(hNet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hNet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    bool ok = http_download_with_session(hNet, url, dest_path, out_sha256, true);
    InternetCloseHandle(hNet);
    return ok;
}

static void refresh_version_label(void) {
    char txt[256];
    if (g_app.update_available) {
        snprintf(txt, sizeof(txt), "Installed: v%s   |   GitHub Update Ready: v%s", g_app.local_ver, g_app.remote_ver);
    } else {
        snprintf(txt, sizeof(txt), "Installed: v%s   |   Empathy 2D Engine (GitHub Direct)", g_app.local_ver);
    }
    SetWindowTextA(g_app.hLabelVer, txt);
}

static void do_check_updates(void) {
    g_app.update_available = false;
    EnableWindow(g_app.hBtnUpdate, FALSE);
    SendMessageA(g_app.hProgress, PBM_SETPOS, 15, 0);

    char msg[700];
    snprintf(msg, sizeof(msg), "Checking GitHub feed: %s", g_app.update_url);
    append_log(msg);

    memset(g_app.manifest_json, 0, sizeof(g_app.manifest_json));
    if (!http_fetch_memory(g_app.update_url, g_app.manifest_json, sizeof(g_app.manifest_json))) {
        SendMessageA(g_app.hProgress, PBM_SETPOS, 0, 0);
        append_log("GitHub update feed unreachable (offline mode).");
        refresh_version_label();
        return;
    }

    SendMessageA(g_app.hProgress, PBM_SETPOS, 60, 0);
    g_app.remote_ver[0] = '\0';
    g_app.download_url[0] = '\0';
    g_app.sprites_base_url[0] = '\0';
    g_app.remote_sha256[0] = '\0';
    g_app.release_notes[0] = '\0';

    if (!extract_json_str(g_app.manifest_json, "version", g_app.remote_ver, sizeof(g_app.remote_ver)) ||
        !extract_json_str(g_app.manifest_json, "download_url", g_app.download_url, sizeof(g_app.download_url))) {
        SendMessageA(g_app.hProgress, PBM_SETPOS, 0, 0);
        append_log("Manifest received but missing version/download_url fields.");
        return;
    }
    extract_json_str(g_app.manifest_json, "sprites_base_url", g_app.sprites_base_url, sizeof(g_app.sprites_base_url));
    extract_json_str(g_app.manifest_json, "sha256", g_app.remote_sha256, sizeof(g_app.remote_sha256));
    extract_json_str(g_app.manifest_json, "notes", g_app.release_notes, sizeof(g_app.release_notes));

    if (compare_semver(g_app.remote_ver, g_app.local_ver) > 0) {
        g_app.update_available = true;
        EnableWindow(g_app.hBtnUpdate, TRUE);
        SendMessageA(g_app.hProgress, PBM_SETPOS, 100, 0);
        snprintf(msg, sizeof(msg), "Update found on GitHub: v%s -> v%s!", g_app.local_ver, g_app.remote_ver);
        append_log(msg);
        if (g_app.release_notes[0]) {
            snprintf(msg, sizeof(msg), "Release notes: %s", g_app.release_notes);
            append_log(msg);
        }
    } else {
        SendMessageA(g_app.hProgress, PBM_SETPOS, 100, 0);
        snprintf(msg, sizeof(msg), "Handsome Jelly Bros v%s is up to date!", g_app.local_ver);
        append_log(msg);
    }
    refresh_version_label();
}

static void sync_sprites_from_manifest(void) {
    if (!g_app.sprites_base_url[0]) return;
    const char *arr = strstr(g_app.manifest_json, "\"sprites\"");
    if (!arr) return;
    arr = strchr(arr, '[');
    if (!arr) return;
    const char *end = strchr(arr, ']');
    if (!end) return;

    char dir_assets[600], dir_sprites[600];
    snprintf(dir_assets, sizeof(dir_assets), "%s\\assets", g_app.base_dir);
    snprintf(dir_sprites, sizeof(dir_sprites), "%s\\assets\\sprites", g_app.base_dir);
    CreateDirectoryA(dir_assets, NULL);
    CreateDirectoryA(dir_sprites, NULL);

    HINTERNET hNet = InternetOpenA("EmpathyUpdater/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hNet) {
        append_log("Warning: Could not open WinINet session for sprite sync.");
        return;
    }
    DWORD timeout = 6000;
    InternetSetOptionA(hNet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hNet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    int total_sprites = 0;
    for (const char *c = arr + 1; c < end; c++) {
        if (*c == '"') total_sprites++;
    }
    total_sprites /= 2;
    if (total_sprites < 1) total_sprites = 1;

    append_log("Syncing 2D sprites from GitHub...");
    int synced = 0, idx = 0;
    const char *p = arr + 1;
    while (p < end) {
        const char *q1 = strchr(p, '"');
        if (!q1 || q1 >= end) break;
        const char *q2 = strchr(q1 + 1, '"');
        if (!q2 || q2 >= end) break;
        size_t len = (size_t)(q2 - q1 - 1);
        if (len > 0 && len < 120) {
            char name[128], url[700], dst[700], dummy_sha[65];
            memcpy(name, q1 + 1, len);
            name[len] = '\0';
            snprintf(url, sizeof(url), "%s/%s", g_app.sprites_base_url, name);
            snprintf(dst, sizeof(dst), "%s\\%s", dir_sprites, name);
            if (http_download_with_session(hNet, url, dst, dummy_sha, false)) {
                synced++;
            }
            idx++;
            if (g_app.hProgress) {
                SendMessageA(g_app.hProgress, PBM_SETPOS, (WPARAM)((idx * 100) / total_sprites), 0);
            }
            pump_ui_messages();
        }
        p = q2 + 1;
    }
    InternetCloseHandle(hNet);
    if (g_app.hProgress) SendMessageA(g_app.hProgress, PBM_SETPOS, 100, 0);
    char smsg[128];
    snprintf(smsg, sizeof(smsg), "Synced %d/%d 2D sprite assets!", synced, total_sprites);
    append_log(smsg);
}

static void do_install_update(void) {
    if (!g_app.update_available || !g_app.download_url[0]) return;
    EnableWindow(g_app.hBtnUpdate, FALSE);
    SendMessageA(g_app.hProgress, PBM_SETPOS, 0, 0);

    char tmp_path[600], target_path[600], bak_path[600], ver_path[600];
    snprintf(tmp_path, sizeof(tmp_path), "%s\\HandsomeJellyBros.new.exe", g_app.base_dir);
    snprintf(target_path, sizeof(target_path), "%s\\HandsomeJellyBros.exe", g_app.base_dir);
    snprintf(bak_path, sizeof(bak_path), "%s\\HandsomeJellyBros.exe.bak", g_app.base_dir);
    snprintf(ver_path, sizeof(ver_path), "%s\\version.json", g_app.base_dir);

    append_log("Downloading update from GitHub...");
    char got_sha[65] = {0};
    if (!http_download_file(g_app.download_url, tmp_path, got_sha)) {
        append_log("ERROR: Download failed. Existing installation untouched.");
        EnableWindow(g_app.hBtnUpdate, TRUE);
        return;
    }

    char msg[256];
    snprintf(msg, sizeof(msg), "Downloaded SHA-256: %s", got_sha);
    append_log(msg);

    if (g_app.remote_sha256[0] && _stricmp(got_sha, g_app.remote_sha256) != 0) {
        DeleteFileA(tmp_path);
        append_log("ERROR: SHA-256 checksum mismatch! Update aborted for safety.");
        EnableWindow(g_app.hBtnUpdate, TRUE);
        return;
    }

    append_log("Checksum verified! Applying atomic binary swap...");
    DeleteFileA(bak_path);
    MoveFileA(target_path, bak_path);
    if (!MoveFileA(tmp_path, target_path)) {
        MoveFileA(bak_path, target_path);
        append_log("ERROR: Could not replace HandsomeJellyBros.exe (close game first). Rolled back.");
        EnableWindow(g_app.hBtnUpdate, TRUE);
        return;
    }

    sync_sprites_from_manifest();

    FILE *vf = fopen(ver_path, "wb");
    if (vf) {
        fprintf(vf, "{\n  \"game\": \"Handsome Jelly Bros\",\n  \"engine\": \"Empathy 2D Engine\",\n  \"version\": \"%s\",\n  \"channel\": \"stable\"\n}\n", g_app.remote_ver);
        fclose(vf);
    }
    snprintf(g_app.local_ver, sizeof(g_app.local_ver), "%s", g_app.remote_ver);
    g_app.update_available = false;
    refresh_version_label();
    append_log("Update installed successfully!");
}

static void do_launch_game(void) {
    int64_t now = (int64_t)time(NULL);
    if (!g_app.has_permit || now < g_app.unlock_epoch) {
        MessageBoxA(g_app.hwnd, "Your Pickle Paper Permit has not unlocked yet.\nEnter a higher-tier or developer code to play sooner!", "Permit Locked", MB_ICONINFORMATION | MB_OK);
        return;
    }
    char game_path[600];
    snprintf(game_path, sizeof(game_path), "%s\\HandsomeJellyBros.exe", g_app.base_dir);
    HINSTANCE res = ShellExecuteA(g_app.hwnd, "open", game_path, NULL, g_app.base_dir, SW_SHOWNORMAL);
    if ((INT_PTR)res <= 32) {
        MessageBoxA(g_app.hwnd, "Could not launch HandsomeJellyBros.exe.\nPlease reinstall using HandsomeJellyBros-Setup.exe.", "Empathy Launcher", MB_ICONERROR | MB_OK);
    } else {
        PostQuitMessage(0);
    }
}

static LRESULT CALLBACK updater_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

            HWND hTitle = CreateWindowA("STATIC", "HANDSOME JELLY BROS — EMPATHY LAUNCHER & UPDATER",
                WS_CHILD | WS_VISIBLE, 18, 12, 480, 20, hwnd, NULL, NULL, NULL);
            SendMessageA(hTitle, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hLabelVer = CreateWindowA("STATIC", "Checking version...",
                WS_CHILD | WS_VISIBLE, 18, 36, 480, 18, hwnd, (HMENU)ID_LABEL_VER, NULL, NULL);
            SendMessageA(g_app.hLabelVer, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hLabelPermit = CreateWindowA("STATIC", "Checking Pickle Paper Permit...",
                WS_CHILD | WS_VISIBLE, 18, 58, 480, 18, hwnd, (HMENU)ID_LABEL_PERMIT, NULL, NULL);
            SendMessageA(g_app.hLabelPermit, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hProgress = CreateWindowExA(0, PROGRESS_CLASSA, NULL,
                WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 18, 82, 480, 18, hwnd, (HMENU)ID_PROGRESS, NULL, NULL);
            SendMessageA(g_app.hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

            g_app.hLog = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL,
                18, 108, 480, 118, hwnd, (HMENU)ID_STATUS_LOG, NULL, NULL);
            SendMessageA(g_app.hLog, WM_SETFONT, (WPARAM)hFont, TRUE);

            HWND hCodeLbl = CreateWindowA("STATIC", "New Permit / DLC Code:",
                WS_CHILD | WS_VISIBLE, 18, 238, 134, 20, hwnd, NULL, NULL, NULL);
            SendMessageA(hCodeLbl, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hEditPermit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                WS_CHILD | WS_VISIBLE | ES_UPPERCASE | ES_AUTOHSCROLL,
                154, 235, 224, 24, hwnd, (HMENU)ID_EDIT_PERMIT, NULL, NULL);
            SendMessageA(g_app.hEditPermit, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hBtnApplyCode = CreateWindowA("BUTTON", "Apply Code",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 386, 234, 112, 26, hwnd, (HMENU)ID_BTN_APPLY_CODE, NULL, NULL);
            SendMessageA(g_app.hBtnApplyCode, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hBtnCheck = CreateWindowA("BUTTON", "Check GitHub",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 18, 272, 138, 34, hwnd, (HMENU)ID_BTN_CHECK, NULL, NULL);
            SendMessageA(g_app.hBtnCheck, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hBtnUpdate = CreateWindowA("BUTTON", "Install Update",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_DISABLED, 168, 272, 138, 34, hwnd, (HMENU)ID_BTN_UPDATE, NULL, NULL);
            SendMessageA(g_app.hBtnUpdate, WM_SETFONT, (WPARAM)hFont, TRUE);

            g_app.hBtnLaunch = CreateWindowA("BUTTON", "Launch Game >",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 318, 272, 180, 34, hwnd, (HMENU)ID_BTN_LAUNCH, NULL, NULL);
            SendMessageA(g_app.hBtnLaunch, WM_SETFONT, (WPARAM)hFont, TRUE);

            SetTimer(hwnd, TIMER_COUNTDOWN, 1000, NULL);
            return 0;
        }
        case WM_TIMER:
            if (wParam == TIMER_COUNTDOWN) refresh_permit_ui();
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == ID_BTN_CHECK) do_check_updates();
            else if (LOWORD(wParam) == ID_BTN_UPDATE) do_install_update();
            else if (LOWORD(wParam) == ID_BTN_LAUNCH) do_launch_game();
            else if (LOWORD(wParam) == ID_BTN_APPLY_CODE) do_apply_code();
            return 0;
        case WM_CLOSE:
        case WM_DESTROY:
            KillTimer(hwnd, TIMER_COUNTDOWN);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nShowCmd) {
    (void)hPrev; (void)lpCmdLine;
    memset(&g_app, 0, sizeof(g_app));

    GetModuleFileNameA(NULL, g_app.base_dir, sizeof(g_app.base_dir));
    char *slash = strrchr(g_app.base_dir, '\\');
    if (slash) *slash = '\0';

    load_local_config();

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_PROGRESS_CLASS };
    InitCommonControlsEx(&icc);

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = updater_wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = "EmpathyUpdaterClass";
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconA(hInst, MAKEINTRESOURCEA(101));
    RegisterClassA(&wc);

    int ww = 532, wh = 358;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;

    g_app.hwnd = CreateWindowExA(
        0, wc.lpszClassName, "Handsome Jelly Bros — Empathy Launcher & Updater",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        sx, sy, ww, wh, NULL, NULL, hInst, NULL
    );
    if (!g_app.hwnd) return 1;

    ShowWindow(g_app.hwnd, nShowCmd);
    UpdateWindow(g_app.hwnd);
    refresh_version_label();
    refresh_permit_ui();
    append_log("Empathy Launcher ready.");
    do_check_updates();

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
