#pragma once
#include "GameState.h"
#include "Move.h"
#include <string>

// Converts a Move to a standard coordinate string (e.g., "e2e4", "e7e8q")
std::string moveToStr(const Move& move);

// The main loop that listens for commands from the GUI
void uciLoop();