#pragma once
// The game state and rules: players, rounds, collisions, the grayscale background picture.
// (CPU opponents: cpu.cpp, controllers: input.cpp, drawing: render.cpp, coin.cpp.)

#include "config.hpp"

#include <SDL.h>

#include <cstdint>
#include <cstdlib>
#include <vector>

enum State { MENU, READY, PLAYING, ROUND_OVER, MATCH_OVER };

struct Player {
    float x = 0, y = 0, angle = 0;
    bool alive = false;
    bool gap = false;
    bool joinLeft = false, joinRight = false;   // title screen: left / right score digit activated
    bool inGame = false;                        // takes part in the current match
    bool cpu = false;                           // controlled by the computer (set on the title screen)
    float skill = 0.8f, aggr = 0.5f;            // CPU: how well it sees / reacts, how much it hunts opponents
    int cmd = 0, thinkIn = 0, wobble = 0, wobbleDir = 0;   // CPU: current steering, think timer, random swerve
    int score = 0;
    int wins = 0;                               // rounds won as the last survivor (this match)
    SDL_Scancode left, right;
    SDL_Color color;
};

// ---------------------------------------------------------------- globals
extern std::vector<uint32_t> g_stamp;   // tick a pixel was painted (fieldW x fieldH)
extern std::vector<uint8_t> g_owner;    // 0 = empty, else player+1
extern uint32_t g_tick;

extern std::vector<uint8_t> g_bg;       // gray value (0-255) of each picture pixel (bgW x bgH)
extern SDL_Texture* g_bgTex;
// Pixel format of all our textures: RGBA8888, as always, on every platform except the PS Vita, where it is
// chosen at start-up from what the renderer supports (ARGB8888 for OpenGL ES 2, ABGR8888 for the
// OpenGL ES 1 renderer, which has nothing else).
extern Uint32 g_texFormat;            // the same picture as a texture

extern Player g_players[MAX_PLAYERS];
extern State g_state;
extern int g_winner;                    // index of the match winner (valid in MATCH_OVER)
extern bool g_resetAccum;               // tells the main loop to restart its tick timer
extern Uint32 g_winTime;                // when the match was won (for the coin animation)

inline float frand(float a, float b) { return a + (b - a) * (std::rand() / (float)RAND_MAX); }

// Call once the layout (L) is set: sizes the collision grid and the picture for it.
void gameInit();

// ---- background picture (background.cpp)
void generateBackground();                                  // new random picture, uploaded to g_bgTex
float speedAt(float x, float y);                            // pixels per tick at a position
void resetField(SDL_Renderer* r, SDL_Texture* field);       // paints the picture into the field (wipes trails)

// ---- players and rounds (game.cpp)
void setupPlayers();
bool isJoined(const Player& p);
bool isParticipant(const Player& p);        // human or CPU
int joinedCount();                          // everybody who would play: humans and CPUs
int playingCount();
int targetScore();
void resetScores();
void togglePlayerJoin(int player, bool right);
void addCpu();
void removeCpu();
bool startMatch(SDL_Renderer* r, SDL_Texture* field);
void updateTick(SDL_Renderer* r, SDL_Texture* field);
void finishRoundIfOver();
void advance(SDL_Renderer* r, SDL_Texture* field);
int aliveCount();
