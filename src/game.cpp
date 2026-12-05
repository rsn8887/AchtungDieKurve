#include "game.hpp"

#include "audio.hpp"
#include "cpu.hpp"
#include "input.hpp"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------- globals
std::vector<uint32_t> g_stamp;
std::vector<uint8_t> g_owner;
uint32_t g_tick = 1;

std::vector<uint8_t> g_bg;
SDL_Texture* g_bgTex = nullptr;
Uint32 g_texFormat = SDL_PIXELFORMAT_RGBA8888;

Player g_players[MAX_PLAYERS];
State g_state = MENU;
int g_winner = -1;
bool g_resetAccum = false;
Uint32 g_winTime = 0;

void gameInit() {
    g_stamp.assign((size_t)L.fieldW * L.fieldH, 0);
    g_owner.assign((size_t)L.fieldW * L.fieldH, 0);
    g_bg.assign((size_t)L.bgW * L.bgH, 128);
}

// ---------------------------------------------------------------- drawing into the field texture
// A square, drawn into the high-resolution field texture (BG_SCALE x the game grid).
static void fillSquareHi(SDL_Renderer* r, int cx, int cy, int half) {
    SDL_Rect sq = {(cx - half) * BG_SCALE, (cy - half) * BG_SCALE,
                   (2 * half + 1) * BG_SCALE, (2 * half + 1) * BG_SCALE};
    SDL_RenderFillRect(r, &sq);
}

// mark the pixels of a square as occupied in the collision grid
static void paintGrid(int cx, int cy, int radius, int owner) {
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) {
            int px = cx + dx, py = cy + dy;
            if (px < 0 || py < 0 || px >= L.fieldW || py >= L.fieldH) continue;
            g_owner[py * L.fieldW + px] = (uint8_t)owner;
            g_stamp[py * L.fieldW + px] = g_tick;
        }
}

// ---------------------------------------------------------------- players
void setupPlayers() {
    const SDL_Scancode lefts[MAX_PLAYERS] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_A, SDL_SCANCODE_J,
                                             SDL_SCANCODE_KP_4, SDL_SCANCODE_Z, SDL_SCANCODE_9};
    const SDL_Scancode rights[MAX_PLAYERS] = {SDL_SCANCODE_RIGHT, SDL_SCANCODE_D, SDL_SCANCODE_L,
                                              SDL_SCANCODE_KP_6, SDL_SCANCODE_X, SDL_SCANCODE_0};
    const SDL_Color colors[MAX_PLAYERS] = {
        {255, 70, 70, 255},  {70, 230, 90, 255},  {80, 140, 255, 255},
        {255, 220, 60, 255}, {230, 90, 230, 255}, {60, 220, 220, 255}};
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        g_players[i].left = lefts[i];
        g_players[i].right = rights[i];
        g_players[i].color = colors[i];
        g_players[i].score = 0;
        g_players[i].wins = 0;
    }
}

// ---- who takes part ---------------------------------------------------------
bool isJoined(const Player& p) { return p.joinLeft && p.joinRight; }
bool isParticipant(const Player& p) { return isJoined(p) || p.cpu; }   // human or CPU

int joinedCount() {                      // everybody who would play: humans and CPUs
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i) n += isParticipant(g_players[i]) ? 1 : 0;
    return n;
}

int playingCount() {
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i) n += g_players[i].inGame ? 1 : 0;
    return n;
}

int targetScore() {
    int n = playingCount();
    return (n > 1 ? n - 1 : 1) * 10;
}

void resetScores() {
    for (int i = 0; i < MAX_PLAYERS; ++i) { g_players[i].score = 0; g_players[i].wins = 0; }
}

// Title screen: pressing LEFT / RIGHT of a player's controls (keyboard or D-pad)
// activates / deactivates that player's left / right score digit.
void togglePlayerJoin(int player, bool right) {
    if (player < 0 || player >= MAX_PLAYERS) return;
    Player& p = g_players[player];
    if (p.cpu) {                                // a human takes over this slot: no more CPU
        p.cpu = false;
        p.joinLeft = p.joinRight = false;
    }
    bool& flag = right ? p.joinRight : p.joinLeft;
    flag = !flag;
}

