#pragma once
// Game controllers: slot k steers player k. Slots are filled in connection order.

#include <SDL.h>

void openPad(int deviceIndex);
void closePad(SDL_JoystickID id);
void closeAllPads();
int padSlotOf(SDL_JoystickID id);
bool padHeld(int slot, SDL_GameControllerButton button);
