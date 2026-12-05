// Achtung, die Kurve!  -  a small clone in C++ with SDL2
//
// Needs SDL2 and SDL2_ttf (text is drawn with SDL2_ttf).
// Build with CMake (macOS, Linux, Windows, Nintendo Switch, PS Vita, Android): see README.md and
// CMakeLists.txt. Quick one-liner for a test on Linux / macOS:
//   g++ -std=c++11 -O2 src/*.cpp -o achtung `sdl2-config --cflags --libs` -lSDL2_ttf
// Font: put a TrueType font named font.ttf next to the program (a copy is delivered in
// romfs/ and CMake copies it there). If there is none, the game falls back to a system font
// (Switch: the system font; desktop: DejaVu Sans / Arial). Switch / Vita / Android: the font is
// packed into the .nro / the .vpk / the APK.
//
// Source files (src/):
//   main.cpp        window, renderer, event loop (this file)
//   config.hpp      settings, and the Layout that scales every pixel measure to the screen height
//   layout.cpp      sets up the Layout
//   game.hpp/.cpp   players, rounds, collisions, the rules
//   background.cpp  the grayscale background picture (it also sets the speed)
//   cpu.hpp/.cpp    CPU opponents
//   input.hpp/.cpp  game controllers
//   text.hpp/.cpp   text drawing with SDL2_ttf
//   render.hpp/.cpp title screen, arena frame, score column, one frame; coin.cpp: the winner's coin
//   audio.hpp/.cpp  sound effects; explosion.cpp: the explosion's samples
//
// Screen: the game draws natively at the height of the screen it runs on - 720 lines (1280x720,
// scaled by SDL to the window / TV) everywhere, but 544 lines (960x544, no scaling at all) on the
// PS Vita - so its collision grid always has exactly one cell per screen pixel. See config.hpp.
//
// Controls - everyone shares one keyboard, and up to six game controllers work as well
// (D-pad left / right; controller 1 steers player 1, controller 2 player 2, ... in the
// order the controllers were connected):
//   Player 1 (red)    : Left / Right arrow     or controller 1 D-pad
//   Player 2 (green)  : A / D                  or controller 2 D-pad
//   Player 3 (blue)   : J / L                  or controller 3 D-pad
//   Player 4 (yellow) : Keypad 4 / Keypad 6    or controller 4 D-pad
//   Player 5 (magenta): Z / X                  or controller 5 D-pad
//   Player 6 (cyan)   : 9 / 0 (number row)     or controller 6 D-pad
//
// Title screen: every player's score is shown on the right as two grey digits. Press LEFT
// on your controls to colour your left digit and RIGHT to colour your right digit (press
// again to undo). A player with both digits coloured is in the next game. SPACE - or a
// fire button (A, B, X, Y, Start) on any controller - starts the game (2+ players needed).
// In the game, SPACE / a fire button also starts every round ("get ready" -> go).
//   F11 or Alt+Enter = toggle fullscreen (the window can also be resized / maximized)
//   ESC = back to the title screen (or quit from the title screen); Android's Back button
//   does the same, and a controller's Select / Back / Minus button goes back to the title
//   Title screen: UP / DOWN arrow (or controller D-pad up / down) removes / adds a CPU
//   opponent in the first free player slot; a player takes a CPU slot over by pressing
//   their own LEFT / RIGHT.
//
// Sound: a fire-explosion sound (embedded, explosion.cpp) plays whenever a player crashes,
// and a "Ta-da-da-da-da-DAAA!" fanfare (synthesized at start-up) when somebody wins the match - while a
// golden coin with an embossed "1" flies in next to the winner's score.
//
// Every player starts aimed at the centre of the field.
// Like in the Amiga original, the speed depends on the background picture: each
// round gets a new grayscale picture. Here DARK = FAST and LIGHT = SLOW
// (flip DARK_IS_SLOW in config.hpp to reverse it).
// Rules: steer your curve, never touch a wall, a trail or another player's square.
// Every 2.5 seconds ALL curves leave a gap in their trails at the same moment, so other
// players can slip through - but every square stays visible and solid. Each time
// another player crashes, all players still alive get 1 point.
// First to (players - 1) * 10 points wins.

#include "audio.hpp"
#include "config.hpp"
#include "game.hpp"
#include "input.hpp"
#include "render.hpp"
#include "text.hpp"

#include <SDL.h>

#ifdef __SWITCH__
#include <switch.h>   // romfs (bundled font)
#endif
#ifdef __vita__
#include <psp2/power.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

