#pragma once
// Settings shared by the whole game, and the screen layout.
//
// RESOLUTION INDEPENDENCE
// Every pixel measure in the game (speed, size of the head, thickness of the frame, text sizes,
// panel positions, ...) is written down once as it looks in the 720 line reference layout
// (a 1280x720 screen: 960x720 playfield + 320 px score column) and turned into real pixels by
// the Layout below. The game itself runs on a grid with exactly one cell per screen pixel, so
// it can run natively at any height: 720 lines everywhere, and 544 lines (960x544) on the PS Vita
// - the playfield stays 4:3, with the score column taking what is left of the width.
// At 720 lines every value is exactly the original one.

#include <SDL.h>

#include <cmath>
#include <cstdint>

// ---------------------------------------------------------------- game rules (resolution independent)
static const int MAX_PLAYERS = 6;
static const int TICKS_PER_SEC = 60;
static const float TURN = 0.045f;              // radians per tick
static const int OWN_GRACE = 18;               // ticks during which own trail is harmless
static const int GAP_INTERVAL_TICKS = 150;     // solid trail between two gaps (2.5 s at 60 ticks/s)
static const int GAP_LENGTH_TICKS = 16;        // length of a gap (a few head widths)
static const float SPEED_SLOW_FACTOR = 0.85f;  // speed multiplier on the slow end (-15%)
static const float SPEED_FAST_FACTOR = 1.15f;  // speed multiplier on the fast end (+15%)
static const bool DARK_IS_SLOW = false;        // false = dark is fast, light is slow

// The background picture and the drawn trails use BG_SCALE x BG_SCALE pixels per game pixel, so
// the grayscale picture is much finer than the game grid.
static const int BG_SCALE = 2;
// Brightness range of the background picture (0 = black, 255 = white). Keeping it dark
// makes the bright player trails stand out.
static const int BG_MIN_GRAY = 8;
static const int BG_MAX_GRAY = 110;
static const float DETAIL = 0.80f;             // 0.5 = soft picture ... 0.9 = very grainy/detailed
static const int GRAY_LEVELS = 32;             // posterize the picture into this many gray steps
                                               // (crisp Amiga-style edges); 0 = smooth gradients

// ---------------------------------------------------------------- reference layout (720 lines)
static const int REF_H = 720;                  // height of the reference layout
static const int REF_W = 1280;                 // ... and its width: 960 playfield + 320 score column
static const float REF_BASE_SPEED = 1.7f;      // pixels per tick on a medium-gray background
static const int REF_BORDER_W = 14;            // thickness of the solid frame around the arena (deadly)
static const int REF_RADIUS = 3;               // half-size of the square head (side = 2*radius+1)
static const int REF_ROW_Y0 = 80;              // y of player 1's row (score on the right, controls on the title screen)
static const int REF_ROW_STEP = 100;           // distance between two player rows
static const int REF_SCORE_SCALE = 8;          // size of the score numbers (cap height = 7 * 8 = 56 px)
static const int REF_PANEL_W = 128;            // grey score panel: width ...
static const int REF_PANEL_PAD = 14;           // ... and padding above / below the number

// ---------------------------------------------------------------- the layout in real pixels
struct Layout {
    int winW = REF_W, winH = REF_H;    // the game's own screen size (SDL scales it to the window)
    float S = 1.0f;                    // winH / 720: real pixels per reference pixel
    int fieldW = 960, fieldH = 720;    // the playfield: 4:3, full screen height; also the collision grid
    int sidebarW = 320;                // score column: the rest of the width
    int bgW = 1920, bgH = 1440;        // the picture / trail texture: BG_SCALE x the field

    int border = REF_BORDER_W;         // thickness of the arena frame in pixels
    int radiusI = REF_RADIUS;          // half-size of the head
    float radius = (float)REF_RADIUS;
    float baseSpeed = REF_BASE_SPEED;  // pixels per tick on a medium-gray background
    int panelW = REF_PANEL_W, panelPad = REF_PANEL_PAD, panelH = 7 * REF_SCORE_SCALE + 2 * REF_PANEL_PAD;
    float scoreScale = (float)REF_SCORE_SCALE;   // text size step of the score numbers

    // reference pixels -> real pixels
    int u(float ref) const { return (int)std::lround(ref * S); }
    float f(float ref) const { return ref * S; }
    // y of player i's row in the score column / on the title screen
    int rowY(int i) const { return u((float)(REF_ROW_Y0 + i * REF_ROW_STEP)); }
    // x of the left edge of the score panels: centred between the arena and the win bar's frame
    int panelX() const { return (fieldW + (winW - u(60)) - panelW) / 2; }
};
extern Layout L;

// Sets up L for a screen of w x h pixels. The height decides the scale; the playfield is
// h * 4/3 wide. If the screen is too narrow for a score column the 1280x720 layout is used.
void layoutInit(int w, int h);
