#include <sstream>
#include <iostream>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include "graphics.h"
#include "log.h"

std::stringstream debugLogStream;

#ifndef ORBIS_PAD_BUTTON_LEFT
#define ORBIS_PAD_BUTTON_LEFT 0x0080
#endif
#ifndef ORBIS_PAD_BUTTON_RIGHT
#define ORBIS_PAD_BUTTON_RIGHT 0x0020
#endif

#define W 1920
#define H 1080

// ---------- быстрое рисование прямо в память кадра ----------

static uint32_t *g_fb = NULL;

static inline uint32_t pack(Color c) {
    return 0xFF000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b;
}

static void rect(int x, int y, int w, int h, Color c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    if (w <= 0 || h <= 0) return;
    uint32_t px = pack(c);
    for (int j = y; j < y + h; j++) {
        uint32_t *row = g_fb + (size_t)j * W + x;
        for (int i = 0; i < w; i++) row[i] = px;
    }
}

static int isqrt(int n) { int r = 0; while ((r + 1) * (r + 1) <= n) r++; return r; }
static int imax(int a, int b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }

static void fillCircle(int cx, int cy, int r, Color c) {
    if (r < 1) r = 1;
    for (int dy = -r; dy <= r; dy++) {
        int dx = isqrt(r * r - dy * dy);
        rect(cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}

static uint8_t mix8(uint8_t a, uint8_t b, int t, int maxT) {
    return (uint8_t)((int)a + ((int)b - (int)a) * t / maxT);
}

static Color mixC(Color a, Color b, int t, int maxT) {
    Color c;
    c.r = mix8(a.r, b.r, t, maxT);
    c.g = mix8(a.g, b.g, t, maxT);
    c.b = mix8(a.b, b.b, t, maxT);
    return c;
}

// ---------- шрифт 5x7 ----------

static const char *CHARSET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:- +./";
static const uint8_t FONT[][7] = {
 {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
 {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},{0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
 {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
 {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
 {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},{0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
 {0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
 {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x11,0x19,0x15,0x13,0x11,0x11},
 {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
 {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
 {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
 {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},{0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
 {0x11,0x11,0x11,0x15,0x15,0x15,0x0A},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
 {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
 {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
 {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},{0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
 {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
 {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
 {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
 {0x00,0x04,0x00,0x00,0x00,0x04,0x00},{0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
 {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
 {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},   // +
 {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},   // .
 {0x01,0x01,0x02,0x04,0x08,0x10,0x10}    // /
};

static int textW(const char *t, int sc) { return (int)strlen(t) * 6 * sc - sc; }

static void drawText(const char *t, int x, int y, int sc, Color col) {
    for (; *t; ++t, x += 6 * sc) {
        const char *p = strchr(CHARSET, *t);
        if (!p) continue;
        const uint8_t *g = FONT[p - CHARSET];
        for (int r = 0; r < 7; r++)
            for (int k = 0; k < 5; k++)
                if (g[r] & (1 << (4 - k)))
                    rect(x + k * sc, y + r * sc, sc, sc, col);
    }
}

static void drawCentered(const char *t, int cx, int y, int sc, Color col) {
    drawText(t, cx - textW(t, sc) / 2, y, sc, col);
}

// текст с тёмной обводкой, читается на любом фоне
static void drawOutlined(const char *t, int cx, int y, int sc, Color col) {
    Color dk = {15, 15, 25};
    int o = imax(1, sc / 3);
    drawCentered(t, cx - o, y, sc, dk);
    drawCentered(t, cx + o, y, sc, dk);
    drawCentered(t, cx, y - o, sc, dk);
    drawCentered(t, cx, y + o, sc, dk);
    drawCentered(t, cx, y, sc, col);
}

// ---------- спрайт-череп 11x11 ----------

static const char *const GL_SKULL[11] = {
    "...#####...",
    ".#########.",
    "###########",
    "##..###..##",
    "##..###..##",
    "###########",
    ".####.####.",
    "..#######..",
    "..#.#.#.#..",
    "..#######..",
    "...#####..."
};

static void drawGlyph(const char *const *rows, int cx, int cy, int sc, Color col) {
    int x0 = cx - 11 * sc / 2;
    int y0 = cy - 11 * sc / 2;
    for (int r = 0; r < 11; r++)
        for (int c = 0; c < 11; c++)
            if (rows[r][c] == '#')
                rect(x0 + c * sc, y0 + r * sc, sc, sc, col);
}

// ---------- ввод ----------

static bool pressed(unsigned int buttons, unsigned int mask, bool &was) {
    bool now = (buttons & mask) != 0;
    bool edge = now && !was;
    was = now;
    return edge;
}

// ---------- случайные числа ----------

static unsigned int rngState = 12345;

static int rnd(int n) {
    rngState = rngState * 1103515245u + 12345u;
    return (int)((rngState >> 16) % (unsigned int)n);
}

// ---------- перспектива ----------

static const int HZ = 250;          // линия горизонта
static const int CY = 900;          // линия, где бежит толпа
static const int RW = 520;          // полуширина дороги на линии толпы
static const float DIST = 700.0f;   // сила перспективы
static const float FIGHT_W = 330.0f;

static float proj(float w) { return 1.0f / (1.0f + w / DIST); }
static int screenY(float s) { return HZ + (int)((CY - HZ) * s); }

// ---------- формация толпы (спираль подсолнуха) ----------

#define MAXD 100
static float cosT[256], sinT[256];
static int offX[MAXD], offY[MAXD];

static void initTables() {
    float c = 1.0f, s = 0.0f;
    const float cs = 0.99969882f, sn = 0.02454123f;
    for (int i = 0; i < 256; i++) {
        cosT[i] = c;
        sinT[i] = s;
        float nc = c * cs - s * sn;
        float ns = s * cs + c * sn;
        c = nc;
        s = ns;
    }
    for (int i = 0; i < MAXD; i++) {
        int idx = (i * 9778 / 100) % 256;
        int r = 15 * isqrt(i * 10000) / 100;
        offX[i] = (int)(cosT[idx] * r);
        offY[i] = (int)(sinT[idx] * r * 0.65f);
    }
}

// ---------- объекты уровня ----------

struct Obj {
    int type;       // 0 ворота, 1 зомби, 2 босс, 3 ящик
    float w;        // расстояние до толпы
    int k1, v1, k2, v2;   // ворота: слева (вид, значение), справа
    int lane;       // зомби: позиция в тысячных долях (-1000..1000)
    int count;      // зомби: сколько
    int hp, hpMax, reward;
    bool done;
};

static Obj objs[40];
static int nObjs = 0;
static int bossHp = 0, bossHpMax = 1;

static void pickOp(int lvl, int &k, int &v) {
    int r = rnd(10);
    if (r < 5) { k = 0; v = 8 + rnd(18) + lvl * 4; }
    else if (r < 7) { k = 1; v = 2; }
    else if (r < 8) { k = 1; v = 3; }
    else if (r < 9) { k = 2; v = 6 + rnd(14); }
    else { k = 0; v = 15 + rnd(20); }
}

static void genLevel(int lvl) {
    nObjs = 0;
    float w = 800.0f;
    int segs = 6 + lvl;
    if (segs > 12) segs = 12;
    for (int i = 0; i < segs; i++) {
        if (i % 2 == 0) {
            Obj &o = objs[nObjs++];
            memset(&o, 0, sizeof(o));
            o.type = 0;
            o.w = w;
            pickOp(lvl, o.k1, o.v1);
            pickOp(lvl, o.k2, o.v2);
            if (o.k1 == 2 && o.k2 == 2) { o.k2 = 0; o.v2 = 10 + rnd(15); }

            // Разрушаемый ящик перед следующей группой противников.
            Obj &box = objs[nObjs++];
            memset(&box, 0, sizeof(box));
            box.type = 3;
            box.w = w + 250.0f;
            box.hpMax = 45 + lvl * 18;
            box.hp = box.hpMax;
            box.reward = 8 + lvl * 3 + rnd(8);
        } else {
            int base = 6 + rnd(8) + lvl * 4 + i * 3;
            if (i >= 3) {
                for (int side = 0; side < 2; side++) {
                    Obj &o = objs[nObjs++];
                    memset(&o, 0, sizeof(o));
                    o.type = 1;
                    o.w = w;
                    o.lane = side == 0 ? -550 : 550;
                    o.count = base / 2 + rnd(6);
                }
            } else {
                Obj &o = objs[nObjs++];
                memset(&o, 0, sizeof(o));
                o.type = 1;
                o.w = w;
                o.lane = rnd(1201) - 600;
                o.count = base;
            }
        }
        w += 520.0f;
    }
    Obj &b = objs[nObjs++];
    memset(&b, 0, sizeof(b));
    b.type = 2;
    b.w = w + 200.0f;
    bossHpMax = 450 + lvl * 250;
    bossHp = bossHpMax;
}

// ---------- всплывающие надписи ----------

struct Pop { char t[16]; int x, y, life; Color col; };
static Pop pops[10];

static void spawnPop(const char *txt, int x, int y, Color col) {
    for (int i = 0; i < 10; i++) {
        if (pops[i].life <= 0) {
            snprintf(pops[i].t, sizeof(pops[i].t), "%s", txt);
            pops[i].x = x;
            pops[i].y = y;
            pops[i].life = 50;
            pops[i].col = col;
            return;
        }
    }
}

// ---------- пули ----------

struct Bullet { float t; int x0; bool on; };
static Bullet bullets[48];

// ---------- рисование персонажей ----------

static void drawSoldier(int x, int y, float sf, Color body, Color head) {
    int w = imax(2, (int)(12 * sf));
    int h = imax(3, (int)(14 * sf));
    int hr = imax(1, (int)(6 * sf));
    Color gun = {40, 40, 48};
    rect(x - w / 2, y - h / 2, w, h, body);
    fillCircle(x, y - h / 2 - hr + 1, hr, head);
    rect(x + w / 2, y - h / 2 + h / 4, imax(1, (int)(3 * sf)), imax(2, (int)(10 * sf)), gun);
}

static void drawZombie(int x, int y, float sf, int frame, int i) {
    Color skin = {120, 165, 95};
    Color shirt = {85, 95, 70};
    Color eye = {230, 40, 40};
    int w = imax(2, (int)(14 * sf));
    int h = imax(3, (int)(16 * sf));
    int hr = imax(2, (int)(7 * sf));
    int sway = ((frame / 6 + i) % 2) ? 1 : -1;
    rect(x - w / 2, y - h / 2, w, h, shirt);
    fillCircle(x + sway, y - h / 2 - hr + 1, hr, skin);
    int e = imax(1, (int)(2 * sf));
    rect(x + sway - hr / 2, y - h / 2 - hr, e, e, eye);
    rect(x + sway + hr / 3, y - h / 2 - hr, e, e, eye);
    rect(x - w / 2 - imax(1, (int)(4 * sf)), y - h / 2, imax(2, (int)(5 * sf)), imax(2, (int)(3 * sf)), skin);
    rect(x + w / 2, y - h / 2, imax(2, (int)(5 * sf)), imax(2, (int)(3 * sf)), skin);
}

static void drawCrowd(int cx, int cy, int n, int frame) {
    Color body = {50, 120, 235};
    Color bodyD = {35, 85, 180};
    Color head = {245, 210, 170};
    int nd = imin(n, MAXD);
    for (int i = nd - 1; i >= 0; i--) {
        int bob = (((frame / 5) + i) % 4 < 2) ? 0 : -3;
        drawSoldier(cx + offX[i], cy + offY[i] + bob, 1.0f, (i % 3 == 0) ? bodyD : body, head);
    }
}

static void drawLabelBox(int cx, int y, const char *txt, int sc, Color bg) {
    int tw = textW(txt, sc);
    int bw = tw + 6 * sc;
    int bh = 7 * sc + 4 * sc;
    Color white = {255, 255, 255};
    rect(cx - bw / 2 - 2, y - 2, bw + 4, bh + 4, white);
    rect(cx - bw / 2, y, bw, bh, bg);
    drawText(txt, cx - tw / 2, y + 2 * sc, sc, white);
}

static void drawGate(float w, int kind, int val, bool left) {
    float s = proj(w);
    int y = screenY(s);
    int half = (int)(RW * s);
    int gw = half - (int)(10 * s);
    if (gw < 4) return;
    int x0 = left ? 960 - half + (int)(6 * s) : 960 + (int)(4 * s);
    int gh = (int)(150 * s);
    int top = y - gh;
    Color white = {255, 255, 255};
    Color post = {60, 60, 70};
    Color base;
    char label[16];
    if (kind == 0) { base.r = 40; base.g = 175; base.b = 90; snprintf(label, sizeof(label), "+%d", val); }
    else if (kind == 1) { base.r = 150; base.g = 70; base.b = 215; snprintf(label, sizeof(label), "X%d", val); }
    else { base.r = 215; base.g = 55; base.b = 60; snprintf(label, sizeof(label), "-%d", val); }
    int b = imax(1, (int)(6 * s));
    rect(x0, top, gw, gh, white);
    rect(x0 + b, top + b, gw - 2 * b, gh - 2 * b, base);
    rect(x0 + b, top + b, gw - 2 * b, (gh - 2 * b) / 5, mixC(base, white, 1, 4));
    rect(x0 - b, top, b * 2, gh + b * 2, post);
    rect(x0 + gw - b, top, b * 2, gh + b * 2, post);
    int tsc = imax(1, (int)(16 * s));
    while (tsc > 1 && textW(label, tsc) > gw - 4 * b) tsc--;
    drawOutlined(label, x0 + gw / 2, top + gh / 2 - 7 * tsc / 2, tsc, white);
}

static void drawZombieGroup(float w, int lane, int count, int frame) {
    float s = proj(w);
    int y = screenY(s);
    int cx = 960 + (int)(lane * 0.001f * RW * s);
    int nd = imin(count, 28);
    for (int i = nd - 1; i >= 0; i--) {
        int px = cx + (int)(offX[i] * s * 0.9f);
        int py = y + (int)(offY[i] * s * 0.9f);
        drawZombie(px, py, s, frame, i);
    }
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", count);
    Color bg = {50, 120, 60};
    int sc = imax(2, (int)(6 * s));
    drawLabelBox(cx, y - (int)(110 * s), buf, sc, bg);
}

static void drawBoss(float w, int frame) {
    float s = proj(w);
    int y = screenY(s);
    int cx = 960;
    int R = (int)(170 * s);
    if (R < 4) return;
    Color skin = {215, 110, 70};
    Color belly = {240, 170, 120};
    Color head = {235, 185, 140};
    Color dark = {40, 25, 25};
    Color white = {255, 255, 255};
    Color skirtA = {240, 90, 140};
    Color skirtB = {250, 235, 240};

    rect(cx - R * 6 / 10, y - R / 3, R * 5 / 10, R / 2 + (int)(10 * s), dark);
    rect(cx + R * 1 / 10, y - R / 3, R * 5 / 10, R / 2 + (int)(10 * s), dark);
    fillCircle(cx, y - R - R / 6, R, skin);
    fillCircle(cx - R, y - R - R / 4, R * 38 / 100, skin);
    fillCircle(cx + R, y - R - R / 4, R * 38 / 100, skin);
    fillCircle(cx, y - R - R / 8, R * 6 / 10, belly);
    int sk = imax(2, R / 4);
    for (int i = 0; i < 10; i++) {
        Color c = (i % 2 == 0) ? skirtA : skirtB;
        rect(cx - R * 7 / 10 + i * R * 14 / 100, y - R * 6 / 10, R * 14 / 100 + 1, sk, c);
    }
    int hy = y - 2 * R - R / 5;
    fillCircle(cx, hy, R * 46 / 100, head);
    int er = imax(2, R / 11);
    fillCircle(cx - R / 4, hy - R / 12, er * 2, white);
    fillCircle(cx + R / 4, hy - R / 12, er * 2, white);
    fillCircle(cx - R / 4, hy - R / 12, er, dark);
    fillCircle(cx + R / 4, hy - R / 12, er, dark);
    rect(cx - R * 38 / 100, hy - R * 26 / 100, R * 28 / 100, imax(2, R / 14), dark);
    rect(cx + R * 10 / 100, hy - R * 26 / 100, R * 28 / 100, imax(2, R / 14), dark);
    rect(cx - R / 5, hy + R / 5, R * 4 / 10, imax(2, R / 9), dark);

    if (R > 30) {
        Color f1 = {255, 140, 30};
        Color f2 = {255, 220, 70};
        for (int k = 0; k < 16; k++) {
            int fx = cx + rnd(R * 3) - R * 3 / 2;
            int fy = y - rnd(R * 2);
            int fs = imax(3, (int)((8 + rnd(18)) * s));
            rect(fx, fy, fs, fs * 2, (k % 2) ? f1 : f2);
        }
    }

    int bw = (int)(340 * s) + 60;
    int by = y - 3 * R - (int)(60 * s);
    int bh = imax(8, (int)(30 * s));
    Color bgbar = {30, 20, 20};
    Color red = {225, 50, 55};
    rect(cx - bw / 2 - 3, by - 3, bw + 6, bh + 6, white);
    rect(cx - bw / 2, by, bw, bh, bgbar);
    int fillW = bw * imax(0, bossHp) / bossHpMax;
    rect(cx - bw / 2, by, fillW, bh, red);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", bossHp);
    int tsc = imax(2, (int)(9 * s));
    drawGlyph(GL_SKULL, cx - textW(buf, tsc) / 2 - 7 * tsc, by - 7 * tsc / 2 - 2 * tsc, imax(1, tsc * 7 / 11 + 1), white);
    drawOutlined(buf, cx + 4 * tsc, by - 7 * tsc - 4 * tsc / 2, tsc, white);
}

static void drawCrate(float w, int hp, int hpMax, int frame) {
    float s = proj(w);
    int y = screenY(s);
    int cx = 960;
    int size = (int)(112 * s);
    if (size < 5) return;
    int x = cx - size / 2;
    int top = y - size;
    Color wood = {145, 83, 42};
    Color light = {205, 137, 72};
    Color dark = {83, 48, 30};
    Color metal = {65, 68, 75};
    rect(x, top, size, size, dark);
    rect(x + 5, top + 5, size - 10, size - 10, wood);
    int beam = imax(2, size / 9);
    rect(x + beam, top + beam, size - beam * 2, beam, light);
    rect(x + beam, top + size - beam * 2, size - beam * 2, beam, light);
    rect(x + beam, top + beam, beam, size - beam * 2, light);
    rect(x + size - beam * 2, top + beam, beam, size - beam * 2, light);
    // Диагональные распорки стилизованы ступенчатой полосой.
    for (int k = 0; k < size / 2; k += imax(2, size / 18)) {
        rect(x + size / 4 + k, top + size / 4 + k, imax(2, size / 14), imax(2, size / 14), light);
        rect(x + size * 3 / 4 - k, top + size / 4 + k, imax(2, size / 14), imax(2, size / 14), light);
    }
    rect(x + size / 2 - beam / 2, top, beam, size, metal);
    rect(x, top + size / 2 - beam / 2, size, beam, metal);
    int barW = size + 12;
    int barY = top - imax(8, (int)(18 * s));
    rect(cx - barW / 2, barY, barW, imax(5, (int)(9 * s)), dark);
    int fillW = (barW - 2) * imax(0, hp) / imax(1, hpMax);
    Color hpColor;
    if (hp * 3 > hpMax * 2) { hpColor.r = 70; hpColor.g = 205; hpColor.b = 95; }
    else { hpColor.r = 225; hpColor.g = 65; hpColor.b = 55; }
    rect(cx - barW / 2 + 1, barY + 1, fillW, imax(3, (int)(9 * s)) - 2, hpColor);
    if (frame % 30 < 4) {
        Color spark = {255, 220, 95};
        rect(cx - 2, top - 5, 4, 4, spark);
    }
}

static void drawCactus(int x, int y, float s) {
    int h = (int)(130 * s);
    int t = imax(2, (int)(18 * s));
    if (h < 6) return;
    Color g1 = {70, 140, 70};
    Color g2 = {50, 110, 55};
    rect(x - t / 2, y - h, t, h, g1);
    rect(x - t / 2, y - h, t / 3 + 1, h, g2);
    rect(x - t * 2, y - h * 6 / 10, t, imax(2, t * 6 / 10), g1);
    rect(x - t * 2, y - h * 6 / 10 - h / 5, t * 6 / 10, h / 5 + imax(2, t * 6 / 10), g1);
    rect(x + t, y - h * 45 / 100, t, imax(2, t * 6 / 10), g1);
    rect(x + t + t * 4 / 10, y - h * 45 / 100 - h / 6, t * 6 / 10, h / 6 + imax(2, t * 6 / 10), g1);
}

static void drawWorld(float dist, int frame) {
    Color sky1 = {120, 190, 235};
    Color sky2 = {165, 215, 240};
    Color sky3 = {215, 235, 235};
    Color sand = {224, 190, 130};
    Color sandD = {205, 168, 108};
    Color road = {72, 74, 84};
    Color roadL = {82, 84, 94};
    Color white = {240, 240, 240};
    Color kerbR = {215, 55, 55};
    Color kerbW = {245, 245, 245};
    Color dune = {212, 176, 116};

    rect(0, 0, W, HZ / 3, sky1);
    rect(0, HZ / 3, W, HZ / 3, sky2);
    rect(0, 2 * HZ / 3, W, HZ - 2 * HZ / 3 + 2, sky3);
    fillCircle(300, HZ + 20, 150, dune);
    fillCircle(1560, HZ + 30, 210, dune);
    fillCircle(1000, HZ + 60, 120, sandD);
    rect(0, HZ, W, H - HZ, sand);

    for (int y = HZ + 2; y < H; y++) {
        float s = (float)(y - HZ) / (float)(CY - HZ);
        int half = (int)(RW * s);
        if (half < 1) continue;
        float w = DIST * (1.0f / s - 1.0f) + dist;
        int seg = (int)(w / 90.0f);
        bool odd = (seg & 1) != 0;
        rect(960 - half, y, 2 * half, 1, (y & 1) ? road : roadL);
        int kw = imax(1, (int)(14 * s));
        Color kc = odd ? kerbR : kerbW;
        rect(960 - half - kw, y, kw, 1, kc);
        rect(960 + half, y, kw, 1, kc);
        int lw = imax(1, (int)(5 * s));
        if (odd) {
            rect(960 - half / 3 - lw / 2, y, lw, 1, white);
            rect(960 + half / 3 - lw / 2, y, lw, 1, white);
        }
    }

    float off = dist - (float)((int)(dist / 260.0f)) * 260.0f;
    for (int k = 9; k >= 0; k--) {
        float w = (float)k * 260.0f - off;
        if (w < -100.0f) continue;
        float s = proj(w);
        int y = screenY(s);
        int dx = (int)((RW * 1.55f + ((k % 3) * 80)) * s);
        drawCactus(960 - dx, y, s);
        int dx2 = (int)((RW * 1.75f + (((k + 1) % 3) * 90)) * s);
        drawCactus(960 + dx2, screenY(proj(w + 130.0f)), proj(w + 130.0f));
    }
}


// ---------- состояние игры ----------

static int g_state = 0;      // 0 меню, 1 бег, 2 бой с боссом, 3 победа, 4 поражение
static int g_level = 1;
static int g_n = 10;
static long long boxFireAcc = 0;
static float boxShotFlash = 0.0f;
static int boxShotX = 960, boxShotY = 500;
static float g_lane = 0.0f;
static float g_dist = 0.0f;
static float g_total = 1.0f;

static void startLevel() {
    genLevel(g_level);
    g_n = 10 + (g_level - 1) * 5;
    g_lane = 0.0f;
    g_dist = 0.0f;
    g_total = objs[nObjs - 1].w - FIGHT_W;
    if (g_total < 1.0f) g_total = 1.0f;
    for (int i = 0; i < 10; i++) pops[i].life = 0;
    for (int i = 0; i < 48; i++) bullets[i].on = false;
    boxFireAcc = 0;
    boxShotFlash = 0.0f;
    g_state = 1;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    DEBUGLOG << "Crowd runner: init";

    OrbisUserServiceInitializeParams up;
    up.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&up);
    int userId = 0;
    sceUserServiceGetInitialUser(&userId);
    scePadInit();
    int pad = scePadOpen(userId, 0, 0, NULL);

    Scene2D *scene = new Scene2D(W, H, 4);
    if (!scene->Init(0xC000000, 2)) {
        DEBUGLOG << "Scene2D init failed";
        for (;;) {}
    }

    initTables();

    Color bg = {20, 20, 40};
    Color btn = {40, 160, 80};
    Color dark = {20, 90, 45};
    Color white = {255, 255, 255};
    Color hudBox = {22, 26, 50};
    Color gold = {255, 200, 40};
    Color green = {90, 230, 120};
    Color redC = {255, 90, 90};
    Color blue = {50, 120, 235};
    Color headC = {245, 210, 170};
    Color yellow = {255, 235, 90};

    const float SPEED = 230.0f;
    int pressT = 0;
    bool wasCross = false;
    long long fightAcc = 0;
    int frameID = 0;
    uint64_t lastUs = sceKernelGetProcessTime();

    for (;;) {
        // ----- время -----
        uint64_t nowUs = sceKernelGetProcessTime();
        long long dtUs = (long long)(nowUs - lastUs);
        lastUs = nowUs;
        if (dtUs < 0) dtUs = 0;
        if (dtUs > 100000) dtUs = 100000;
        float dt = (float)dtUs / 1000000.0f;

        // ----- ввод -----
        OrbisPadData d;
        memset(&d, 0, sizeof(d));
        unsigned int btns = 0;
        if (scePadReadState(pad, &d) == 0) btns = d.buttons;
        bool btnCross = pressed(btns, ORBIS_PAD_BUTTON_CROSS, wasCross);
        bool holdL = (btns & ORBIS_PAD_BUTTON_LEFT) != 0;
        bool holdR = (btns & ORBIS_PAD_BUTTON_RIGHT) != 0;

        // ----- логика -----
        if (g_state == 0) {
            if (btnCross && pressT == 0) pressT = 20;
            if (pressT > 0) {
                pressT--;
                if (pressT == 0) startLevel();
            }
        } else if (g_state == 1 || g_state == 2) {
            float mv = 1.5f * dt;
            if (holdL) g_lane -= mv;
            if (holdR) g_lane += mv;
            if (g_lane < -0.85f) g_lane = -0.85f;
            if (g_lane > 0.85f) g_lane = 0.85f;
            int crowdX = 960 + (int)(g_lane * RW);

            if (g_state == 1) {
                float step = SPEED * dt;
                g_dist += step;

                // Автоматическая стрельба отряда по ближайшему ящику.
                Obj *targetBox = NULL;
                for (int i = 0; i < nObjs; i++) {
                    Obj &candidate = objs[i];
                    if (candidate.type != 3 || candidate.done) continue;
                    if (candidate.w < -180.0f || candidate.w > 680.0f) continue;
                    if (!targetBox || candidate.w < targetBox->w) targetBox = &candidate;
                }
                if (targetBox) {
                    boxFireAcc += dtUs;
                    boxShotFlash = 0.0f;
                    while (boxFireAcc >= 125000 && targetBox->hp > 0) {
                        boxFireAcc -= 125000;
                        int damage = imax(1, g_n / 5);
                        targetBox->hp -= damage;
                        boxShotFlash = 0.10f;
                        float bs = proj(targetBox->w);
                        boxShotX = 960;
                        boxShotY = screenY(bs) - (int)(56 * bs);
                        if (targetBox->hp <= 0) {
                            targetBox->hp = 0;
                            targetBox->done = true;
                            g_n += targetBox->reward;
                            if (g_n > 9999) g_n = 9999;
                            char rewardText[16];
                            snprintf(rewardText, sizeof(rewardText), "+%d", targetBox->reward);
                            spawnPop(rewardText, 960 + (int)(g_lane * RW), CY - 190, green);
                            boxShotFlash = 0.0f;
                            break;
                        }
                    }
                } else {
                    boxFireAcc = 0;
                    boxShotFlash = 0.0f;
                }
                if (boxShotFlash > 0.0f) boxShotFlash -= dt;
                for (int i = 0; i < nObjs; i++) {
                    Obj &o = objs[i];
                    o.w -= step;
                    if (o.done) continue;
                    if (o.type == 2) {
                        if (o.w <= FIGHT_W) {
                            o.w = FIGHT_W;
                            g_state = 2;
                            fightAcc = 0;
                        }
                        continue;
                    }
                    if (o.type == 3) {
                        if (o.w > 0.0f) continue;
                        if (o.hp > 0) {
                            o.w = 0.0f;
                            continue;
                        }
                        o.done = true;
                        continue;
                    }
                    if (o.w > 0.0f) continue;
                    o.done = true;
                    char buf[16];
                    if (o.type == 0) {
                        bool left = g_lane < 0.0f;
                        int k = left ? o.k1 : o.k2;
                        int v = left ? o.v1 : o.v2;
                        if (k == 0) { g_n += v; snprintf(buf, sizeof(buf), "+%d", v); spawnPop(buf, crowdX, CY - 160, green); }
                        else if (k == 1) { g_n *= v; snprintf(buf, sizeof(buf), "X%d", v); spawnPop(buf, crowdX, CY - 160, green); }
                        else { g_n -= v; snprintf(buf, sizeof(buf), "-%d", v); spawnPop(buf, crowdX, CY - 160, redC); }
                        if (g_n > 9999) g_n = 9999;
                    } else {
                        int zl = 960 + (int)(o.lane * 0.001f * RW);
                        if (abs(zl - crowdX) < 190) {
                            g_n -= o.count;
                            snprintf(buf, sizeof(buf), "-%d", o.count);
                            spawnPop(buf, crowdX, CY - 160, redC);
                        }
                    }
                    if (g_n <= 0) { g_n = 0; g_state = 4; }
                }
            } else {
                // бой с боссом
                for (int k = 0; k < 2; k++) {
                    for (int b = 0; b < 48; b++) {
                        if (!bullets[b].on) {
                            bullets[b].on = true;
                            bullets[b].t = 0.0f;
                            bullets[b].x0 = crowdX + offX[rnd(imax(1, imin(g_n, MAXD)))];
                            break;
                        }
                    }
                }
                fightAcc += dtUs;
                while (fightAcc >= 80000 && g_state == 2) {
                    fightAcc -= 80000;
                    bossHp -= g_n / 3 + 1;
                    g_n -= 1 + g_level / 2;
                    if (bossHp <= 0) { bossHp = 0; g_state = 3; }
                    else if (g_n <= 0) { g_n = 0; g_state = 4; }
                }
            }
        } else {
            if (btnCross) {
                if (g_state == 3) g_level++;
                startLevel();
            }
        }

        for (int b = 0; b < 48; b++) {
            if (!bullets[b].on) continue;
            bullets[b].t += dt * 2.4f;
            if (bullets[b].t >= 1.0f) bullets[b].on = false;
        }

        // ----- рисование -----
        g_fb = (uint32_t *)scene->RawFB();

        if (g_state == 0) {
            rect(0, 0, W, H, bg);
            int t = (pressT > 0) ? 20 - pressT : 0;
            int depth = (t < 10) ? t : 20 - t;
            Color col = mixC(btn, dark, depth, 10);
            int bw = 600 - depth * 6;
            int bh = 200 - depth * 6;
            int cy = 560;
            drawCentered("CROWD RUNNER", W / 2, 260, 12, gold);
            for (int i = 0; i < 9; i++)
                drawSoldier(W / 2 - 160 + i * 40, 420 + ((i % 2) ? 8 : 0), 1.6f, blue, headC);
            rect(W / 2 - bw / 2, cy - bh / 2, bw, bh, col);
            int sc = 14;
            drawCentered("START", W / 2, cy - 7 * sc / 2, sc, white);
            drawCentered("PRESS X", W / 2, 740, 6, white);
        } else {
            drawWorld(g_dist, frameID);

            // объекты: от дальних к ближним
            for (int i = nObjs - 1; i >= 0; i--) {
                Obj &o = objs[i];
                if (o.w < -160.0f) continue;
                if (o.type == 0) {
                    drawGate(o.w, o.k1, o.v1, true);
                    drawGate(o.w, o.k2, o.v2, false);
                } else if (o.type == 1) {
                    if (!o.done) drawZombieGroup(o.w, o.lane, o.count, frameID);
                } else if (o.type == 3) {
                    if (!o.done) drawCrate(o.w, o.hp, o.hpMax, frameID);
                } else if (g_state != 3) {
                    drawBoss(o.w, frameID);
                }
            }

            // Вспышка автоматической стрельбы по ящику.
            if (g_state == 1 && boxShotFlash > 0.0f) {
                int sx = 960 + (int)(g_lane * RW);
                Color shot = {255, 225, 105};
                rect(sx - 3, CY - 55, 6, 18, shot);
                rect((sx + boxShotX) / 2 - 2, (CY - 55 + boxShotY) / 2 - 2, 4, 4, shot);
            }

            // пули и искры в боссе
            if (g_state == 2) {
                float sB = proj(FIGHT_W);
                int yB = screenY(sB);
                int RB = (int)(170 * sB);
                int ty = yB - RB - RB / 6;
                int crowdX = 960 + (int)(g_lane * RW);
                for (int b = 0; b < 48; b++) {
                    if (!bullets[b].on) continue;
                    float t = bullets[b].t;
                    int bx = bullets[b].x0 + (int)((960 - bullets[b].x0) * t);
                    int by = (CY - 40) + (int)((ty - (CY - 40)) * t);
                    rect(bx - 3, by - 9, 6, 18, yellow);
                }
                (void)crowdX;
                for (int k = 0; k < 3; k++)
                    fillCircle(960 + rnd(2 * RB) - RB, ty + rnd(RB) - RB / 2, 5 + rnd(8), yellow);
            }

            // толпа
            int crowdX = 960 + (int)(g_lane * RW);
            if (g_n > 0) {
                drawCrowd(crowdX, CY, g_n, frameID);
                char nb[16];
                snprintf(nb, sizeof(nb), "%d", g_n);
                drawLabelBox(crowdX, CY - 135 - imin(g_n, MAXD) / 4, nb, 5, blue);
            }

            // всплывающие надписи
            for (int i = 0; i < 10; i++) {
                if (pops[i].life <= 0) continue;
                pops[i].y -= 2;
                pops[i].life--;
                if (pops[i].life > 12 || (pops[i].life % 2 == 0))
                    drawOutlined(pops[i].t, pops[i].x, pops[i].y, 8, pops[i].col);
            }

            // HUD: толпа
            char cb[24];
            snprintf(cb, sizeof(cb), "%d", g_n);
            int cw = textW(cb, 6);
            rect(30, 20, 150 + cw, 90, hudBox);
            drawSoldier(80, 68, 2.2f, blue, headC);
            drawText(cb, 125, 45, 6, white);

            // HUD: прогресс
            float prog = (g_state >= 2) ? 1.0f : g_dist / g_total;
            if (prog > 1.0f) prog = 1.0f;
            rect(656, 32, 608, 34, hudBox);
            rect(662, 38, 596, 22, bg);
            rect(662, 38, (int)(596 * prog), 22, gold);
            rect(1280, 20, 70, 58, hudBox);
            drawGlyph(GL_SKULL, 1315, 49, 4, white);

            // HUD: уровень
            char lb[24];
            snprintf(lb, sizeof(lb), "LEVEL %d", g_level);
            int lw = textW(lb, 5);
            rect(W - 30 - lw - 50, 20, lw + 50, 70, hudBox);
            drawText(lb, W - 30 - lw - 25, 38, 5, white);

            if (g_state == 1)
                drawOutlined("LEFT RIGHT: MOVE", 960, 1030, 3, white);

            if (g_state == 3 || g_state == 4) {
                rect(480, 330, 960, 320, white);
                rect(486, 336, 948, 308, hudBox);
                if (g_state == 3) {
                    drawCentered("VICTORY", 960, 390, 16, gold);
                    drawCentered("PRESS X: NEXT LEVEL", 960, 560, 6, white);
                } else {
                    drawCentered("DEFEAT", 960, 390, 16, redC);
                    drawCentered("PRESS X: RETRY", 960, 560, 6, white);
                }
            }
        }

        scene->SubmitFlip(frameID);
        scene->FrameWait(frameID);
        scene->FrameBufferSwap();
        frameID++;
    }
}