static void updateTitle(SDL_Window* w) {
    std::string t = "Achtung, die Kurve!  -  ";
    switch (g_state) {
        case MENU: t += "Press LEFT and RIGHT of your controls to join, SPACE / fire button to start, F11 = fullscreen"; break;
        case READY: t += "Get ready - SPACE / fire button to go (ESC = title screen)"; break;
        case PLAYING: t += "Go!"; break;
        case ROUND_OVER: t += "Round over - SPACE / fire button for next round"; break;
        case MATCH_OVER: t += "Player " + std::to_string(g_winner + 1) + " wins the match! SPACE / fire button = title screen"; break;
    }
    SDL_SetWindowTitle(w, t.c_str());
}

static void toggleFullscreen(SDL_Window* w) {
    bool isFull = (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0;
    SDL_SetWindowFullscreen(w, isFull ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_ShowCursor(isFull ? SDL_ENABLE : SDL_DISABLE);
}

int main(int argc, char** argv) {
    std::srand((unsigned)std::time(nullptr));

    // The game's own screen size: 720 lines, except on the PS Vita, which has 544 lines and
    // gets a native 960x544 picture. "--size WxH" tries another size (e.g. --size 960x544 on a PC).
    int screenW = REF_W, screenH = REF_H;
#ifdef __vita__
    screenW = 960;
    screenH = 544;
#endif
    for (int i = 1; i < argc; ++i) {
        int w = 0, h = 0;
        if (std::strcmp(argv[i], "--size") == 0 && i + 1 < argc && std::sscanf(argv[i + 1], "%dx%d", &w, &h) == 2 &&
            w > 0 && h > 0) {
            screenW = w;
            screenH = h;
            ++i;
        }
    }
    layoutInit(screenW, screenH);

#ifdef __vita__
    scePowerSetArmClockFrequency(444);        // full speed (the CPU opponents think a lot)
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
#endif

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
#ifdef __SWITCH__
    romfsInit();                  // lets the game read romfs:/font.ttf (bundled in the .nro)
#endif
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
        std::fprintf(stderr, "Game controllers unavailable (keyboard still works): %s\n", SDL_GetError());

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");  // smooth scaling when resized
#ifdef __vita__
    // The Vita screen is 960x544 and always full screen.
    SDL_Window* window = SDL_CreateWindow("Achtung, die Kurve!", 0, 0, L.winW, L.winH, 0);
#else
    SDL_Window* window = SDL_CreateWindow("Achtung, die Kurve!", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, L.winW, L.winH,
                                          SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
#endif
    SDL_Renderer* renderer = nullptr;
#ifdef __vita__
    // vitaGL (needs libshacccg.suprx on the console, for its shaders): SDL's OpenGL ES 2, OpenGL ES 1 or
    // OpenGL renderer, whichever this SDL2 build has (the first that works).
    static const char* const GL_DRIVERS[] = {"opengles2", "opengles", "opengl"};
    for (int i = 0; window && !renderer && i < 3; ++i) {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, GL_DRIVERS[i]);
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
    }
#else
    if (window) renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
#endif
    if (!window || !renderer) {
        std::fprintf(stderr, "Window/renderer creation failed: %s\n", SDL_GetError());
        return 1;
    }
#ifdef __vita__
    {   // texture format: ARGB8888 if the renderer has it, otherwise ABGR8888 (OpenGL ES 1), otherwise its first one
        SDL_RendererInfo info;
        bool argb = false, abgr = false;
        if (SDL_GetRendererInfo(renderer, &info) == 0) {
            for (Uint32 i = 0; i < info.num_texture_formats; ++i) {
                argb |= info.texture_formats[i] == SDL_PIXELFORMAT_ARGB8888;
                abgr |= info.texture_formats[i] == SDL_PIXELFORMAT_ABGR8888;
            }
            if (argb) g_texFormat = SDL_PIXELFORMAT_ARGB8888;
            else if (abgr) g_texFormat = SDL_PIXELFORMAT_ABGR8888;
            else if (info.num_texture_formats > 0) g_texFormat = info.texture_formats[0];
            else g_texFormat = SDL_PIXELFORMAT_ARGB8888;
        }
    }
#endif
    // Draw everything in a fixed coordinate system (1280x720, or 960x544 on the Vita); SDL scales
    // it (with black bars if needed) to whatever size the window / screen has.
    SDL_RenderSetLogicalSize(renderer, L.winW, L.winH);
    SDL_Texture* field = SDL_CreateTexture(renderer, g_texFormat,
                                           SDL_TEXTUREACCESS_TARGET, L.bgW, L.bgH);
    if (!field) {
        std::fprintf(stderr, "Could not create field texture: %s\n", SDL_GetError());
        return 1;
    }

    g_bgTex = SDL_CreateTexture(renderer, g_texFormat,
                                SDL_TEXTUREACCESS_STATIC, L.bgW, L.bgH);
    if (!g_bgTex) {
        std::fprintf(stderr, "Could not create background texture: %s\n", SDL_GetError());
        return 1;
    }

    gameInit();                   // collision grid and picture buffer for this screen size
    audioInit();                  // sound effect (the game runs silent without a sound device)
    initText();                   // SDL_ttf + font (the game still runs without, but with no text)
    initCoin(renderer);           // the winner's coin (drawn once, needs the font)

    setupPlayers();
    generateBackground();         // a picture for the title screen; every round gets a fresh one
    resetField(renderer, field);

    for (int i = 0; i < SDL_NumJoysticks(); ++i) openPad(i);   // controllers already plugged in

    bool running = true;
    updateTitle(window);

    Uint32 lastTime = SDL_GetTicks();
    double accumulator = 0.0;
    const double tickMs = 1000.0 / TICKS_PER_SEC;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                running = false;
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Keycode k = e.key.keysym.sym;
                SDL_Scancode sc = e.key.keysym.scancode;

                if (k == SDLK_F11 || (k == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                    toggleFullscreen(window);
                } else if (k == SDLK_ESCAPE || k == SDLK_AC_BACK) {   // AC_BACK: Android's Back button
                    if (g_state == MENU) running = false;
                    else { g_state = MENU; resetScores(); }
                } else if (k == SDLK_SPACE || (k == SDLK_RETURN && g_state == MENU)) {
                    advance(renderer, field);
                } else if (g_state == MENU && k == SDLK_DOWN) {
                    addCpu();
                } else if (g_state == MENU && k == SDLK_UP) {
                    removeCpu();
                } else if (g_state == MENU) {
                    // title screen: a player's own LEFT / RIGHT key (de)activates a score digit
                    for (int i = 0; i < MAX_PLAYERS; ++i) {
                        if (sc == g_players[i].left) togglePlayerJoin(i, false);
                        else if (sc == g_players[i].right) togglePlayerJoin(i, true);
                    }
                }
                updateTitle(window);
            } else if (e.type == SDL_CONTROLLERDEVICEADDED) {
                openPad(e.cdevice.which);
            } else if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                closePad(e.cdevice.which);
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                int slot = padSlotOf(e.cbutton.which);
                Uint8 b = e.cbutton.button;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT || b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
                    if (g_state == MENU && slot >= 0) togglePlayerJoin(slot, b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
                } else if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN || b == SDL_CONTROLLER_BUTTON_DPAD_UP) {
                    if (g_state == MENU) { if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) addCpu(); else removeCpu(); }
                } else if (b == SDL_CONTROLLER_BUTTON_BACK) {
                    // Select / Back / Minus: back to the title screen (does not quit, unlike ESC there)
                    if (g_state != MENU) { g_state = MENU; resetScores(); }
                } else if (b == SDL_CONTROLLER_BUTTON_A || b == SDL_CONTROLLER_BUTTON_B ||
                           b == SDL_CONTROLLER_BUTTON_X || b == SDL_CONTROLLER_BUTTON_Y ||
                           b == SDL_CONTROLLER_BUTTON_START) {
                    advance(renderer, field);             // any fire button on any controller
                }
                updateTitle(window);
            }
        }
        if (g_resetAccum) { accumulator = 0.0; g_resetAccum = false; }

        Uint32 now = SDL_GetTicks();
        accumulator += now - lastTime;
        lastTime = now;
        if (accumulator > 250.0) accumulator = 250.0;  // avoid spiral after a stall

        while (accumulator >= tickMs) {
            accumulator -= tickMs;
            if (g_state == PLAYING) {
                updateTick(renderer, field);
                finishRoundIfOver();
                if (g_state != PLAYING) updateTitle(window);
            }
        }

        render(renderer, field);
        SDL_Delay(1);
    }

    closeAllPads();
    audioShutdown();
    freeCoin();
    freeText();
    SDL_DestroyTexture(g_bgTex);
    SDL_DestroyTexture(field);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
#ifdef __SWITCH__
    romfsExit();
#endif
    SDL_Quit();
    return 0;
}
