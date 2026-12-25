/* HATCHERY - the three screens (see app.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "battery.h"
#include "fw.h"
#include "get.h"
#include "gfx.h"
#include "jt.h"
#include "log.h"
#include "shop.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 5000
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "stb_image.h"
#pragma GCC diagnostic pop

#define LOW 20                      /* percent of Brick battery needed to begin */
static const uint32_t BG = RGB(0x17120e), PANEL = RGB(0x261d16), CREAM = RGB(0xf6ead6), SOFT = RGB(0xb8a48c), GLOW = RGB(0xffb347), RED = RGB(0xff8a70), GREEN = RGB(0xa9d18e);

static const char *root_dir;
static int screen, at, top, open_ = 1, percent = -1, charging, seen;
static double last_scan, last_look, last_batt, since;
static int ours;                    /* made in the workshop: can be reopened, or thrown away */
static double sure;
static uint8_t *image;              /* the chosen firmware, checked */
static char problem[120], chosen[64];

/* ---------- pictures ---------- */
#define PW 520
#define PH 390
#define TW 240
#define TH 180
static uint32_t big[PW * PH];
static struct { uint32_t *p; int tried; } thumb[FW_MAX];

/* any size of picture, cropped to 4:3 and averaged down. An egg if there is none */
static void picture(const char *path, uint32_t *out, int w, int h)
{
    int iw = 0, ih = 0, n;
    uint8_t *im = path[0] ? stbi_load(path, &iw, &ih, &n, 3) : NULL;
    if (path[0] && !im) nlog("picture %s: %s", path, stbi_failure_reason());
    if (!im) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            float X = (x - w * .5f) / (h * .27f), Y = (y - h * .52f) / (h * .36f);
            X *= 1 + .22f * Y * -1;                  /* narrower at the top */
            float r = X * X + Y * Y;
            out[y * w + x] = r < 1 ? mix(RGB(0x8a6b4a), GLOW, (int)(200 * (1 - r))) : PANEL;
        }
        return;
    }
    int cw = iw, ch = ih;
    if ((long)iw * h > (long)ih * w) cw = (int)((long)ih * w / h); else ch = (int)((long)iw * h / w);
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    int ox = (iw - cw) / 2, oy = (ih - ch) / 2;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int x0 = ox + (int)((long)x * cw / w), x1 = ox + (int)((long)(x + 1) * cw / w), y0 = oy + (int)((long)y * ch / h), y1 = oy + (int)((long)(y + 1) * ch / h);
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        unsigned r = 0, g = 0, b = 0, c = 0;
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) { const uint8_t *q = im + (j * iw + i) * 3; r += q[0]; g += q[1]; b += q[2]; c++; }
        out[y * w + x] = RGB((r / c) << 16 | (g / c) << 8 | (b / c));
    }
    stbi_image_free(im);
}

static void blit(const uint32_t *p, int w, int h, int x, int y, int k)   /* k 0..256: how lit */
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        /* rounded corners */
        int cx = i < 14 ? 14 - i : i >= w - 14 ? i - (w - 15) : 0, cy = j < 14 ? 14 - j : j >= h - 14 ? j - (h - 15) : 0;
        if (cx && cy && cx * cx + cy * cy > 14 * 14) continue;
        if ((unsigned)(y + j) < SH && (unsigned)(x + i) < SW) px[(y + j) * SW + x + i] = k >= 256 ? p[j * w + i] : mix(BG, p[j * w + i], k);
    }
}

/* ---------- words ---------- */
static void centre(int y, int f, uint32_t c, const char *s) { g_text((SW - g_text_w(f, s)) / 2, y, f, c, 1, s); }

/* breaks at spaces. Returns the y after the last line. x < 0: centred */
static int wrap(int x, int y, int w, int f, uint32_t c, const char *s, int lines)
{
    char line[160];
    while (*s && lines-- > 0) {
        int n = 0, cut = 0;
        while (s[n] && n < 158) {
            line[n] = s[n]; line[n + 1] = 0;
            if (g_text_w(f, line) > w) break;
            n++;
            if (s[n] == ' ' || !s[n]) cut = n;
        }
        if (!cut) cut = n ? n : 1;
        memcpy(line, s, (size_t)cut); line[cut] = 0;
        g_text(x < 0 ? (SW - g_text_w(f, line)) / 2 : x, y, f, c, 1, line);
        y += g_text_h(f) + 3;
        s += cut;
        while (*s == ' ') s++;
    }
    return y;
}

