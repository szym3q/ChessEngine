#pragma once
#include "GameState.h"

// Random keys for hashing, filled by initZobrist()
extern uint64_t pieceKeys[12][64];
extern uint64_t sideKey;
extern uint64_t castlingKeys[16];
extern uint64_t enPassantKeys[8];

inline int pieceIndex(char piece) {
    switch (piece) {
        case 'P': return 0; case 'N': return 1; case 'B': return 2;
        case 'R': return 3; case 'Q': return 4;  case 'K': return 5;
        case 'p': return 6; case 'n': return 7; case 'b': return 8;
        case 'r': return 9; case 'q': return 10; default: return 11;
    }
}

inline uint64_t castlingKey(const GameState& state) {
    return castlingKeys[(state.whiteKingSide ? 1 : 0) | (state.whiteQueenSide ? 2 : 0) | (state.blackKingSide ? 4 : 0) | (state.blackQueenSide ? 8 : 0)];
}

inline uint64_t enPassantKey(const GameState& state) {
    return state.enPassantSquare == -1 ? 0 : enPassantKeys[state.enPassantSquare % 8];
}
