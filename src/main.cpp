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

static const uint8_t G_S[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
static const uint8_t G_T[7] = {0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
static const uint8_t G_A[7] = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
static const uint8_t G_R[7] = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
static const uint8_t G_0[7] = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
static const uint8_t G_P[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
static const uint8_t G_E[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
static const uint8_t G_X[7] = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};

static const uint8_t *glyph(char c) {
    switch (c) {
        case 'S': return G_S; case 'T': return G_T; case 'A': return G_A;
        case 'R': return G_R; case '0': return G_0; case 'P': return G_P;
        case 'E': return G_E; case 'X': return G_X;
    }
    return NULL;
}

static void drawChar(Scene2D *s, char c, int x, int y, int sc, Color col) {
    const uint8_t *g = glyph(c);
    if (!g) return;
    for (int r = 0; r < 7; r++)
        for (int k = 0; k < 5; k++)
            if (g[r] & (1 << (4 - k)))
                s->DrawRectangle(x + k * sc, y + r * sc, sc, sc, col);
}

static int textWidth(const char *t, int sc) { return (int)strlen(t) * 6 * sc - sc; }

static void drawText(Scene2D *s, const char *t, int x, int y, int sc, Color col) {
    for (; *t; ++t) { drawChar(s, *t, x, y, sc, col); x += 6 * sc; }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    DEBUGLOG << "Start Zero: init";

    OrbisUserServiceInitializeParams up;
    up.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&up);
    int userId = 0;
    sceUserServiceGetInitialUser(&userId);
    scePadInit();
    int pad = scePadOpen(userId, 0, 0, NULL);
    DEBUGLOG << "pad handle " << pad;

    Scene2D *scene = new Scene2D(W, H, 4);
    if (!scene->Init(0xC000000, 2)) {
        DEBUGLOG << "Scene2D init failed";
        for (;;) {}
    }

    Color bg = {20, 20, 40};
    Color btn = {40, 160, 80};
    Color white = {255, 255, 255};
    bool started = false;
    int frameID = 0;

    for (;;) {
        OrbisPadData d;
        memset(&d, 0, sizeof(d));
        if (scePadReadState(pad, &d) == 0 && (d.buttons & ORBIS_PAD_BUTTON_CROSS))
            started = true;

        scene->FrameBufferFill(bg);
        if (!started) {
            int bw = 600, bh = 200, bx = (W - bw) / 2, by = 400;
            scene->DrawRectangle(bx, by, bw, bh, btn);
            int sc = 14;
            drawText(scene, "START", bx + (bw - textWidth("START", sc)) / 2, by + (bh - 7 * sc) / 2, sc, white);
            drawText(scene, "PRESS X", (W - textWidth("PRESS X", 6)) / 2, by + bh + 60, 6, white);
        } else {
            int sc = 40;
            drawText(scene, "0", (W - textWidth("0", sc)) / 2, (H - 7 * sc) / 2, sc, white);
        }
        scene->SubmitFlip(frameID);
        scene->FrameWait(frameID);
        scene->FrameBufferSwap();
        frameID++;
    }
}