// Title screen, DOWN: the first free slot becomes a CPU opponent (slots a human has touched
// are skipped). UP: the highest CPU slot is freed again.
void addCpu() {
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        Player& p = g_players[i];
        if (!p.cpu && !p.joinLeft && !p.joinRight) { p.cpu = true; return; }
    }
}

void removeCpu() {
    for (int i = MAX_PLAYERS - 1; i >= 0; --i)
        if (g_players[i].cpu) { g_players[i].cpu = false; return; }
}

// ---------------------------------------------------------------- rounds
static void newRound(SDL_Renderer* r, SDL_Texture* field) {
    std::fill(g_stamp.begin(), g_stamp.end(), 0);
    std::fill(g_owner.begin(), g_owner.end(), 0);
    g_tick = 1;

    generateBackground();       // new gray picture every round
    resetField(r, field);

    const float cx = L.fieldW / 2.0f, cy = L.fieldH / 2.0f;
    const float margin = L.f(80), nearCentre = L.f(150), nearOthers = L.f(110);
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        Player& p = g_players[i];
        p.alive = false;
        p.gap = false;
        p.cmd = 0; p.thinkIn = 0; p.wobble = 0;
        if (!p.inGame) continue;
        // random start position, away from walls, the centre and the other players
        for (int attempt = 0; attempt < 200; ++attempt) {
            p.x = frand(margin, L.fieldW - margin);
            p.y = frand(margin, L.fieldH - margin);
            bool ok = std::hypot(p.x - cx, p.y - cy) > nearCentre;
            for (int j = 0; j < i && ok; ++j)
                if (g_players[j].inGame && std::hypot(p.x - g_players[j].x, p.y - g_players[j].y) < nearOthers)
                    ok = false;
            if (ok) break;
        }
        p.angle = std::atan2(cy - p.y, cx - p.x);   // aim at the centre of the screen
        p.alive = true;
    }
}

// Title screen -> first round. Needs at least two players with both digits activated.
bool startMatch(SDL_Renderer* r, SDL_Texture* field) {
    if (joinedCount() < 2) return false;
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        Player& p = g_players[i];
        p.inGame = isParticipant(p);
        if (p.cpu) {                            // every CPU gets its own character for this match
            p.skill = frand(0.55f, 1.0f);
            p.aggr = frand(0.0f, 1.0f);
        }
    }
    resetScores();
    newRound(r, field);
    g_state = READY;
    return true;
}

static bool hitsSomething(int i) {
    const Player& p = g_players[i];
    float dx = std::cos(p.angle), dy = std::sin(p.angle);
    const float reach = L.radius * 1.45f + 1.0f;  // squares stick out ~1.41x at their corners
    float fx = p.x + dx * reach;                  // point just in front of the head
    float fy = p.y + dy * reach;
    for (int k = -3; k <= 3; ++k) {          // sample across the width of the head
        float off = L.radius * k / 3.0f;
        int px = (int)std::lround(fx - dy * off);
        int py = (int)std::lround(fy + dx * off);
        // the thick frame around the arena is deadly
        if (px < L.border || py < L.border || px >= L.fieldW - L.border || py >= L.fieldH - L.border) return true;

        // The square of every other player is always solid, even while that player is
        // in a gap and leaves no trail behind.
        for (int j = 0; j < MAX_PLAYERS; ++j) {
            if (j == i || !g_players[j].alive) continue;
            if (std::abs(px - (int)std::lround(g_players[j].x)) <= L.radiusI &&
                std::abs(py - (int)std::lround(g_players[j].y)) <= L.radiusI)
                return true;
        }

        int idx = py * L.fieldW + px;
        int owner = g_owner[idx];
        if (owner == 0) continue;
        if (owner - 1 == i && g_stamp[idx] + OWN_GRACE > g_tick) continue;   // own fresh trail
        return true;
    }
    return false;
}

