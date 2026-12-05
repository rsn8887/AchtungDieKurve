#pragma once
// Sound: a fire-explosion sound (explosion.cpp) when a player crashes, and a "Ta-da-da-da-da-DAAA!"
// fanfare (synthesized at start-up) when somebody wins the match. A tiny mixer plays them
// through an SDL audio callback; without a sound device the game runs silent.

void audioInit();
void audioShutdown();
void audioPlayExplosion();   // a player crashed
void audioPlayTada();        // somebody won the match
