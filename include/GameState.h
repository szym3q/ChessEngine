#pragma once
#include "types.h"
#include "Board.h"
#include <string>


class GameState {
public:
    GameState(); // the start position. Call initZobrist() first, or the hash is wrong
    Board board;

    Side sideToMove;

    // castling rights
    bool whiteKingSide;
    bool whiteQueenSide;
    bool blackKingSide;
    bool blackQueenSide;

    // en passant target square (-1 if none)
    int enPassantSquare;

    // Zobrist hash of everything above. makeMove keeps it up to date; if you change
    // the state by hand, set it with generateHash()
    uint64_t hash;

    void loadFEN(const std::string& fen);
};