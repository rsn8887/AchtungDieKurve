#include "audio.hpp"
#include "explosion.hpp"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

// ---------------------------------------------------------------- sound (explosion + fanfare)
struct Sfx { std::vector<float> data; int rate = 22050; };
static Sfx g_sfxBoom, g_sfxTada;

struct Voice { const Sfx* sfx = nullptr; double pos = 0; float gain = 1; };
static Voice g_voices[6];
static SDL_AudioDeviceID g_audioDev = 0;
static int g_audioRate = 44100;

// Victory fanfare "Ta - da-da-da-da-da-da - DAAA!": a brass stab, a quick rising run, and a big
// ringing final chord with glitter (synthesized at start-up, about 3.3 seconds).
static void makeFanfare(Sfx& s) {
    const int R = 22050;
    s.rate = R;
    const double TOTAL = 3.3, FINAL = 1.08;           // length / start of the final chord
    const int n = (int)(TOTAL * R);
    s.data.assign(n, 0.0f);
    uint32_t seed = 12345u;
    auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 8388608.0f - 1.0f; };
    const double TWO_PI = 6.283185307179586;
    auto brass = [&](double f, double t0, double len, double tau, float gain, int harmonics) {
        const int i0 = (int)(t0 * R), cnt = (int)(len * R);
        const double rel = std::min(0.08, len * 0.35);
        for (int i = 0; i < cnt && i0 + i < n; ++i) {
            double t = (double)i / R;
            double env = std::min(1.0, t / 0.012) * std::exp(-t / tau);
            if (t > len - rel) env *= (len - t) / rel;
            double bright = 0.3 + 0.7 * std::exp(-t / 0.4);
            double vib = 0.03 * std::sin(TWO_PI * 5.5 * t) * std::min(1.0, std::max(0.0, (t - 0.35) / 0.3));
            double sum = 0;
            for (int k = 1; k <= harmonics && f * k < 7500; ++k)
                sum += std::pow((double)k, -0.8) * std::exp(-(k - 1) * (1.25 - bright) * 0.4) *
                       std::sin(k * (TWO_PI * f * t + vib));
            s.data[i0 + i] += (float)(sum * env * gain);
        }
    };
    // "Ta": a short brass stab
    for (double f : {392.00, 523.25, 659.25}) brass(f, 0.0, 0.16, 0.30, 0.20f, 8);
    brass(261.63, 0.0, 0.16, 0.30, 0.16f, 6);
    // "da-da-da-da-da-da": a quick rising run
    const double run[6] = {392.00, 523.25, 659.25, 783.99, 659.25, 783.99};
    for (int i = 0; i < 6; ++i) {
        double t0 = 0.24 + i * 0.125;
        double len = (i == 5) ? 0.17 : 0.11;
        brass(run[i], t0, len, 0.4, 0.26f, 8);
        brass(run[i] * 0.5, t0, len, 0.4, 0.10f, 4);            // an octave lower for body
    }
    // a quick stab leading into the finale
    for (double f : {783.99, 1046.50}) brass(f, 0.96, 0.10, 0.3, 0.14f, 6);
    // "DAAA!": the big final chord (each note also has a slightly detuned copy for width)
    for (double f : {523.25, 659.25, 783.99, 1046.50}) {
        brass(f, FINAL, TOTAL - FINAL - 0.05, 1.0, 0.17f, 8);
        brass(f * 1.004, FINAL, TOTAL - FINAL - 0.05, 1.0, 0.08f, 4);
    }
    brass(261.63, FINAL, TOTAL - FINAL - 0.05, 1.0, 0.22f, 8);
    brass(130.81, FINAL, TOTAL - FINAL - 0.05, 1.0, 0.12f, 4);
    // glitter after the finale hits
    for (int p = 0; p < 26; ++p) {
        double t0 = FINAL + 0.05 + 1.6 * (rnd() * 0.5 + 0.5), f = 2400 + 3600 * (rnd() * 0.5 + 0.5);
        double tau = 0.05 + 0.07 * (rnd() * 0.5 + 0.5);
        int i0 = (int)(t0 * R);
        for (int i = 0; i < (int)(0.4 * R) && i0 + i < n; ++i) {
            double t = (double)i / R;
            s.data[i0 + i] += (float)(0.045 * std::sin(TWO_PI * f * t) * std::exp(-t / tau) * std::min(1.0, t / 0.003));
        }
    }
    // soft cymbal swell under the finale
    float prev = 0;
    for (int i = (int)(FINAL * R); i < n; ++i) {
        float w = rnd();
        float hp = w - prev; prev = w;
        double t = (double)i / R - FINAL;
        s.data[i] += (float)(hp * 0.07 * std::exp(-t / 0.5) * std::min(1.0, t / 0.01));
    }
    float pk = 0;
    for (float v : s.data) pk = std::max(pk, std::fabs(v));
    const int fade = (int)(0.12 * R);
    for (int i = 0; i < n; ++i) {
        float g = 0.8f / std::max(pk, 1e-6f);
        if (i > n - fade) g *= (float)(n - i) / fade;
        s.data[i] *= g;
    }
}

