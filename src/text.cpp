#include "text.hpp"

#include <SDL_ttf.h>

#ifdef __SWITCH__
#include <switch.h>   // the system font service
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

static std::vector<unsigned char> g_fontBytes;   // the font file
static float g_capRatio = 0.72f;                 // cap height / point size of the loaded font
static bool g_fontReady = false;

struct SizedFont {
    TTF_Font* font = nullptr;
    int ascent = 0;    // pixels from the top of a rendered line to the baseline
    int capTop = 0;    // pixels from the baseline up to the top of capital letters
};
static std::map<int, SizedFont> g_fonts;         // by point size

struct TextTex {
    SDL_Texture* tex = nullptr;
    int w = 0, h = 0;
};
static std::map<std::string, TextTex> g_textCache;

static bool readFileBytes(const std::string& path, std::vector<unsigned char>& out) {
    SDL_RWops* rw = SDL_RWFromFile(path.c_str(), "rb");
    if (!rw) return false;
    Sint64 size = SDL_RWsize(rw);
    bool ok = size > 0 && size < 64 * 1024 * 1024;
    if (ok) {
        out.resize((size_t)size);
        ok = SDL_RWread(rw, out.data(), 1, (size_t)size) == (size_t)size;
    }
    SDL_RWclose(rw);
    return ok;
}

// Can SDL_ttf open these bytes as a font? Also measures the font's cap height.
static bool acceptFontBytes(const std::vector<unsigned char>& bytes) {
    SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), (int)bytes.size());
    TTF_Font* f = rw ? TTF_OpenFontRW(rw, 1, 100) : nullptr;   // closes rw by itself
    if (!f) return false;
    int minx = 0, maxx = 0, miny = 0, maxy = 0, adv = 0;
    if (TTF_GlyphMetrics(f, 'H', &minx, &maxx, &miny, &maxy, &adv) == 0 && maxy > 0)
        g_capRatio = maxy / 100.0f;
    TTF_CloseFont(f);
    return true;
}

#ifdef __SWITCH__
// The Switch's built-in system font (used when no font.ttf is bundled in the .nro).
static bool loadSwitchSystemFont(std::vector<unsigned char>& out) {
    if (R_FAILED(plInitialize(PlServiceType_User))) return false;
    PlFontData fd;
    bool ok = R_SUCCEEDED(plGetSharedFontByType(&fd, PlSharedFontType_Standard)) && fd.address && fd.size > 0;
    if (ok) out.assign((const unsigned char*)fd.address, (const unsigned char*)fd.address + fd.size);
    plExit();
    return ok;
}
#endif

// Starts SDL_ttf and loads the first usable font. Returns false (no text) if there is none.
bool initText() {
    if (TTF_Init() != 0) {
        std::fprintf(stderr, "TTF_Init failed: %s\n", TTF_GetError());
        return false;
    }
    std::vector<std::string> paths;
    paths.push_back("romfs:/font.ttf");            // Switch: bundled inside the .nro (romfs/font.ttf)
    paths.push_back("app0:/font.ttf");             // PS Vita: bundled inside the .vpk
    if (char* base = SDL_GetBasePath()) {          // next to the program
        paths.push_back(std::string(base) + "font.ttf");
        SDL_free(base);
    }
    paths.push_back("font.ttf");                   // current directory (Android: inside the APK)
    paths.push_back("romfs/font.ttf");
    paths.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");   // system fonts
    paths.push_back("/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf");
    paths.push_back("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf");
    paths.push_back("/System/Library/Fonts/Supplemental/Arial Bold.ttf");
    paths.push_back("/Library/Fonts/Arial Bold.ttf");
    paths.push_back("C:/Windows/Fonts/arialbd.ttf");
    paths.push_back("/system/fonts/Roboto-Regular.ttf");                        // Android

    for (size_t i = 0; i < paths.size(); ++i) {
        std::vector<unsigned char> bytes;
        if (readFileBytes(paths[i], bytes) && acceptFontBytes(bytes)) {
            g_fontBytes.swap(bytes);
            g_fontReady = true;
            std::fprintf(stderr, "Font: %s\n", paths[i].c_str());
            return true;
        }
    }
#ifdef __SWITCH__
    {
        std::vector<unsigned char> bytes;
        if (loadSwitchSystemFont(bytes) && acceptFontBytes(bytes)) {
            g_fontBytes.swap(bytes);
            g_fontReady = true;
            std::fprintf(stderr, "Font: Switch system font\n");
            return true;
        }
    }
#endif
    std::fprintf(stderr, "No usable font found - put a TrueType font named font.ttf next to the game.\n");
    return false;
}

