#pragma once
#include "GameState.h"
#include "Board.h"
#include "types.h"

class Evaluation {
public:
    static int evaluate(const GameState& state);

private:
    static const int PAWN_VALUE = 100;
    static const int KNIGHT_VALUE = 320;
    static const int BISHOP_VALUE = 330;
    static const int ROOK_VALUE = 500;
    static const int QUEEN_VALUE = 900;

    static const int pawnPST[64];
    static const int knightPST[64];
    static const int bishopPST[64];
    static const int rookPST[64];
    static const int queenPST[64];
    static const int kingPST[64];

    // In the endgame, Pawns are racing to promote. Push them!
    static const int pawnEndgamePST[64];

    // In the endgame, the King MUST march to the center to fight!
    static const int kingEndgamePST[64];
    
    static inline Square flip(Square sq) {
        return static_cast<Square>(sq ^ 56); 
    }
};