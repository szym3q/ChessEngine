#pragma once
#include "GameState.h"

void initMagics();

Bitboard getBishopAttacks(Square sq, Bitboard blockers);
Bitboard getRookAttacks(Square sq, Bitboard blockers);

inline Bitboard getQueenAttacks(Square sq, Bitboard blockers) {
    return getBishopAttacks(sq, blockers) | getRookAttacks(sq, blockers);
}