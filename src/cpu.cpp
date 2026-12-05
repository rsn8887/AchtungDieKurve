#include "cpu.hpp"

#include "game.hpp"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------- CPU opponents
// A CPU player "looks ahead": every few ticks it plays out a handful of possible manoeuvres
// (go straight, or turn left / right for a while and then go straight) on the real playfield,
// using the same turn rate and speed as everybody else, and checks how far each one gets before
// hitting a wall, a trail or another player. It steers along the manoeuvre that survives
// longest, and among equally safe ones prefers open space - or, for aggressive CPUs, heading
// for the opponents to cut them off. Every CPU gets its own skill (how far it sees and how
// quickly it reacts) and its own aggression, and sometimes wobbles for no reason, so the CPUs
// are different from each other, beatable, and not boring.

// Would a head at (x, y) pointing along `angle` crash `ahead` ticks from now? `opp` holds, for
// every other player, the stretch (x0, y0, x1, y1) it is expected to have covered by then:
// its head sits at the end, and everything along the stretch is its fresh trail.
static bool cpuBlocked(int self, float x, float y, float angle, int ahead,
                       const float (*opp)[4], int oppCount) {
    const float dx = std::cos(angle), dy = std::sin(angle);
    const float reach = L.radius * 1.45f + 1.0f;
    const float fx = x + dx * reach, fy = y + dy * reach;
    const float margin = L.radius + L.f(2.5f);        // how close to an opponent's trail counts as a crash
    for (int k = -3; k <= 3; k += 3) {
        const float off = L.radius * k / 3.0f;
        const int px = (int)std::lround(fx - dy * off), py = (int)std::lround(fy + dx * off);
        if (px < L.border || py < L.border || px >= L.fieldW - L.border || py >= L.fieldH - L.border) return true;
        for (int j = 0; j < oppCount; ++j) {
            const float sx = opp[j][2] - opp[j][0], sy = opp[j][3] - opp[j][1];
            const float len2 = sx * sx + sy * sy;
            float t = len2 > 1e-6f ? ((px - opp[j][0]) * sx + (py - opp[j][1]) * sy) / len2 : 0.0f;
            t = std::max(0.0f, std::min(1.0f, t));
            const float qx = opp[j][0] + sx * t - px, qy = opp[j][1] + sy * t - py;
            if (qx * qx + qy * qy <= margin * margin) return true;
        }
        const int idx = py * L.fieldW + px;
        const int owner = g_owner[idx];
        if (owner == 0) continue;
        if (owner - 1 == self && g_stamp[idx] + OWN_GRACE > g_tick + (uint32_t)ahead) continue;   // own fresh trail
        return true;
    }
    return false;
}

struct CpuView {                       // what a CPU knows about the other players
    float pos[MAX_PLAYERS][2], vel[MAX_PLAYERS][2];
    int n = 0;
};

// Plays out one manoeuvre: turn `dir` (-1 / +1) for `turnTicks` ticks, then straight on.
// Returns the number of ticks survived (up to `horizon`) and where the head ends up.
static int cpuRollout(int self, const CpuView& v, float x, float y, float a, float spd,
                      int dir, int turnTicks, int horizon, float* ex, float* ey, float* ea) {
    float opp[MAX_PLAYERS][4];
    int s = 1;
    for (; s <= horizon; ++s) {
        if (s <= turnTicks) a += dir * TURN;
        x += std::cos(a) * spd;
        y += std::sin(a) * spd;
        int cnt = 0;
        if (s <= 45)                                   // the others are expected to keep going straight
            for (int j = 0; j < v.n; ++j) {
                opp[cnt][0] = v.pos[j][0]; opp[cnt][1] = v.pos[j][1];
                opp[cnt][2] = v.pos[j][0] + v.vel[j][0] * s; opp[cnt][3] = v.pos[j][1] + v.vel[j][1] * s;
                ++cnt;
            }
        if (cpuBlocked(self, x, y, a, s, opp, cnt)) break;
    }
    *ex = x; *ey = y; *ea = a;
    return s - 1;
}

