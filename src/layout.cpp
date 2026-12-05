#include "config.hpp"

#include <algorithm>
#include <cstdio>

Layout L;

void layoutInit(int w, int h) {
    if (h < 240) h = REF_H;
    float S = h / (float)REF_H;
    int fieldW = (int)std::lround(h * 4.0 / 3.0);
    if (w - fieldW < (int)std::lround(200.0f * S)) {          // no room for the score column
        std::fprintf(stderr, "Screen size %dx%d is too narrow - using %dx%d\n", w, h, REF_W, REF_H);
        w = REF_W;
        h = REF_H;
        S = 1.0f;
        fieldW = 960;
    }
    L.winW = w;
    L.winH = h;
    L.S = S;
    L.fieldW = fieldW;
    L.fieldH = h;
    L.sidebarW = w - fieldW;
    L.bgW = fieldW * BG_SCALE;
    L.bgH = L.fieldH * BG_SCALE;

    L.border = std::max(2, L.u((float)REF_BORDER_W));
    L.radiusI = std::max(1, L.u((float)REF_RADIUS));
    L.radius = (float)L.radiusI;
    L.baseSpeed = REF_BASE_SPEED * S;
    L.panelW = L.u((float)REF_PANEL_W);
    L.panelPad = L.u((float)REF_PANEL_PAD);
    L.scoreScale = REF_SCORE_SCALE * S;
    L.panelH = L.u(7.0f * REF_SCORE_SCALE) + 2 * L.panelPad;
}
