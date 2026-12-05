#include "render.hpp"

#include "game.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// All sizes and positions below are written in reference pixels (the 720 line layout) and turned
// into real pixels with L.u() / L.f() - see config.hpp. Text sizes are the reference size step
// times L.S.

static void fillSquare(SDL_Renderer* r, int cx, int cy, int half) {
    SDL_Rect sq = {cx - half, cy - half, 2 * half + 1, 2 * half + 1};
    SDL_RenderFillRect(r, &sq);
}

// ---------------------------------------------------------------- title screen
static void drawMenu(SDL_Renderer* r) {
    const float S = L.S;

    // dim the background picture a bit so the text stays readable
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 10, 10, 20, 205);
    SDL_Rect all = {0, 0, L.fieldW, L.fieldH};
    SDL_RenderFillRect(r, &all);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);

    std::string title = "ACHTUNG, DIE KURVE!";
    int titleX = (L.fieldW - textWidth(title, 6 * S)) / 2;
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);                 // drop shadow
    drawText(r, title, titleX + L.u(3), L.u(25), 6 * S);
    drawTextRainbow(r, title, titleX, L.u(22), 6 * S);       // rainbow-gradient title

    // The controls of every player, written to the left of that player's score
    // (the scores themselves are drawn in the sidebar by drawSidebar).
    static const char* KEYS[MAX_PLAYERS] = {"LEFT / RIGHT ARROW", "A / D", "J / L",
                                            "KEYPAD 4 / KEYPAD 6", "Z / X", "9 / 0"};
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        const Player& p = g_players[i];
        int y = L.rowY(i);
        std::string l1 = "P" + std::to_string(i + 1) + "  " + KEYS[i];
        std::string l2 = "OR CONTROLLER " + std::to_string(i + 1) + " D-PAD";
        SDL_SetRenderDrawColor(r, p.color.r, p.color.g, p.color.b, 255);   // never dimmed
        drawText(r, l1, L.fieldW - L.u(32) - textWidth(l1, 3 * S), y + L.u(22), 3 * S);
        SDL_SetRenderDrawColor(r, 150, 150, 150, 255);
        drawText(r, l2, L.fieldW - L.u(32) - textWidth(l2, 2 * S), y + L.u(50), 2 * S);
    }

    // short explanation on the left (ty runs in reference pixels)
    float ty = 100;
    auto put = [&](const std::string& text, int scale, Uint8 c) {
        SDL_SetRenderDrawColor(r, c, c, c, 255);
        drawText(r, text, L.u(30), L.u(ty), scale * S);
        ty += scale * 10;
    };
    put("HOW TO JOIN", 3, 255);
    ty += 4;
    put("PRESS LEFT OR RIGHT", 2, 210);
    put("ON YOUR CONTROLS TO", 2, 210);
    put("COLOR YOUR NUMBERS.", 2, 210);
    put("BOTH COLORED = YOU", 2, 210);
    put("ARE IN THE GAME.", 2, 210);
    put("PRESS AGAIN TO UNDO.", 2, 210);
    ty += 14;
    put("UP / DOWN (OR D-PAD):", 2, 255);
    put("ADD / REMOVE CPU", 2, 255);
    put("OPPONENTS. PRESS YOUR", 2, 210);
    put("OWN KEYS TO TAKE OVER.", 2, 210);
    ty += 14;
    put("SPACE OR ANY FIRE", 2, 255);
    put("BUTTON STARTS THE GAME", 2, 255);
    put("WITH AT LEAST 2 PLAYERS.", 2, 255);
    ty += 14;
#ifndef __vita__                                    // (no keyboard on the PS Vita)
    put("F11 = FULLSCREEN", 2, 180);
    put("ESC = QUIT", 2, 180);
    ty += 14;
#endif
    put("BACKGROUND SPEED:", 2, 180);
    put(DARK_IS_SLOW ? "DARK = SLOW, LIGHT = FAST" : "DARK = FAST, LIGHT = SLOW", 2, 180);
    for (int i = 0; i < 28; ++i) {                  // legend bar from dark to light
        Uint8 g = (Uint8)(BG_MIN_GRAY + i * (BG_MAX_GRAY - BG_MIN_GRAY) / 27);
        SDL_SetRenderDrawColor(r, g, g, g, 255);
        int x0 = L.u((float)(30 + i * 10)), x1 = L.u((float)(30 + (i + 1) * 10));
        SDL_Rect seg = {x0, L.u(ty + 4), x1 - x0, L.u(12)};
        SDL_RenderFillRect(r, &seg);
    }

    int n = joinedCount();
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    drawText(r, "PLAYERS IN: " + std::to_string(n), L.u(30), L.fieldH - L.u(110), 3 * S);
    if (n < 2) {
        SDL_SetRenderDrawColor(r, 255, 170, 60, 255);
        drawText(r, "NEED AT LEAST 2 PLAYERS.", L.u(30), L.fieldH - L.u(76), 2 * S);
    }
}