int aliveCount() {
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i) n += g_players[i].alive ? 1 : 0;
    return n;
}

void updateTick(SDL_Renderer* r, SDL_Texture* field) {
    const Uint8* keys = SDL_GetKeyboardState(nullptr);

    // Gaps follow one global, fixed schedule shared by all players: GAP_INTERVAL_TICKS of
    // solid trail, then GAP_LENGTH_TICKS of gap, again and again (counted from round start).
    const bool gapNow = ((g_tick - 1) % (uint32_t)(GAP_INTERVAL_TICKS + GAP_LENGTH_TICKS)) >=
                        (uint32_t)GAP_INTERVAL_TICKS;

    // 1) steering + movement
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        Player& p = g_players[i];
        if (!p.alive) continue;
        float spd = speedAt(p.x, p.y);          // the gray value under the head sets the speed
        // keyboard or the D-pad of this player's controller
        if (p.cpu) {
            p.angle += cpuSteer(i) * TURN;
        } else {
            if (keys[p.left] || padHeld(i, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) p.angle -= TURN;
            if (keys[p.right] || padHeld(i, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) p.angle += TURN;
        }
        p.x += std::cos(p.angle) * spd;
        p.y += std::sin(p.angle) * spd;

        p.gap = gapNow;                         // every player gaps at the same moments
    }

    // 2) collisions (all players checked before anyone paints -> fair head-on crashes)
    bool died[MAX_PLAYERS] = {false};
    int deaths = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (g_players[i].alive && hitsSomething(i)) {
            died[i] = true;
            ++deaths;
        }
    if (deaths > 0) audioPlayExplosion();
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (died[i]) {
            g_players[i].alive = false;
            // the square stays where the player crashed - and stays solid for the others
            paintGrid((int)std::lround(g_players[i].x), (int)std::lround(g_players[i].y), L.radiusI, i + 1);
        }

    // survivors score one point per crash this tick
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (g_players[i].alive) g_players[i].score += deaths;

    // 3) paint trails of players still alive
    SDL_SetRenderTarget(r, field);
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        Player& p = g_players[i];
        if (!p.alive || p.gap) continue;
        SDL_SetRenderDrawColor(r, p.color.r, p.color.g, p.color.b, 255);
        fillSquareHi(r, (int)std::lround(p.x), (int)std::lround(p.y), L.radiusI);
        paintGrid((int)std::lround(p.x), (int)std::lround(p.y), L.radiusI, i + 1);
    }
    SDL_SetRenderTarget(r, nullptr);

    ++g_tick;
}

// After every tick: is the round over (one or nobody left)? Does somebody win the match?
void finishRoundIfOver() {
    if (aliveCount() > 1) return;
    for (int i = 0; i < MAX_PLAYERS; ++i)             // the last survivor wins the round
        if (g_players[i].alive && g_players[i].inGame) ++g_players[i].wins;
    int best = -1, bestScore = -1;
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (g_players[i].inGame && g_players[i].score > bestScore) {
            bestScore = g_players[i].score;
            best = i;
        }
    if (bestScore >= targetScore()) {
        g_winner = best;
        g_state = MATCH_OVER;
        g_winTime = SDL_GetTicks();
        audioPlayTada();
    } else {
        g_state = ROUND_OVER;
    }
}

// SPACE / Return (title screen) / a controller's fire button: go to the next step.
void advance(SDL_Renderer* r, SDL_Texture* field) {
    switch (g_state) {
        case MENU:       startMatch(r, field); break;
        case READY:      g_state = PLAYING; g_resetAccum = true; break;
        case ROUND_OVER: newRound(r, field); g_state = READY; break;
        case MATCH_OVER: g_state = MENU; resetScores(); break;
        case PLAYING:    break;
    }
}