static void footer(const char *s) { g_rect(0, SH - 62, SW, 62, PANEL, 1); centre(SH - 50, T_MID, CREAM, s); }

/* ---------- going between screens ---------- */
static void forget_thumbs(void) { for (int i = 0; i < FW_MAX; i++) { free(thumb[i].p); thumb[i].p = NULL; thumb[i].tried = 0; } }

static void look_at_shelf(void)
{
    last_scan = now_s();
    char was[300] = "";
    if (at < shelf_n) snprintf(was, sizeof(was), "%s", shelf[at].dir);
    if (!shelf_scan(root_dir)) return;
    forget_thumbs();
    int found = 0;
    for (int i = 0; i < shelf_n; i++) if (!strcmp(shelf[i].dir, was)) { at = i; found = 1; }
    if (!found) at = at < shelf_n ? at : shelf_n ? shelf_n - 1 : 0;
}

static void to_list(void) { screen = S_LIST; since = now_s(); free(image); image = NULL; look_at_shelf(); }

static void to_info(void)
{
    const char *w;
    screen = S_INFO; since = now_s();
    free(image);
    image = fw_load(&shelf[at], &w);
    problem[0] = 0; sure = 0;
    ours = image ? ws_ours(image) : 0;
    if (ours) { const char *d = strrchr(shelf[at].dir, '/'); if (d && !strcmp(d + 1, "FIRMSHOP")) ours = 2; }     /* the one all the others are made from stays */
    if (!image) snprintf(problem, sizeof(problem), "Can't send this yet: %s.", w);
    snprintf(chosen, sizeof(chosen), "%s", shelf[at].name);
    nlog("looking at %s: %s", chosen, image ? "good to send" : problem);
    picture(shelf[at].pic, big, PW, PH);
    seen = jt_look();
}

static void send(void)
{
    battery_read(&percent, &charging);
    nlog("SEND %s. Brick battery %d%%%s", chosen, percent, charging ? ", charging" : "");
    if (percent >= 0 && percent < LOW && !charging) {
        snprintf(problem, sizeof(problem), "The Brick's battery is at %d%%. Charge it to %d%% first.", percent, LOW);
        nlog("battery too low, not sending");
        screen = S_INFO; since = now_s();
        return;
    }
    problem[0] = 0;
    if (!jt_send(image)) return;    /* the last try is still letting go of the port: press again in a moment */
    screen = S_SEND; since = now_s();
}

void app_start(const char *firmwares)
{
    root_dir = firmwares;
    battery_read(&percent, &charging);
    last_batt = now_s();
    at = top = 0; open_ = 1;
    to_list();
}