static void SDLCALL audioCallback(void*, Uint8* stream, int len) {
    float* out = (float*)stream;
    const int frames = len / (int)(2 * sizeof(float));
    std::memset(stream, 0, len);
    for (int v = 0; v < 6; ++v) {
        Voice& vo = g_voices[v];
        if (!vo.sfx) continue;
        const std::vector<float>& d = vo.sfx->data;
        const double step = (double)vo.sfx->rate / g_audioRate;
        for (int i = 0; i < frames; ++i) {
            int ip = (int)vo.pos;
            if (ip + 1 >= (int)d.size()) { vo.sfx = nullptr; break; }
            float f = (float)(vo.pos - ip);
            float x = (d[ip] * (1.0f - f) + d[ip + 1] * f) * vo.gain;
            out[i * 2] += x;
            out[i * 2 + 1] += x;
            vo.pos += step;
        }
    }
    for (int i = 0; i < frames * 2; ++i) out[i] = std::tanh(out[i]);   // soft limiter
}

void audioInit() {
    g_sfxBoom.rate = EXPLOSION_RATE;
    g_sfxBoom.data.resize(EXPLOSION_SAMPLES);
    for (size_t i = 0; i < g_sfxBoom.data.size(); ++i) g_sfxBoom.data[i] = g_explosion[i] / 32768.0f;
    makeFanfare(g_sfxTada);

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "Audio unavailable (the game runs silent): %s\n", SDL_GetError());
        return;
    }
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = 44100;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audioCallback;
    g_audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);   // SDL converts to what the device needs
    if (!g_audioDev) {
        std::fprintf(stderr, "No audio device (the game runs silent): %s\n", SDL_GetError());
        return;
    }
    g_audioRate = have.freq;
    SDL_PauseAudioDevice(g_audioDev, 0);
}

static void audioPlay(const Sfx& sfx, float gain) {
    if (!g_audioDev) return;
    SDL_LockAudioDevice(g_audioDev);
    int slot = 0;
    for (int i = 0; i < 6; ++i) {
        if (!g_voices[i].sfx) { slot = i; break; }
        if (g_voices[i].pos > g_voices[slot].pos) slot = i;     // none free: replace the oldest
    }
    g_voices[slot].sfx = &sfx;
    g_voices[slot].pos = 0;
    g_voices[slot].gain = gain;
    SDL_UnlockAudioDevice(g_audioDev);
}

void audioPlayExplosion() { audioPlay(g_sfxBoom, 0.9f); }   // a player crashed
void audioPlayTada() { audioPlay(g_sfxTada, 0.9f); }        // somebody won the match

void audioShutdown() {
    if (g_audioDev) { SDL_CloseAudioDevice(g_audioDev); g_audioDev = 0; }
}

