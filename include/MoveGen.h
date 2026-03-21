#pragma once
#include <vector>
#include "Board.h"
#include "Move.h"
#include "GameState.h"

class MoveGen {
public:
    static std::vector<Move> generateMoves(const GameState& state);
};