void app_press(int b)
{
    switch (screen) {
    case S_LIST:
        if (b == B_UP && shelf_n) at = (at + shelf_n - 1) % shelf_n;
        if (b == B_DOWN && shelf_n) at = (at + 1) % shelf_n;
        if (b == B_LEFT && shelf_n) at = at > 3 ? at - 3 : 0;
        if (b == B_RIGHT && shelf_n) at = at + 3 < shelf_n ? at + 3 : shelf_n - 1;
        if (b == B_A && shelf_n) to_info();
        if (b == B_X) { get_start(root_dir, SHELF_PATH); screen = S_GET; since = now_s(); }      /* (one being stopped is seen out first) */
        if (b == B_Y) { ws_open(root_dir); screen = S_SHOP; }
        if (b == B_B && now_s() - since > .6) open_ = 0;          /* (not from one B too many) */
        break;
    case S_INFO:
        if (b == B_X && ours == 1) {
            if (now_s() - sure < 4) { ws_discard(shelf[at].dir); to_list(); } else sure = now_s();
            break;
        }
        if (b == B_B && now_s() - sure < 4) { sure = 0; break; }
        sure = 0;
        if (b == B_Y && ours) { ws_reopen(root_dir, image); screen = S_SHOP; break; }
        if (b == B_B) to_list();
        if (b == B_A && image && now_s() - since > .4) send();    /* (not from one A too many) */
        break;
    case S_SHOP: {
        int r = ws_press(b);
        if (r == WS_CLOSE) to_list();
        if (r == WS_MADE) {                     /* straight to its page, where A sends it */
            to_list();
            for (int i = 0; i < shelf_n; i++) { const char *d = strrchr(shelf[i].dir, '/'); if (d && !strcmp(d + 1, ws_made())) at = i; }
            to_info();
        }
        break;
    }
    case S_GET:
        if (get_phase() != G_DONE) { if (b == B_B) { get_stop(); to_list(); } }
        else if (now_s() - since > .4) {
            if (b == B_A && get_got()->result != G_OK) { if (get_start(root_dir, SHELF_PATH)) since = now_s(); }
            else if (b == B_A || b == B_B) to_list();
        }
        break;
    case S_SEND:
        if (jt_busy()) { if (b == B_B) jt_cancel(); break; }      /* ignored by itself once erasing has begun */
        if (now_s() - since < .4) break;
        if (jt_phase() == J_DONE) { if (b == B_A || b == B_B) to_list(); }
        else if (b == B_A) send();
        else if (b == B_B) to_list();
        break;
    }
}

void app_tick(void)
{
    double t = now_s();
    static int was_busy;
    if (screen == S_SHOP) ws_tick();
    if (screen == S_LIST && t - last_scan > 2) look_at_shelf();
    if (screen != S_SEND && t - last_batt > 10) { last_batt = t; battery_read(&percent, &charging); }
    if (screen == S_INFO && t - last_look > 1) { last_look = t; seen = jt_look(); }
    if (screen == S_GET) { static int was; if (was != G_DONE && get_phase() == G_DONE) since = t; was = get_phase(); }
    if (screen == S_SEND && was_busy && !jt_busy()) { since = t; if (jt_result() == R_CANCELLED) to_info(); }
    was_busy = jt_busy();
}

int app_open(void) { return open_; }
int app_screen(void) { return screen; }
int app_repeats(int b) { return screen == S_SHOP ? ws_repeats(b) : screen == S_LIST && (b == B_UP || b == B_DOWN); }

/* ---------- drawing ---------- */
static void draw_list(void)
{
    char s[40];
    g_text(36, 14, T_BIG, GLOW, 1, "HATCHERY");
    if (percent >= 0) { snprintf(s, sizeof(s), "battery %d%%", percent); g_text(SW - 36 - g_text_w(T_SMALL, s), 40, T_SMALL, percent < LOW && !charging ? RED : SOFT, 1, s); }
    if (!shelf_n) {
        centre(330, T_MID, CREAM, "No firmwares on the card.");
        centre(376, T_SMALL, SOFT, "Press X to get some over Wi-Fi.");
    }
    if (at < top) top = at;
    if (at > top + 2) top = at - 2;
    if (top > shelf_n - 3) top = shelf_n > 3 ? shelf_n - 3 : 0;
    for (int i = top; i < shelf_n && i < top + 3; i++) {
        int y = 100 + (i - top) * 202, on = i == at;
        if (!thumb[i].tried) { thumb[i].tried = 1; thumb[i].p = malloc(TW * TH * 4); if (thumb[i].p) picture(shelf[i].pic, thumb[i].p, TW, TH); }
        if (on) { g_rect(24, y, SW - 48, 196, PANEL, 1); g_rect(24, y, 8, 196, GLOW, 1); }
        if (thumb[i].p) blit(thumb[i].p, TW, TH, 48, y + 8, on ? 256 : 150);
        int f = g_text_w(T_BIG, shelf[i].name) <= SW - 48 - 24 - 316 ? T_BIG : T_MID;
        int ny = wrap(316, y + 14, SW - 48 - 316, f, on ? CREAM : SOFT, shelf[i].name, f == T_BIG ? 1 : 2);
        if (shelf[i].bins == 1) wrap(316, ny + 2, SW - 48 - 316, T_SMALL, SOFT, shelf[i].text[0], 2);
        else wrap(316, ny + 2, SW - 48 - 316, T_SMALL, RED, shelf[i].bins ? "There's more than one .bin file in its folder." : "Its firmware file isn't on the card yet.", 2);
    }
    /* more above or below */
    if (shelf_n > 3) g_rect(SW - 10, 100 + 600 * top / shelf_n, 4, 600 * 3 / shelf_n, GLOW, .7f);
    footer(shelf_n ? "A open    X get new    Y workshop    B close" : "X get new ones    B close");
}

