// The winner's coin.
#include "render.hpp"

#include "game.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------- winner's coin
// When somebody wins the match, a round golden coin with an embossed "1" flies in from the
// bottom of the screen and stops left of the winner's score panel. The coin only moves - it
// never rotates or changes size - so the "1" always stays readable. It is drawn once into a
// texture (larger than it is shown, so it comes out smooth) from gradient-filled shapes.
static SDL_Texture* g_coinTex = nullptr;
static const int COIN_TEX = 256;           // texture size
static const float REF_COIN_SIZE = 96;     // size on screen at 720 lines

static SDL_Color lerpColor(SDL_Color a, SDL_Color b, float t) {
    auto m = [t](int x, int y) { return (Uint8)std::max(0, std::min(255, (int)(x + (y - x) * t))); };
    SDL_Color o = {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
    return o;
}

// filled ellipse, centre colour -> edge colour
static void geoEllipse(SDL_Renderer* r, float cx, float cy, float rx, float ry, SDL_Color cc, SDL_Color ce) {
    const int N = 64;
    SDL_Vertex v[N + 2];
    int idx[N * 3];
    v[0].position.x = cx; v[0].position.y = cy; v[0].color = cc; v[0].tex_coord.x = v[0].tex_coord.y = 0;
    for (int i = 0; i <= N; ++i) {
        float a = 6.2831853f * i / N;
        v[i + 1].position.x = cx + std::cos(a) * rx;
        v[i + 1].position.y = cy + std::sin(a) * ry;
        v[i + 1].color = ce;
        v[i + 1].tex_coord.x = v[i + 1].tex_coord.y = 0;
    }
    for (int i = 0; i < N; ++i) { idx[i * 3] = 0; idx[i * 3 + 1] = i + 1; idx[i * 3 + 2] = i + 2; }
    SDL_RenderGeometry(r, nullptr, v, N + 2, idx, N * 3);
}

// A ring between two radii, lit from the upper left. bevel = +1: a slope facing outwards
// (bright where it faces the light); -1: a slope facing inwards (bright on the far side).
static void geoRing(SDL_Renderer* r, float cx, float cy, float rin, float rout,
                    SDL_Color lightC, SDL_Color darkC, float bevel) {
    const int N = 96;
    SDL_Vertex v[(N + 1) * 2];
    int idx[N * 6];
    for (int i = 0; i <= N; ++i) {
        float a = 6.2831853f * i / N, nx = std::cos(a), ny = std::sin(a);
        float lit = 0.5f + 0.5f * bevel * (-0.7071f * nx - 0.7071f * ny);
        SDL_Color c = lerpColor(darkC, lightC, lit);
        v[i * 2].position.x = cx + nx * rout; v[i * 2].position.y = cy + ny * rout;
        v[i * 2 + 1].position.x = cx + nx * rin; v[i * 2 + 1].position.y = cy + ny * rin;
        v[i * 2].color = v[i * 2 + 1].color = c;
        v[i * 2].tex_coord.x = v[i * 2].tex_coord.y = v[i * 2 + 1].tex_coord.x = v[i * 2 + 1].tex_coord.y = 0;
    }
    for (int i = 0; i < N; ++i) {
        int a = i * 2, b = i * 2 + 1, c = i * 2 + 2, d = i * 2 + 3;
        int* p = idx + i * 6;
        p[0] = a; p[1] = b; p[2] = c; p[3] = b; p[4] = d; p[5] = c;
    }
    SDL_RenderGeometry(r, nullptr, v, (N + 1) * 2, idx, N * 6);
}

static void createCoinTexture(SDL_Renderer* r) {
    g_coinTex = SDL_CreateTexture(r, g_texFormat, SDL_TEXTUREACCESS_TARGET, COIN_TEX, COIN_TEX);
    if (!g_coinTex) return;
    SDL_SetTextureBlendMode(g_coinTex, SDL_BLENDMODE_BLEND);
    SDL_Texture* prevTarget = SDL_GetRenderTarget(r);
    SDL_SetRenderTarget(r, g_coinTex);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);

    const float R = COIN_TEX / 2.0f, u = R / 100.0f, cx = R, cy = R;     // u: one "percent" of the radius
    const SDL_Color hiGold = {255, 228, 125, 255}, midGold = {196, 146, 30, 255},
                    darkGold = {112, 70, 8, 255};

    geoEllipse(r, cx, cy, 98 * u, 98 * u, darkGold, darkGold);                           // outer edge
    geoRing(r, cx, cy, 90 * u, 98 * u, hiGold, darkGold, +1);                            // raised rim: outer slope
    geoRing(r, cx, cy, 82 * u, 90.3f * u, SDL_Color{236, 188, 62, 255}, midGold, +1);    // rim top
    // fine ridges around the rim
    {
        const int TICKS = 90;
        for (int i = 0; i < TICKS; ++i) {
            float a = 6.2831853f * i / TICKS, da = 6.2831853f / TICKS * 0.28f;
            float r0 = 83.5f * u, r1 = 88.5f * u;
            SDL_FPoint q[4] = {{cx + std::cos(a - da) * r0, cy + std::sin(a - da) * r0},
                               {cx + std::cos(a + da) * r0, cy + std::sin(a + da) * r0},
                               {cx + std::cos(a + da) * r1, cy + std::sin(a + da) * r1},
                               {cx + std::cos(a - da) * r1, cy + std::sin(a - da) * r1}};
            float lit = 0.5f + 0.5f * (-0.7071f * std::cos(a) - 0.7071f * std::sin(a));
            SDL_Color c = lerpColor(SDL_Color{120, 78, 10, 255}, SDL_Color{176, 128, 28, 255}, lit);
            SDL_Vertex v[4];
            for (int k = 0; k < 4; ++k) { v[k].position = q[k]; v[k].color = c; v[k].tex_coord.x = v[k].tex_coord.y = 0; }
            static const int qi[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(r, nullptr, v, 4, qi, 6);
        }
    }
    geoRing(r, cx, cy, 75 * u, 82.3f * u, SDL_Color{250, 214, 100, 255}, darkGold, -1);  // inner slope down to the face
    geoEllipse(r, cx, cy, 75.3f * u, 75.3f * u, SDL_Color{238, 192, 64, 255}, SDL_Color{208, 158, 38, 255});   // the face

    // soft highlight on the upper left of the face
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    geoEllipse(r, cx - 24 * u, cy - 28 * u, 40 * u, 28 * u, SDL_Color{255, 244, 190, 80}, SDL_Color{255, 244, 190, 0});

    // the embossed "1": a raised digit - bright edge towards the light, dark edge away from it
    const int sc = std::max(2, (int)std::lround(0.82f * R / 7.0f));
    const int tw = textWidth("1", sc);
    const int tx = (int)(cx - tw / 2.0f), ty = (int)(cy - 7 * sc / 2.0f);
    const int d = std::max(2, (int)(2.2f * u));
    SDL_SetRenderDrawColor(r, 78, 46, 4, 255);                                           // shadow side
    drawText(r, "1", tx + d * 2, ty + d * 2, sc);
    drawText(r, "1", tx + d, ty + d, sc);
    SDL_SetRenderDrawColor(r, 255, 244, 176, 255);                                       // lit side
    drawText(r, "1", tx - d, ty - d, sc);
    SDL_SetRenderDrawColor(r, 240, 194, 66, 255);                                        // the raised top
    drawText(r, "1", tx, ty, sc);

    SDL_SetRenderTarget(r, prevTarget);
}

void drawCoin(SDL_Renderer* r) {
    if (g_winner < 0) return;
    if (!g_coinTex) createCoinTexture(r);
    if (!g_coinTex) return;

    const float tSec = (SDL_GetTicks() - g_winTime) / 1000.0f;
    const float t = std::min(1.0f, tSec / 1.6f);
    const float e = 1.0f - std::pow(1.0f - t, 3.0f);                // smooth: fast at first, gently settling

    const float COIN_SIZE = L.f(REF_COIN_SIZE);
    const int panelH = L.panelH;
    const int px = L.panelX();                                      // same as the score panels
    float endX = px - L.f(10) - COIN_SIZE / 2;                      // stops to the left of the winner's panel
    float endY = L.rowY(g_winner) + panelH / 2.0f;
    endY = std::max(L.f(16) + COIN_SIZE / 2, std::min((float)L.fieldH - L.f(16) - COIN_SIZE / 2, endY));
    const float startX = endX - L.f(150), startY = L.fieldH + COIN_SIZE;   // below the bottom edge of the screen

    // pure translation: only the position changes - no rotation, no scaling
    const float cx = startX + (endX - startX) * e;
    const float cy = startY + (endY - startY) * e;
    SDL_Rect dst = {(int)std::lround(cx - COIN_SIZE / 2), (int)std::lround(cy - COIN_SIZE / 2),
                    (int)COIN_SIZE, (int)COIN_SIZE};
    SDL_RenderCopy(r, g_coinTex, nullptr, &dst);

    if (t >= 1.0f) {                                                // twinkling sparkles once it has landed
        static const float off[6][2] = {{-44, -46}, {46, -50}, {-52, 6}, {50, 22}, {-26, 56}, {34, -14}};
        const float S = L.S;
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        for (int k = 0; k < 6; ++k) {
            float a = std::sin(tSec * 4.0f + k * 1.9f);
            if (a <= 0) continue;
            int sx = (int)(cx + off[k][0] * S), sy = (int)(cy + off[k][1] * S), len = (int)((3 + 11 * a) * S);
            SDL_SetRenderDrawColor(r, 255, 240, 160, (Uint8)(255 * a));
            SDL_RenderDrawLine(r, sx - len, sy, sx + len, sy);
            SDL_RenderDrawLine(r, sx, sy - len, sx, sy + len);
            SDL_RenderDrawLine(r, sx - len / 2, sy - len / 2, sx + len / 2, sy + len / 2);
            SDL_RenderDrawLine(r, sx - len / 2, sy + len / 2, sx + len / 2, sy - len / 2);
        }
    }
}


// Draws the coin texture once, at start-up (needs the font).
void initCoin(SDL_Renderer* r) {
    if (!g_coinTex) createCoinTexture(r);
}

void freeCoin() {
    if (g_coinTex) SDL_DestroyTexture(g_coinTex);
    g_coinTex = nullptr;
}