// The font at the point size that gives capital letters 7 * scale pixels tall.
static int pointSizeFor(float scale) {
    return std::max(6, (int)std::lround(7.0f * scale / g_capRatio));
}

static SizedFont* fontFor(float scale) {
    if (!g_fontReady) return nullptr;
    const int pt = pointSizeFor(scale);
    std::map<int, SizedFont>::iterator it = g_fonts.find(pt);
    if (it != g_fonts.end()) return &it->second;

    SizedFont sf;
    SDL_RWops* rw = SDL_RWFromConstMem(g_fontBytes.data(), (int)g_fontBytes.size());
    sf.font = rw ? TTF_OpenFontRW(rw, 1, pt) : nullptr;
    if (sf.font) {
        TTF_SetFontHinting(sf.font, TTF_HINTING_LIGHT);
        sf.ascent = TTF_FontAscent(sf.font);
        int minx = 0, maxx = 0, miny = 0, maxy = 0, adv = 0;
        sf.capTop = (TTF_GlyphMetrics(sf.font, 'H', &minx, &maxx, &miny, &maxy, &adv) == 0 && maxy > 0)
                        ? maxy : (int)std::lround(7.0f * scale);
    }
    return &g_fonts.insert(std::make_pair(pt, sf)).first->second;
}

static std::string upperText(const std::string& s) {
    std::string u = s;
    for (size_t i = 0; i < u.size(); ++i) u[i] = (char)std::toupper((unsigned char)u[i]);
    return u;
}

static void clearTextCache() {
    for (std::map<std::string, TextTex>::iterator it = g_textCache.begin(); it != g_textCache.end(); ++it)
        if (it->second.tex) SDL_DestroyTexture(it->second.tex);
    g_textCache.clear();
}

// The white, anti-aliased texture of a (capitalised) string at a size step; cached.
static TextTex* textTexture(SDL_Renderer* r, const std::string& text, float scale) {
    SizedFont* sf = fontFor(scale);
    if (!sf || !sf->font || text.empty()) return nullptr;
    std::string key = std::to_string(pointSizeFor(scale)) + ":" + text;
    std::map<std::string, TextTex>::iterator it = g_textCache.find(key);
    if (it != g_textCache.end()) return it->second.tex ? &it->second : nullptr;

    if (g_textCache.size() > 400) clearTextCache();      // only a few dozen strings are ever used
    SDL_Color white = {255, 255, 255, 255};
    SDL_Surface* surf = TTF_RenderUTF8_Blended(sf->font, text.c_str(), white);
    TextTex tt;
    if (surf) {
        tt.w = surf->w;
        tt.h = surf->h;
        tt.tex = SDL_CreateTextureFromSurface(r, surf);
        SDL_FreeSurface(surf);
        if (tt.tex) SDL_SetTextureBlendMode(tt.tex, SDL_BLENDMODE_BLEND);
    }
    TextTex& slot = g_textCache[key];
    slot = tt;
    return slot.tex ? &slot : nullptr;
}

void freeText() {
    clearTextCache();
    for (std::map<int, SizedFont>::iterator it = g_fonts.begin(); it != g_fonts.end(); ++it)
        if (it->second.font) TTF_CloseFont(it->second.font);
    g_fonts.clear();
    g_fontReady = false;
    if (TTF_WasInit()) TTF_Quit();
}