static void draw_info(void)
{
    blit(big, PW, PH, (SW - PW) / 2, 24, 256);
    int f = g_text_w(T_BIG, chosen) < SW - 60 ? T_BIG : T_MID;
    centre(424, f, CREAM, chosen);
    if (problem[0]) wrap(-1, 516, SW - 100, T_MID, RED, problem, 3);
    else {
        int y = wrap(-1, 506, SW - 80, T_MID, SOFT, shelf[at].text[0], 2);
        wrap(-1, y, SW - 80, T_MID, SOFT, shelf[at].text[1], y > 570 ? 1 : 2);
        const char *s = seen == JT_NONE ? "I can't see the JT yet" : seen == JT_PLAYING ? "The JT is plugged in" : "The JT is waiting for a firmware";
        int w = g_text_w(T_SMALL, s);
        g_disc((SW - w) / 2 - 20, 678, 7, seen ? GREEN : RED, 1);
        centre(664, T_SMALL, seen ? GREEN : RED, s);
    }
    footer(now_s() - sure < 4 ? "X again: throw it away     B keep it" : ours == 1 ? "A SEND   Y change   X throw away   B back" : ours ? "A SEND     Y workshop     B back" : image ? "A SEND     B back" : "B back");
}

typedef struct { const char *head, *sub; int steps; } Ending;
static Ending ending(int r)
{
    static const char *SAFE = "Nothing on it was changed.";
    switch (r) {
    case R_NOT_FOUND:    return (Ending){ "I can't see the JT", "Is it plugged in and switched on? If it is:", 1 };
    case R_TWO:          return (Ending){ "There's more than one JT", "Leave just one plugged in, then press A.", 0 };
    case R_NO_UPDATE:    return (Ending){ "The JT didn't get ready", SAFE, 1 };
    case R_NO_WAY_IN:    return (Ending){ "The Brick can't reach it", "Nothing was changed. hatchery-log.txt says why.", 1 };
    case R_NO_ANSWER:    return (Ending){ "The JT isn't answering", SAFE, 1 };
    case R_NOT_JT:       return (Ending){ "Not a JT-4000 Micro", "Nothing on it was changed. Switch it off and on.", 0 };
    case R_SWITCH_FIRST: return (Ending){ "Switch the JT off first", "It needs a fresh start before each try.", 1 };
    case R_NO_START:     return (Ending){ "Sent, but it won't start", "Switch the JT off and on. No luck?", 1 };
    }
    return (Ending){ "It stopped partway", "That's fixable. The JT is empty and waiting.", 1 };
}

