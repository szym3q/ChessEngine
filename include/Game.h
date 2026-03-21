#pragma once
#include "GameState.h"
#include "Move.h"

// Returns true if the move is strictly legal
bool makeMove(GameState& state, const Move& move);