// ---------------------------------------------------------------- arena frame
// The frame around the arena: L.border one-pixel rings from the outer edge inwards, in
// several greys - a dark outer edge rising to a bright inner edge (a raised pedestal).
// The 14 greys of the 720 line layout are stretched (or squeezed) over the real thickness.
static void drawArenaBorder(SDL_Renderer* r) {
    static const Uint8 RING[REF_BORDER_W] = {32, 50, 62, 73, 83, 92, 102, 111,
                                             122, 134, 146, 161, 180, 166};
    const int n = L.border;
    for (int d = 0; d < n; ++d) {
        const float pos = n > 1 ? d * (float)(REF_BORDER_W - 1) / (float)(n - 1) : 0.0f;
        const int i0 = std::min((int)pos, REF_BORDER_W - 1);
        const int i1 = std::min(i0 + 1, REF_BORDER_W - 1);
        const float fr = pos - i0;
        const Uint8 g = (Uint8)std::lround(RING[i0] + (RING[i1] - RING[i0]) * fr);
        SDL_SetRenderDrawColor(r, g, g, g, 255);
        SDL_Rect ring = {d, d, L.fieldW - 2 * d, L.fieldH - 2 * d};
        SDL_RenderDrawRect(r, &ring);
    }
}

// ---------------------------------------------------------------- score column
// Thick vertical bar at the right edge: the share of rounds each player has won as the last
// survivor, one colour band per player, the biggest share on top (like the Amiga original).
static void drawWinBar(SDL_Renderer* r) {
    const int bw = L.u(40), by = L.u(16);
    const int bx = L.winW - L.u(16) - bw, bh = L.fieldH - 2 * by;
    // widths of the frame's two grey edges (4 and 2 pixels at 720 lines, at least one pixel each)
    const int e1 = std::max(1, L.u(2)), e2 = std::max(e1 + 1, L.u(4));
    int total = 0;
    int order[MAX_PLAYERS], n = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (g_players[i].inGame && g_players[i].wins > 0) { order[n++] = i; total += g_players[i].wins; }
    // largest on top; equal shares keep player order
    for (int a = 1; a < n; ++a)
        for (int b = a; b > 0 && g_players[order[b]].wins > g_players[order[b - 1]].wins; --b)
            std::swap(order[b], order[b - 1]);

    SDL_Rect frame = {bx - e2, by - e2, bw + 2 * e2, bh + 2 * e2};
    SDL_SetRenderDrawColor(r, 96, 96, 96, 255);
    SDL_RenderFillRect(r, &frame);
    SDL_Rect inner = {bx - e1, by - e1, bw + 2 * e1, bh + 2 * e1};
    SDL_SetRenderDrawColor(r, 150, 150, 150, 255);
    SDL_RenderFillRect(r, &inner);
    SDL_Rect back = {bx, by, bw, bh};
    SDL_SetRenderDrawColor(r, 48, 48, 50, 255);
    SDL_RenderFillRect(r, &back);

    int acc = 0;
    for (int k = 0; k < n; ++k) {
        acc += g_players[order[k]].wins;
        int y0 = by + (k == 0 ? 0 : (int)((long long)bh * (acc - g_players[order[k]].wins) / total));
        int y1 = by + (int)((long long)bh * acc / total);
        const SDL_Color& c = g_players[order[k]].color;
        SDL_Rect seg = {bx, y0, bw, y1 - y0};
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
        SDL_RenderFillRect(r, &seg);
    }
}

