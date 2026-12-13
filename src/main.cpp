#include <sstream>
#include <iostream>
#include <stdio.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include "graphics.h"
#include "log.h"

std::stringstream debugLogStream;

#define W 1920
#define H 1080

static const char *CHARSET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:- ";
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
 {0x00,0x00,0x00,0x00,0x00,0x00,0x00}
};

static int isqrt(int n) { int r = 0; while ((r + 1) * (r + 1) <= n) r++; return r; }

static void roundRect(Scene2D *s, int x, int y, int w, int h, int r, Color c) {
    for (int dy = 0; dy < h; dy++) {
        int inset = 0, dc = 0;
        if (dy < r) dc = r - dy;
        else if (dy >= h - r) dc = dy - (h - r) + 1;
        if (dc > 0) inset = r - isqrt(r * r - dc * dc);
        s->DrawRectangle(x + inset, y + dy, w - 2 * inset, 1, c);
    }
}

static int textW(const char *t, int sc) { return (int)strlen(t) * 6 * sc - sc; }

static void drawText(Scene2D *s, const char *t, int x, int y, int sc, Color col) {
    for (; *t; ++t, x += 6 * sc) {
        const char *p = strchr(CHARSET, *t);
        if (!p) continue;
        const uint8_t *g = FONT[p - CHARSET];
        for (int r = 0; r < 7; r++)
            for (int k = 0; k < 5; k++)
                if (g[r] & (1 << (4 - k)))
                    s->DrawRectangle(x + k * sc, y + r * sc, sc, sc, col);
    }
}

static void drawCentered(Scene2D *s, const char *t, int cx, int y, int sc, Color col) {
    drawText(s, t, cx - textW(t, sc) / 2, y, sc, col);
}

static void triangleRight(Scene2D *s, int x, int y, int w, int h, Color c) {
    for (int i = 0; i < w; i++) {
        int ph = (w - i) * h / w;
        s->DrawRectangle(x + i, y + (h - ph) / 2, 1, ph, c);
    }
}

static bool pressed(unsigned int buttons, unsigned int mask, bool &was) {
    bool now = (buttons & mask) != 0;
    bool edge = now && !was;
    was = now;
    return edge;
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    DEBUGLOG << "Start Zero HUD: init";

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

    Color bg = {10, 10, 12};
    Color card = {28, 28, 30};
    Color white = {255, 255, 255};
    Color gray = {140, 140, 146};
    Color blue = {47, 103, 206};
    Color blueDark = {28, 66, 140};

    int counter = 0;
    bool started = false;
    bool wasDown = false;
    bool wasCircle = false;
    bool wasSquare = false;
    int frameID = 0;

    for (;;) {
        OrbisPadData d;
        memset(&d, 0, sizeof(d));
        bool isDown = false;
        if (scePadReadState(pad, &d) == 0 && (d.buttons & ORBIS_PAD_BUTTON_CROSS))
            isDown = true;
        bool circle = pressed(d.buttons, ORBIS_PAD_BUTTON_CIRCLE, wasCircle);
        bool square = pressed(d.buttons, ORBIS_PAD_BUTTON_SQUARE, wasSquare);
        if (started && circle) counter = 0;
        if (started && square) counter--;

        if (isDown && !wasDown) {
            if (!started) started = true;
            else counter++;
        }
        wasDown = isDown;

        scene->FrameBufferFill(bg);

        int cardX = 360, cardY = 140, cardW = 1200, cardH = 800, cx = W / 2;
        roundRect(scene, cardX, cardY, cardW, cardH, 40, card);

        drawCentered(scene, "MY PS4 APP", cx, 210, 12, white);
        drawCentered(scene, "HOME BREW APPLICATION", cx, 330, 5, gray);

        int bx = cardX + 60, by = 425, bw = cardW - 120, bh = 190;
        roundRect(scene, bx, by, bw, bh, 28, started ? blueDark : blue);
        int sc = 12, triW = 70, triH = 84, gap = 40;
        int total = triW + gap + textW("START", sc);
        int sx = cx - total / 2;
        triangleRight(scene, sx, by + (bh - triH) / 2, triW, triH, white);
        drawText(scene, "START", sx + triW + gap, by + (bh - 7 * sc) / 2, sc, white);

        drawCentered(scene, "AFTER PRESS:", cx, 685, 5, gray);
        char num[16];
        if (started) snprintf(num, sizeof(num), "%d", counter);
        else snprintf(num, sizeof(num), "-");
        drawCentered(scene, num, cx, 750, 18, white);
        drawCentered(scene, "PRESS X", cx, 985, 5, gray);

        scene->SubmitFlip(frameID);
        scene->FrameWait(frameID);
        scene->FrameBufferSwap();
        frameID++;
    }
}
