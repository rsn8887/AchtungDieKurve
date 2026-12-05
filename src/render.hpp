#pragma once
// Drawing: the playfield, title screen, arena frame, score column and win bar, and the winner's coin.

#include <SDL.h>

void render(SDL_Renderer* r, SDL_Texture* field);   // one complete frame (ends with SDL_RenderPresent)

// winner's coin (coin.cpp)
void initCoin(SDL_Renderer* r);   // call after initText()
void drawCoin(SDL_Renderer* r);
void freeCoin();