// How much free room lies around a position (0 = boxed in ... 1 = wide open).
static float cpuOpenness(int self, float x, float y, float a, int horizon) {
    static const float rel[5] = {-1.2f, -0.6f, 0.0f, 0.6f, 1.2f};
    const float step = L.f(4.0f);                     // distance between the probe points
    int free = 0, total = 0;
    for (int k = 0; k < 5; ++k) {
        for (int s = 1; s <= 14; ++s) {
            float px = x + std::cos(a + rel[k]) * s * step, py = y + std::sin(a + rel[k]) * s * step;
            ++total;
            if (cpuBlocked(self, px, py, a + rel[k], horizon, nullptr, 0)) break;
            ++free;
        }
    }
    return free / (float)total;
}

// Steering command for CPU player i this tick: -1 = left, 0 = straight, +1 = right.
int cpuSteer(int i) {
    Player& p = g_players[i];
    const float spd = speedAt(p.x, p.y);

    CpuView v;
    for (int j = 0; j < MAX_PLAYERS; ++j) {
        if (j == i || !g_players[j].alive) continue;
        const float sj = speedAt(g_players[j].x, g_players[j].y);
        v.pos[v.n][0] = g_players[j].x; v.pos[v.n][1] = g_players[j].y;
        v.vel[v.n][0] = std::cos(g_players[j].angle) * sj; v.vel[v.n][1] = std::sin(g_players[j].angle) * sj;
        ++v.n;
    }

    // Reaction time: think only every few ticks - unless the way ahead is about to be blocked.
    float ex, ey, ea;
    const int dir0 = p.wobble > 0 ? p.wobbleDir : p.cmd;
    const bool urgent = cpuRollout(i, v, p.x, p.y, p.angle, spd, dir0, 18, 18, &ex, &ey, &ea) < 18;
    if (--p.thinkIn > 0 && !urgent) return dir0;
    p.thinkIn = 2 + (int)std::lround((1.0f - p.skill) * 4.0f);       // skilled CPUs think nearly every tick
    if (urgent) p.wobble = 0;

    const int horizon = 45 + (int)(55 * p.skill);
    const float huntRange = L.f(260.0f);              // aggressive CPUs head for opponents within this distance
    static const int DURATIONS[] = {3, 8, 14, 22, 32, 45, 60};

    // the opponent closest to us (aggressive CPUs like to head for it)
    int target = -1;
    float bestD = 1e9f;
    for (int k = 0; k < v.n; ++k) {
        float d = std::hypot(v.pos[k][0] - p.x, v.pos[k][1] - p.y);
        if (d < bestD) { bestD = d; target = k; }
    }

    float bestScore = -1e9f;
    int bestDir = 0, bestSteps = 0;
    for (int c = -1; c < 2 * 7; ++c) {            // c == -1: straight on; else direction + duration
        const int dir = (c < 0) ? 0 : (c < 7 ? -1 : +1);
        const int dur = (c < 0) ? 0 : DURATIONS[c % 7];
        int steps = cpuRollout(i, v, p.x, p.y, p.angle, spd, dir, dur, horizon, &ex, &ey, &ea);
        float score = (float)steps;
        if (steps >= horizon) {                    // safe all the way: prefer open space (and, if bold, the opponent)
            score += 40.0f * cpuOpenness(i, ex, ey, ea, horizon);
            if (target >= 0) {
                float d = std::hypot(v.pos[target][0] - ex, v.pos[target][1] - ey);
                score += p.aggr * 22.0f * std::max(0.0f, std::min(1.0f, (huntRange - d) / huntRange));
            }
        }
        score += frand(-1.0f, 1.0f) * (0.5f + 3.0f * (1.0f - p.skill));   // a little human imperfection
        if (dir == p.cmd) score += 2.5f;           // don't dither between equal choices
        if (score > bestScore) { bestScore = score; bestDir = dir; bestSteps = steps; }
    }
    p.cmd = bestDir;

    // now and then, when everything is fine, swerve a bit for no good reason
    if (p.wobble <= 0 && bestSteps >= horizon && frand(0.0f, 1.0f) < 0.012f + 0.03f * (1.0f - p.skill)) {
        p.wobble = 6 + std::rand() % 14;
        p.wobbleDir = (std::rand() & 1) ? 1 : -1;
    }
    if (p.wobble > 0) { --p.wobble; return p.wobbleDir; }
    return p.cmd;
}

