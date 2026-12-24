#pragma once
#include "GameState.h"

// The numbers it adds up are in EvalWeights.h
class Evaluation {
public:
    // How good the position looks for the side to move, in centipawns
    static int evaluate(const GameState& state);

    // One side has only its king left. Without pawns such positions are scored by
    // their own rules, so tools/tune leaves them out
    static bool hasLoneKing(const Board& board);
};
