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

#define W 1920
#define H 1080

typedef long long ll;
static const ll MICRO = 1000000;

// ---------- быстрое рисование прямо в память кадра ----------

static uint32_t *g_fb = NULL;

static inline uint32_t pack(Color c) {
    return 0xFF000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b;
}

static void rect(Scene2D *s, int x, int y, int w, int h, Color c) {
    (void)s;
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

static void fillCircle(Scene2D *s, int cx, int cy, int r, Color c) {
    for (int dy = -r; dy <= r; dy++) {
        int dx = isqrt(r * r - dy * dy);
        rect(s, cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}

static uint8_t mix(uint8_t a, uint8_t b, int t, int maxT) {
    return (uint8_t)((int)a + ((int)b - (int)a) * t / maxT);
}

static Color mixC(Color a, Color b, int t, int maxT) {
    Color c;
    c.r = mix(a.r, b.r, t, maxT);
    c.g = mix(a.g, b.g, t, maxT);
    c.b = mix(a.b, b.b, t, maxT);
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

static void drawText(Scene2D *s, const char *t, int x, int y, int sc, Color col) {
    for (; *t; ++t, x += 6 * sc) {
        const char *p = strchr(CHARSET, *t);
        if (!p) continue;
        const uint8_t *g = FONT[p - CHARSET];
        for (int r = 0; r < 7; r++)
            for (int k = 0; k < 5; k++)
                if (g[r] & (1 << (4 - k)))
                    rect(s, x + k * sc, y + r * sc, sc, sc, col);
    }
}

static void drawCentered(Scene2D *s, const char *t, int cx, int y, int sc, Color col) {
    drawText(s, t, cx - textW(t, sc) / 2, y, sc, col);
}

// ---------- пиксельные значки кнопок геймпада (11x11) ----------

static const char *const GL_TRIANGLE[11] = {
    "...........",
    ".....#.....",
    ".....#.....",
    "....#.#....",
    "....#.#....",
    "...#...#...",
    "...#...#...",
    "..#.....#..",
    "..#.....#..",
    ".#########.",
    "..........."
};

static const char *const GL_CIRCLE[11] = {
    "...#####...",
    ".##.....##.",
    ".#.......#.",
    "#.........#",
    "#.........#",
    "#.........#",
    "#.........#",
    "#.........#",
    ".#.......#.",
    ".##.....##.",
    "...#####..."
};

static const char *const GL_SQUARE[11] = {
    "...........",
    ".#########.",
    ".#.......#.",
    ".#.......#.",
    ".#.......#.",
    ".#.......#.",
    ".#.......#.",
    ".#.......#.",
    ".#.......#.",
    ".#########.",
    "..........."
};

static void drawGlyph(Scene2D *s, const char *const *rows, int cx, int cy, int sc, Color col) {
    int x0 = cx - 11 * sc / 2;
    int y0 = cy - 11 * sc / 2;
    for (int r = 0; r < 11; r++)
        for (int c = 0; c < 11; c++)
            if (rows[r][c] == '#')
                rect(s, x0 + c * sc, y0 + r * sc, sc, sc, col);
}

// kind: 1 = треугольник, 2 = круг, 3 = квадрат
static void drawPadButton(Scene2D *s, int kind, int cx, int cy, int r, int sc) {
    Color ring = {120, 126, 150};
    Color disc = {34, 38, 58};
    Color green = {60, 210, 150};
    Color red = {235, 75, 85};
    Color pink = {225, 130, 190};
    fillCircle(s, cx, cy, r, ring);
    fillCircle(s, cx, cy, r - 3, disc);
    if (kind == 1) drawGlyph(s, GL_TRIANGLE, cx, cy, sc, green);
    else if (kind == 2) drawGlyph(s, GL_CIRCLE, cx, cy, sc, red);
    else if (kind == 3) drawGlyph(s, GL_SQUARE, cx, cy, sc, pink);
}

// ---------- ввод ----------

static bool pressed(unsigned int buttons, unsigned int mask, bool &was) {
    bool now = (buttons & mask) != 0;
    bool edge = now && !was;
    was = now;
    return edge;
}

// ---------- мелочи ----------

struct Coin { int x, y, vx, vy, life; };
static Coin coins[32];
static unsigned int rngState = 12345;

static int rnd(int n) {
    rngState = rngState * 1103515245u + 12345u;
    return (int)((rngState >> 16) % (unsigned int)n);
}

static void spawnCoin(int x, int y) {
    for (int i = 0; i < 32; i++) {
        if (coins[i].life <= 0) {
            coins[i].x = x + rnd(81) - 40;
            coins[i].y = y;
            coins[i].vx = rnd(5) - 2;
            coins[i].vy = -(3 + rnd(3));
            coins[i].life = 60;
            return;
        }
    }
}

static void fmtTenths(char *buf, int size, ll micro) {
    ll t = micro / 100000;
    snprintf(buf, size, "%lld.%lld", t / 10, t % 10);
}

// ---------- графика игры ----------

static void drawKiosk(Scene2D *s, int cx, int gy, int frame) {
    Color wood = {150, 95, 45};
    Color woodD = {105, 65, 28};
    Color red = {215, 50, 50};
    Color white = {250, 250, 250};
    Color yellow = {250, 220, 50};
    Color light = {255, 245, 150};
    Color leaf = {70, 160, 60};
    Color glass = {205, 232, 246};
    Color straw = {230, 60, 90};

    rect(s, cx - 160, gy - 250, 12, 250, woodD);
    rect(s, cx + 148, gy - 250, 12, 250, woodD);
    rect(s, cx - 170, gy - 120, 340, 120, wood);
    rect(s, cx - 176, gy - 134, 352, 16, woodD);
    for (int i = 1; i < 4; i++) rect(s, cx - 170 + i * 85, gy - 104, 4, 104, woodD);

    for (int i = 0; i < 8; i++) {
        Color c = (i % 2 == 0) ? red : white;
        int x = cx - 176 + i * 44;
        rect(s, x, gy - 262, 44, 48, c);
        fillCircle(s, x + 22, gy - 214, 22, c);
    }

    rect(s, cx - 100, gy - 290, 8, 30, woodD);
    rect(s, cx + 92, gy - 290, 8, 30, woodD);
    rect(s, cx - 130, gy - 346, 260, 60, woodD);
    rect(s, cx - 124, gy - 340, 248, 48, yellow);
    drawCentered(s, "LIMONADE", cx, gy - 330, 4, woodD);

    int bob = abs((frame % 60) - 30) / 6;
    fillCircle(s, cx - 90, gy - 160 - bob, 24, yellow);
    fillCircle(s, cx - 98, gy - 168 - bob, 7, light);
    rect(s, cx - 90, gy - 190 - bob, 18, 8, leaf);

    rect(s, cx + 40, gy - 196, 46, 64, glass);
    rect(s, cx + 45, gy - 172, 36, 36, yellow);
    rect(s, cx + 70, gy - 226, 5, 34, straw);
}

static void drawLot(Scene2D *s, int cx, int gy, int frame) {
    Color post = {245, 245, 245};
    Color rope = {255, 200, 60};
    Color navy = {40, 50, 90};
    rect(s, cx - 200, gy - 90, 10, 90, post);
    rect(s, cx + 190, gy - 90, 10, 90, post);
    for (int i = 0; i < 9; i++) rect(s, cx - 190 + i * 44, gy - 60, 28, 6, rope);
    drawCentered(s, "EMPTY LOT", cx, gy - 190, 6, navy);
    if ((frame / 30) % 2 == 0) drawCentered(s, "BUY A KIOSK", cx, gy - 130, 4, navy);
}

// pad: 1 = треугольник, 2 = круг, 3 = квадрат
static void drawButton(Scene2D *s, int x, int y, int w, int h, Color col, Color tcol,
                       const char *l1, const char *l2, int pad, int flash, int denied) {
    Color white = {255, 255, 255};
    Color black = {0, 0, 0};
    Color red = {200, 40, 40};
    col = mixC(col, white, flash, 24);
    if (denied > 0) col = mixC(col, red, denied, 24);
    int inset = flash;
    int shake = 0;
    if (denied > 0) shake = (denied % 4 < 2) ? 8 : -8;
    x += inset + shake;
    y += inset;
    w -= 2 * inset;
    h -= 2 * inset;
    rect(s, x, y, w, h, col);
    rect(s, x, y, w, 8, mixC(col, white, 1, 4));
    rect(s, x, y + h - 8, w, 8, mixC(col, black, 1, 4));
    int cx = x + w / 2;
    drawCentered(s, l1, cx, y + 28, 6, tcol);
    drawCentered(s, l2, cx, y + 98, 5, tcol);
    drawPadButton(s, pad, cx, y + 178, 36, 4);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    DEBUGLOG << "Lemonade: init";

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

    // цвета
    Color bg = {20, 20, 40};
    Color btn = {40, 160, 80};
    Color dark = {20, 90, 45};
    Color white = {255, 255, 255};
    Color sky = {150, 205, 240};
    Color gold = {255, 200, 40};
    Color goldD = {230, 160, 20};
    Color hudBox = {22, 26, 50};
    Color panel = {25, 28, 52};
    Color grass = {110, 185, 85};
    Color hill = {95, 165, 75};
    Color road = {205, 185, 135};
    Color grayTxt = {170, 170, 182};
    Color cGreen = {40, 160, 80};
    Color cGreenDull = {60, 85, 70};
    Color cTeal = {30, 100, 110};
    Color cOrange = {230, 140, 30};
    Color cOrangeDull = {90, 75, 60};
    Color sunGlow = {255, 240, 170};
    Color sun = {255, 220, 60};

    // состояние игры
    const int KIOSK_COST = 50;
    const int MAX_LEVEL = 50;
    const ll BONUS = 5;
    ll credits = 50 * MICRO;
    ll incomeM = 3 * MICRO;
    ll upCost = 100;
    int level = 0;
    bool owned = false;
    ll tickUs = 0;
    int appear = 0;
    int flashL = 0, flashR = 0, deniedL = 0, deniedR = 0;
    int hudFlash = 0;
    char popTxt[24] = "";
    int popX = 0, popY = 0, popLife = 0;
    int pop2Life = 0;

    // состояние старт-экрана и ввода
    bool started = false;
    int pressT = 0;
    bool wasCross = false, wasCircle = false, wasSquare = false, wasTriangle = false;
    int frameID = 0;

    // часы
    uint64_t lastUs = sceKernelGetProcessTime();

    for (;;) {
        // ----- время -----
        uint64_t nowUs = sceKernelGetProcessTime();
        ll dt = (ll)(nowUs - lastUs);
        lastUs = nowUs;
        if (dt < 0) dt = 0;
        if (dt > 100000) dt = 100000;

        // ----- ввод -----
        OrbisPadData d;
        memset(&d, 0, sizeof(d));
        unsigned int btns = 0;
        if (scePadReadState(pad, &d) == 0) btns = d.buttons;
        bool btnCross = pressed(btns, ORBIS_PAD_BUTTON_CROSS, wasCross);
        bool btnCircle = pressed(btns, ORBIS_PAD_BUTTON_CIRCLE, wasCircle);
        bool btnSquare = pressed(btns, ORBIS_PAD_BUTTON_SQUARE, wasSquare);
        bool btnTriangle = pressed(btns, ORBIS_PAD_BUTTON_TRIANGLE, wasTriangle);

        // ----- логика -----
        if (!started) {
            if (btnCross && pressT == 0) pressT = 20;
            if (pressT > 0) {
                pressT--;
                if (pressT == 0) started = true;
            }
        } else {
            if (owned) {
                credits += incomeM * dt / MICRO;
                tickUs += dt;
                if (tickUs >= MICRO) {
                    tickUs -= MICRO;
                    int n = 2 + level;
                    if (n > 8) n = 8;
                    for (int i = 0; i < n; i++) spawnCoin(960, 440);
                    char tmp[16];
                    fmtTenths(tmp, sizeof(tmp), incomeM);
                    snprintf(popTxt, sizeof(popTxt), "+%s", tmp);
                    popX = 1290;
                    popY = 500;
                    popLife = 60;
                }
            }

            if (btnTriangle) {
                credits += BONUS * MICRO;
                hudFlash = 12;
                pop2Life = 40;
            }

            if (btnSquare) {
                if (owned) {
                    // уже куплено
                } else if (credits >= KIOSK_COST * MICRO) {
                    credits -= KIOSK_COST * MICRO;
                    owned = true;
                    flashL = 12;
                    appear = 30;
                } else {
                    deniedL = 12;
                }
            }

            if (btnCircle) {
                if (!owned || level >= MAX_LEVEL || credits < upCost * MICRO) {
                    deniedR = 12;
                } else {
                    credits -= upCost * MICRO;
                    incomeM = incomeM * 135 / 100;   // доход x1.35
                    upCost = upCost * 125 / 100;     // цена x1.25
                    level++;
                    flashR = 12;
                }
            }

            if (flashL > 0) flashL--;
            if (flashR > 0) flashR--;
            if (deniedL > 0) deniedL--;
            if (deniedR > 0) deniedR--;
            if (appear > 0) appear--;
            if (hudFlash > 0) hudFlash--;
        }

        // ----- рисование -----
        g_fb = (uint32_t *)scene->RawFB();

        if (!started) {
            rect(scene, 0, 0, W, H, bg);
            int t = (pressT > 0) ? 20 - pressT : 0;
            int depth = (t < 10) ? t : 20 - t;
            Color col = mixC(btn, dark, depth, 10);
            int bw = 600 - depth * 6;
            int bh = 200 - depth * 6;
            int cy = 500;
            rect(scene, W / 2 - bw / 2, cy - bh / 2, bw, bh, col);
            int sc = 14;
            drawCentered(scene, "START", W / 2, cy - 7 * sc / 2, sc, white);
            drawCentered(scene, "PRESS X", W / 2, 660, 6, white);
        } else {
            const int gy = 640;
            rect(scene, 0, 0, W, gy + 20, sky);

            // солнце и облака
            int glow = 96 + abs((frameID % 80) - 40) / 5;
            fillCircle(scene, 600, 170, glow, sunGlow);
            fillCircle(scene, 600, 170, 70, sun);
            int cloudY[3] = {120, 230, 90};
            for (int i = 0; i < 3; i++) {
                int cx0 = (frameID / 2 + i * 650) % (W + 400) - 200;
                fillCircle(scene, cx0, cloudY[i], 34, white);
                fillCircle(scene, cx0 + 40, cloudY[i] - 14, 44, white);
                fillCircle(scene, cx0 + 86, cloudY[i], 34, white);
            }

            // холмы, земля, дорожка
            fillCircle(scene, 260, gy, 120, hill);
            fillCircle(scene, 1620, gy, 160, hill);
            rect(scene, 0, gy, W, 140, grass);
            rect(scene, 0, gy + 80, W, 40, road);

            // киоск или пустой участок
            if (owned) drawKiosk(scene, 960, gy + appear * appear / 3, frameID);
            else drawLot(scene, 960, gy, frameID);

            // монетки
            for (int i = 0; i < 32; i++) {
                if (coins[i].life <= 0) continue;
                coins[i].x += coins[i].vx;
                coins[i].y += coins[i].vy;
                coins[i].life--;
                int t = (coins[i].life < 20) ? 20 - coins[i].life : 0;
                fillCircle(scene, coins[i].x, coins[i].y, 14, mixC(gold, sky, t, 20));
                fillCircle(scene, coins[i].x, coins[i].y, 9, mixC(goldD, sky, t, 20));
            }

            // всплывающий текст дохода
            if (popLife > 0) {
                int t = (popLife < 20) ? 20 - popLife : 0;
                drawCentered(scene, popTxt, popX, popY - (60 - popLife), 6, mixC(white, sky, t, 20));
                popLife--;
            }

            // нижняя панель с кнопками
            rect(scene, 0, 780, W, 300, panel);
            rect(scene, 0, 780, W, 6, mixC(panel, white, 1, 4));

            // кнопка 1: Limonade Ciosc (квадрат)
            Color lcol, ltxt;
            char l2buf[40];
            if (owned) {
                lcol = cTeal;
                ltxt = white;
                snprintf(l2buf, sizeof(l2buf), "OWNED");
            } else {
                bool can = credits >= KIOSK_COST * MICRO;
                lcol = can ? cGreen : cGreenDull;
                ltxt = can ? white : grayTxt;
                snprintf(l2buf, sizeof(l2buf), "COST %d", KIOSK_COST);
            }
            drawButton(scene, 120, 810, 810, 230, lcol, ltxt,
                       "LIMONADE CIOSC", l2buf, 3, flashL, deniedL);

            // кнопка 2: улучшение (круг)
            Color rcol, rtxt;
            char r2buf[48];
            bool upOk = owned && level < MAX_LEVEL && credits >= upCost * MICRO;
            rcol = upOk ? cOrange : cOrangeDull;
            rtxt = upOk ? white : grayTxt;
            if (!owned) snprintf(r2buf, sizeof(r2buf), "BUY KIOSK FIRST");
            else if (level >= MAX_LEVEL) snprintf(r2buf, sizeof(r2buf), "MAX LEVEL");
            else snprintf(r2buf, sizeof(r2buf), "COST %lld  LVL %d", upCost, level);
            drawButton(scene, 990, 810, 810, 230, rcol, rtxt,
                       "UPGRADE", r2buf, 2, flashR, deniedR);

            // HUD: кредиты справа сверху
            char cbuf[32];
            snprintf(cbuf, sizeof(cbuf), "%lld", credits / MICRO);
            int cw = textW(cbuf, 7);
            int boxW = 110 + cw + 40;
            int boxX = W - 30 - boxW;
            rect(scene, boxX, 20, boxW, 110, mixC(hudBox, gold, hudFlash, 24));
            fillCircle(scene, boxX + 55, 75, 30, gold);
            fillCircle(scene, boxX + 55, 75, 20, goldD);
            drawText(scene, "CREDITS", boxX + 110, 28, 3, grayTxt);
            drawText(scene, cbuf, boxX + 110, 62, 7, white);

            // всплывающее +5 под кредитами
            if (pop2Life > 0) {
                int t = (pop2Life < 15) ? 15 - pop2Life : 0;
                drawCentered(scene, "+5", boxX + boxW / 2, 150 - (40 - pop2Life), 6, mixC(gold, sky, t, 15));
                pop2Life--;
            }

            // HUD: доход слева сверху
            char itmp[16];
            char ibuf[40];
            fmtTenths(itmp, sizeof(itmp), owned ? incomeM : 0);
            snprintf(ibuf, sizeof(ibuf), "INCOME %s/SEC", itmp);
            int iw = textW(ibuf, 4);
            rect(scene, 30, 20, iw + 60, 70, hudBox);
            drawText(scene, ibuf, 60, 41, 4, white);

<<<<<<< main
            // подсказка: значок треугольника и +5 CREDITS
            int gx = W / 2 - 120;
            drawPadButton(scene, 1, gx + 24, 56, 24, 2);
            drawText(scene, "+5 CREDITS", gx + 62, 46, 3, hudBox);
=======
            // подсказка по Triangle
            drawCentered(scene, "TRIANGLE: +5 CREDITS", W / 2, 35, 3, hudBox);
>>>>>>> origin/main
        }

        scene->SubmitFlip(frameID);
        scene->FrameWait(frameID);
        scene->FrameBufferSwap();
        frameID++;
    }
}