void drawText(SDL_Renderer* r, const std::string& text, int x, int y, float scale) {
    TextTex* t = textTexture(r, upperText(text), scale);
    SizedFont* sf = fontFor(scale);
    if (!t || !sf) return;
    Uint8 cr = 255, cg = 255, cb = 255, ca = 255;
    SDL_GetRenderDrawColor(r, &cr, &cg, &cb, &ca);
    SDL_SetTextureColorMod(t->tex, cr, cg, cb);
    SDL_Rect dst = {x, y - (sf->ascent - sf->capTop), t->w, t->h};
    SDL_RenderCopy(r, t->tex, nullptr, &dst);
}

int textWidth(const std::string& text, float scale) {
    SizedFont* sf = fontFor(scale);
    if (!sf || !sf->font || text.empty()) return 0;
    int w = 0, h = 0;
    TTF_SizeUTF8(sf->font, upperText(text).c_str(), &w, &h);
    return w;
}

int glyphAdvancePx(char c, float scale) {
    SizedFont* sf = fontFor(scale);
    if (!sf || !sf->font) return 0;
    int minx = 0, maxx = 0, miny = 0, maxy = 0, adv = 0;
    TTF_GlyphMetrics(sf->font, (Uint16)std::toupper((unsigned char)c), &minx, &maxx, &miny, &maxy, &adv);
    return adv;
}

// Colour for a hue in degrees (0 red, 60 yellow, 120 green, 180 cyan, 240 blue).
static SDL_Color hueColor(float hueDeg) {
    const float sat = 0.80f, val = 1.0f;
    float h = hueDeg / 60.0f;
    int i = (int)h;
    float f = h - i;
    float p = val * (1.0f - sat), q = val * (1.0f - sat * f), t = val * (1.0f - sat * (1.0f - f));
    float rr = val, gg = t, bb = p;
    switch (i % 6) {
        case 0: rr = val; gg = t;   bb = p;   break;
        case 1: rr = q;   gg = val; bb = p;   break;
        case 2: rr = p;   gg = val; bb = t;   break;
        case 3: rr = p;   gg = q;   bb = val; break;
        case 4: rr = t;   gg = p;   bb = val; break;
        default: rr = val; gg = p;  bb = q;   break;
    }
    SDL_Color c = {(Uint8)(rr * 255.0f + 0.5f), (Uint8)(gg * 255.0f + 0.5f), (Uint8)(bb * 255.0f + 0.5f), 255};
    return c;
}

// Text with a vertical rainbow gradient, like the sky gradients of old Amiga games: red at
// the top of the letters through yellow, green and cyan to blue at the bottom. The text
// texture is drawn in thin horizontal strips, each tinted with its own colour.
void drawTextRainbow(SDL_Renderer* r, const std::string& text, int x, int y, float scale) {
    TextTex* t = textTexture(r, upperText(text), scale);
    SizedFont* sf = fontFor(scale);
    if (!t || !sf) return;
    const int capRow = sf->ascent - sf->capTop;           // row of the capital tops inside the texture
    const float cap = (float)std::max(1, sf->capTop);
    for (int yy = 0; yy < t->h; yy += 2) {
        int bh = std::min(2, t->h - yy);
        float u = ((yy + bh * 0.5f) - capRow) / cap;      // 0 = top of the letters, 1 = baseline
        u = std::min(1.0f, std::max(0.0f, u));
        SDL_Color col = hueColor(u * 250.0f);
        SDL_SetTextureColorMod(t->tex, col.r, col.g, col.b);
        SDL_Rect src = {0, yy, t->w, bh};
        SDL_Rect dst = {x, y - capRow + yy, t->w, bh};
        SDL_RenderCopy(r, t->tex, &src, &dst);
    }
}
