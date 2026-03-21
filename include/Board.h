#pragma once
#include "types.h"
#include <iostream>

class Board
{
public:    
    Bitboard whitePawns;
    Bitboard whiteKnights;
    Bitboard whiteBishops;
    Bitboard whiteRooks;
    Bitboard whiteQueens;
    Bitboard whiteKing;

    Bitboard blackPawns;
    Bitboard blackKnights;
    Bitboard blackBishops;
    Bitboard blackRooks;
    Bitboard blackQueens;
    Bitboard blackKing;

    Occupancy getOccupancy() const;
    void createStartPosition();
    bool isSquareAttacked(Square sq, Side attackerSide) const;
    void clear();

    inline char getPieceAt(Square sq) const {
        if (getBit(whitePawns, sq)) return 'P';
        if (getBit(whiteKnights, sq)) return 'N';
        if (getBit(whiteBishops, sq)) return 'B';
        if (getBit(whiteRooks, sq)) return 'R';
        if (getBit(whiteQueens, sq)) return 'Q';
        if (getBit(whiteKing, sq)) return 'K';

        if (getBit(blackPawns, sq)) return 'p';
        if (getBit(blackKnights, sq)) return 'n';
        if (getBit(blackBishops, sq)) return 'b';
        if (getBit(blackRooks, sq)) return 'r';
        if (getBit(blackQueens, sq)) return 'q';
        if (getBit(blackKing, sq)) return 'k';

        return '.';
    }

    inline void printBoard() {
        std::cout << "\n";

        for (int rank = 7; rank >= 0; --rank) {
            std::cout << rank + 1 << "  "; 

            for (int file = 0; file < 8; ++file) {
                Square sq = static_cast<Square>(rank * 8 + file);
                std::cout << getPieceAt(sq) << " ";
            }

            std::cout << "\n";
        }

        std::cout << "\n   a b c d e f g h\n\n";
    }
};