// Score column on the right. Every player has a grey panel with the score inside.
// Title screen: two grey digits per player that turn player-coloured when the player
// activates them. In the game: the real score, drawn in the player's colour.
static void drawSidebar(SDL_Renderer* r) {
    const float S = L.S;
    const bool menu = (g_state == MENU);
    const SDL_Color grey = {115, 115, 115, 255};
    const int panelH = L.panelH, panelW = L.panelW;
    const int px = L.panelX();                      // centred between the arena and the win bar
    // widths of the panel's light and mid-grey edges (2 and 4 pixels at 720 lines)
    const int e1 = std::max(1, L.u(2)), e2 = std::max(e1 + 1, L.u(4));

    for (int i = 0; i < MAX_PLAYERS; ++i) {
        const Player& p = g_players[i];
        if (!menu && !p.inGame) continue;
        int y = L.rowY(i);

        // grey panel: light outer edge, mid-grey inner edge, dark fill
        SDL_Rect outer = {px, y, panelW, panelH};
        SDL_Rect mid = {px + e1, y + e1, panelW - 2 * e1, panelH - 2 * e1};
        SDL_Rect fill = {px + e2, y + e2, panelW - 2 * e2, panelH - 2 * e2};
        SDL_SetRenderDrawColor(r, 96, 96, 96, 255);
        SDL_RenderFillRect(r, &outer);
        SDL_SetRenderDrawColor(r, 150, 150, 150, 255);
        SDL_RenderFillRect(r, &mid);
        SDL_SetRenderDrawColor(r, 48, 48, 50, 255);
        SDL_RenderFillRect(r, &fill);

        if (p.cpu) {                            // "CPU" next to the numbers of a computer player
            SDL_SetRenderDrawColor(r, p.color.r, p.color.g, p.color.b, 255);
            drawText(r, "CPU", px + panelW + L.u(8), y + (panelH - L.u(14)) / 2, 2 * S);
        }

        int ty = y + L.panelPad;
        if (menu) {
            int tx = px + (panelW - textWidth("00", L.scoreScale)) / 2;
            SDL_Color cl = (p.joinLeft || p.cpu) ? p.color : grey;
            SDL_Color cr = (p.joinRight || p.cpu) ? p.color : grey;
            SDL_SetRenderDrawColor(r, cl.r, cl.g, cl.b, 255);
            drawText(r, "0", tx, ty, L.scoreScale);
            SDL_SetRenderDrawColor(r, cr.r, cr.g, cr.b, 255);
            drawText(r, "0", tx + glyphAdvancePx('0', L.scoreScale), ty, L.scoreScale);
        } else {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%02d", std::min(p.score, 99));
            int tx = px + (panelW - textWidth(buf, L.scoreScale)) / 2;
            SDL_SetRenderDrawColor(r, p.color.r, p.color.g, p.color.b, 255);
            drawText(r, buf, tx, ty, L.scoreScale);
        }
    }

    if (!menu) drawWinBar(r);

    // target score at the top of the column
    if (!menu) {
        std::string num = std::to_string(targetScore());
        SDL_SetRenderDrawColor(r, 160, 160, 160, 255);
        drawText(r, "TARGET", px + (panelW - textWidth("TARGET", 2 * S)) / 2, L.u(12), 2 * S);
        drawText(r, num, px + (panelW - textWidth(num, 5 * S)) / 2, L.u(32), 5 * S);
    }
}

// ---------------------------------------------------------------- one frame
void render(SDL_Renderer* r, SDL_Texture* field) {
    SDL_SetRenderDrawColor(r, 30, 30, 40, 255);
    SDL_RenderClear(r);

    SDL_Rect dst = {0, 0, L.fieldW, L.fieldH};
    SDL_RenderCopy(r, field, nullptr, &dst);

    if (g_state == MENU) {
        drawMenu(r);
    } else {
        // squares (same colour as their trails) of ALL players in the game: crashed players
        // keep their square where they died until the next round; in READY state also an arrow line
        for (int i = 0; i < MAX_PLAYERS; ++i) {
            const Player& p = g_players[i];
            if (!p.inGame) continue;
            SDL_SetRenderDrawColor(r, p.color.r, p.color.g, p.color.b, 255);  // same colour as the trail
            fillSquare(r, (int)std::lround(p.x), (int)std::lround(p.y), L.radiusI);
            if (g_state == READY) {
                const float len = L.f(30.0f);
                SDL_RenderDrawLine(r, (int)p.x, (int)p.y, (int)(p.x + std::cos(p.angle) * len),
                                   (int)(p.y + std::sin(p.angle) * len));
            }
        }
    }

    drawArenaBorder(r);
    drawSidebar(r);
    if (g_state == MATCH_OVER) drawCoin(r);
    SDL_RenderPresent(r);
}
