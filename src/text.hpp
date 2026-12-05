#pragma once
// Text drawing with SDL2_ttf.
//
// All text is drawn with SDL2_ttf. The font file is read into memory once, and one TTF_Font is
// opened per point size. "scale" is the size step: capital letters are 7 * scale pixels tall
// whatever font file is used, so the layout stays the same if you swap font.ttf for another
// font. It need not be a whole number, so text can follow the screen resolution (see config.hpp).
// Every string is rendered once into an anti-aliased white texture, cached, and tinted with the
// current draw colour whenever it is drawn.

#include <SDL.h>

#include <string>

bool initText();       // starts SDL_ttf and loads the first usable font; false = no text
void freeText();

// Draws text with the top of its capital letters at y and its left edge at x, in the current
// draw colour. Letters are drawn in capitals.
void drawText(SDL_Renderer* r, const std::string& text, int x, int y, float scale);
// Same, with a vertical rainbow gradient (red at the top of the letters, blue at the bottom).
void drawTextRainbow(SDL_Renderer* r, const std::string& text, int x, int y, float scale);

int textWidth(const std::string& text, float scale);
int glyphAdvancePx(char c, float scale);
