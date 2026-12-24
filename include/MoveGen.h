#pragma once
#include "Board.h"
#include "Move.h"
#include "GameState.h"

Bitboard getKnightAttacks(Square sq);
Bitboard getKingAttacks(Square sq);

class MoveGen {
public:
    static MoveList generateMoves(const GameState& state);
    // Only captures and promotions to a queen, in the same order
    static MoveList generateCaptures(const GameState& state);
};