static void draw_send(void)
{
    int p = jt_phase();
    if (p == J_FAIL) {
        Ending e = ending(jt_result());
        centre(70, g_text_w(T_BIG, e.head) < SW - 40 ? T_BIG : T_MID, RED, e.head);
        wrap(-1, 164, SW - 80, T_MID, CREAM, e.sub, 2);
        if (e.steps) {
            static const char *STEP[3] = { "Switch the JT off.", "Hold OSC + SETTINGS, switch it on.", "Press A to try again." };
            for (int i = 0; i < 3; i++) {
                char n[2] = { (char)('1' + i), 0 };
                int y = 290 + i * 116;
                g_rect(60, y, SW - 120, 96, PANEL, 1);
                g_text(88, y + 12, T_BIG, GLOW, 1, n);
                g_text(156, y + 30, T_MID, CREAM, 1, STEP[i]);
            }
        }
        footer("A try again     B back to the list");
        return;
    }
    blit(big, PW, PH, (SW - PW) / 2, 40, p == J_DONE ? 256 : 110 + 146 * jt_sent() / FW_SIZE);   /* it lights up as it goes */
    if (p == J_DONE) {
        centre(464, T_BIG, GREEN, "Done");
        char s[120];
        if (jt_result() == R_OK_BACK) snprintf(s, sizeof(s), "%s is on the JT.", chosen);
        else snprintf(s, sizeof(s), "Now switch the JT off and on, to wake up %s.", chosen);
        wrap(-1, 560, SW - 80, T_MID, CREAM, s, 2);
        footer("A back to the list");
        return;
    }
    const char *s = p == J_LOOK || p == J_WAKE ? "Waking the JT" : p == J_CHECK ? "Saying hello" : p == J_ERASE ? "Making room" : p == J_WRITE ? "Sending" : "Starting it up";
    centre(456, T_BIG, CREAM, s);
    g_rect(112, 560, 800, 40, PANEL, 1);
    int w = (int)(792L * jt_sent() / FW_SIZE);
    if (w) g_rect(116, 564, w, 32, GLOW, 1);
    if (p == J_WRITE || p == J_START) { char n[16]; snprintf(n, sizeof(n), "%d%%", (int)(100L * jt_sent() / FW_SIZE)); centre(616, T_MID, SOFT, n); }
    footer(p >= J_ERASE ? "Don't unplug or switch anything off" : "B stop");
}

static void draw_get(void)
{
    const Got *g = get_got();
    int p = get_phase();
    char s[300];
    if (p != G_DONE) {
        centre(300, T_BIG, CREAM, p == G_FETCHING ? "Bringing them in" : "Looking for new ones");
        g_rect(112, 420, 800, 40, PANEL, 1);
        int w = 792 * get_percent() / 100;
        if (w) g_rect(116, 424, w, 32, GLOW, 1);
        footer("B stop");
        return;
    }
    if (g->result != G_OK) {
        static const char *HEAD[] = { "", "Not online", "GitHub isn't answering", "Something came in damaged", "The card won't take it", "Stopped" };
        static const char *SUB[] = { "", "Is Wi-Fi on in the Brick's settings, and connected?", "Try again in a minute.", "I threw it away. Try again.", "Is the SD card full?", "" };
        int f = g_text_w(T_BIG, HEAD[g->result]) < SW - 40 ? T_BIG : T_MID;
        centre(260, f, RED, HEAD[g->result]);
        wrap(-1, 370, SW - 100, T_MID, CREAM, SUB[g->result], 2);
        if (g->names[0]) { snprintf(s, sizeof(s), "These did arrive: %s", g->names); wrap(-1, 480, SW - 100, T_MID, SOFT, s, 3); }
        footer("A try again     B back to the list");
        return;
    }
    int n = g->fresh + g->better;
    if (g->fresh && g->better) snprintf(s, sizeof(s), "%d new, %d updated", g->fresh, g->better);
    else if (n) snprintf(s, sizeof(s), g->fresh ? "%d new" : "%d updated", n);
    else snprintf(s, sizeof(s), g->app ? "HATCHERY has grown" : "Nothing new yet");
    centre(220, T_BIG, n || g->app ? GREEN : CREAM, s);
    int y = 330;
    if (n) y = wrap(-1, y, SW - 100, T_MID, CREAM, g->names, 4) + 24;
    else if (!g->app) wrap(-1, y, SW - 100, T_MID, SOFT, "You have everything there is.", 1);
    if (g->app) { snprintf(s, sizeof(s), "HATCHERY %s is here too. Close the app and open it again.", g->version); wrap(-1, y, SW - 100, T_MID, GLOW, s, 2); }
    footer("A back to the list");
}

void app_draw(void)
{
    g_fill(BG);
    if (screen == S_LIST) draw_list(); else if (screen == S_INFO) draw_info(); else if (screen == S_GET) draw_get(); else if (screen == S_SHOP) ws_draw(); else draw_send();
}
