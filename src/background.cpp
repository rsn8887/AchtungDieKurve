#include "game.hpp"

#include <algorithm>
#include <cmath>

// ---- grayscale background -------------------------------------------------
// A grid of random values that is smoothly interpolated ("value noise").
struct Lattice {
    int cell, w, h;
    std::vector<float> v;
    explicit Lattice(int c) : cell(c), w(L.bgW / c + 2), h(L.bgH / c + 2), v(w * h) {
        for (size_t i = 0; i < v.size(); ++i) v[i] = frand(0.0f, 1.0f);
    }
    static float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
};

// Adds weight * (the interpolated lattice value) to every pixel of val. The interpolation factors
// of a column / row are the same for the whole row / column, so they are worked out once.
static void addLayer(std::vector<float>& val, const Lattice& lat, float weight) {
    const int W = L.bgW, H = L.bgH, cell = lat.cell;
    std::vector<int> gx(W);
    std::vector<float> tx(W);
    for (int x = 0; x < W; ++x) {
        gx[x] = x / cell;
        tx[x] = Lattice::smooth((x % cell) / (float)cell);
    }
    for (int y = 0; y < H; ++y) {
        const int gy = y / cell;
        const float ty = Lattice::smooth((y % cell) / (float)cell);
        const float* row0 = &lat.v[gy * lat.w];
        const float* row1 = &lat.v[(gy + 1) * lat.w];
        float* out = &val[y * W];
        for (int x = 0; x < W; ++x) {
            const float a = row0[gx[x]], b = row0[gx[x] + 1];
            const float c = row1[gx[x]], d = row1[gx[x] + 1];
            const float t = tx[x];
            out[x] += weight * ((a + (b - a) * t) * (1.0f - ty) + (c + (d - c) * t) * ty);
        }
    }
}

// Builds a new random gray picture (bgW x bgH pixels) and uploads it.
// Eight layers of noise, from coarse blobs down to features of only a few pixels,
// give a lot of detail. Histogram equalisation spreads the values evenly over
// BG_MIN_GRAY..BG_MAX_GRAY (strong contrast), and optional posterising makes crisp steps.
void generateBackground() {
    const int LAYERS = 8;
    std::vector<float> val(L.bgW * L.bgH, 0.0f);
    float weight = 1.0f;
    for (int layer = 0; layer < LAYERS; ++layer) {
        // 400, 200, 100, ... 3 pixels at the 720 line layout; smaller on smaller screens
        int cell = std::max(3, L.u(200.0f * BG_SCALE) >> layer);
        Lattice lat(cell);
        addLayer(val, lat, weight);
        weight *= DETAIL;                                     // how strongly finer layers count
    }

    // histogram equalisation: every value becomes its rank (0..1) among all pixels
    float lo = val[0], hi = val[0];
    for (size_t i = 1; i < val.size(); ++i) {
        lo = std::min(lo, val[i]);
        hi = std::max(hi, val[i]);
    }
    const int BINS = 8192;
    std::vector<float> cdf(BINS, 0.0f);
    std::vector<uint32_t> pixels(val.size());     // first the bin of every pixel, then its final colour
    for (size_t i = 0; i < val.size(); ++i) {
        pixels[i] = (uint32_t)((val[i] - lo) / (hi - lo) * (BINS - 1) + 0.5f);
        cdf[pixels[i]] += 1.0f;
    }
    float run = 0.0f;
    for (int b = 0; b < BINS; ++b) {
        run += cdf[b];
        cdf[b] = run / (float)val.size();
    }
    const float first = cdf[0];

    for (size_t i = 0; i < val.size(); ++i) {
        float n = (cdf[pixels[i]] - first) / (1.0f - first);   // 0..1, evenly distributed
        if (GRAY_LEVELS > 1) n = std::floor(n * (GRAY_LEVELS - 1) + 0.5f) / (GRAY_LEVELS - 1);
        uint32_t gray = BG_MIN_GRAY + (uint32_t)(n * (BG_MAX_GRAY - BG_MIN_GRAY) + 0.5f);
        g_bg[i] = (uint8_t)gray;
        // (grey, so ARGB8888 and ABGR8888 are the same; RGBA8888 has the alpha at the other end)
        pixels[i] = g_texFormat == SDL_PIXELFORMAT_RGBA8888 ? ((gray << 24) | (gray << 16) | (gray << 8) | 0xFFu)
                                                           : (0xFF000000u | (gray << 16) | (gray << 8) | gray);
    }
    SDL_UpdateTexture(g_bgTex, nullptr, pixels.data(), L.bgW * (int)sizeof(uint32_t));
}

// Speed (pixels per tick) at a position, depending on the background brightness.
float speedAt(float x, float y) {
    int ix = std::min(std::max((int)(x * BG_SCALE), 0), L.bgW - 1);
    int iy = std::min(std::max((int)(y * BG_SCALE), 0), L.bgH - 1);
    float t = (g_bg[iy * L.bgW + ix] - BG_MIN_GRAY) / (float)(BG_MAX_GRAY - BG_MIN_GRAY);  // 0 = darkest, 1 = lightest
    if (!DARK_IS_SLOW) t = 1.0f - t;
    return L.baseSpeed * (SPEED_SLOW_FACTOR + (SPEED_FAST_FACTOR - SPEED_SLOW_FACTOR) * t);
}

// Paints the background picture into the playfield texture (this wipes all trails).
void resetField(SDL_Renderer* r, SDL_Texture* field) {
    SDL_SetRenderTarget(r, field);
    SDL_RenderCopy(r, g_bgTex, nullptr, nullptr);
    SDL_SetRenderTarget(r, nullptr);
}
