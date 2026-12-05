#include "input.hpp"

#include "config.hpp"

struct Pad {
    SDL_GameController* ctrl = nullptr;
    SDL_JoystickID id = -1;
};
static Pad g_pads[MAX_PLAYERS];

int padSlotOf(SDL_JoystickID id) {
    for (int k = 0; k < MAX_PLAYERS; ++k)
        if (g_pads[k].ctrl && g_pads[k].id == id) return k;
    return -1;
}

void openPad(int deviceIndex) {
    if (!SDL_IsGameController(deviceIndex)) return;
    SDL_GameController* c = SDL_GameControllerOpen(deviceIndex);
    if (!c) return;
    SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
    if (padSlotOf(id) >= 0) {            // already known (startup scan + "added" event)
        SDL_GameControllerClose(c);
        return;
    }
    for (int k = 0; k < MAX_PLAYERS; ++k)
        if (!g_pads[k].ctrl) {
            g_pads[k].ctrl = c;
            g_pads[k].id = id;
            return;
        }
    SDL_GameControllerClose(c);          // more than six controllers: ignore the rest
}

void closePad(SDL_JoystickID id) {
    int k = padSlotOf(id);
    if (k < 0) return;
    SDL_GameControllerClose(g_pads[k].ctrl);
    g_pads[k].ctrl = nullptr;
    g_pads[k].id = -1;
}

void closeAllPads() {
    for (int k = 0; k < MAX_PLAYERS; ++k)
        if (g_pads[k].ctrl) {
            SDL_GameControllerClose(g_pads[k].ctrl);
            g_pads[k].ctrl = nullptr;
        }
}

bool padHeld(int slot, SDL_GameControllerButton button) {
    return g_pads[slot].ctrl && SDL_GameControllerGetButton(g_pads[slot].ctrl, button) != 0;
}
