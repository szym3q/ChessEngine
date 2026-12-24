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

    // moves by either side since the last capture or pawn move: at 100 the game is a draw (50-move rule).
    // Not part of the hash
    int halfmoveClock;

    // Zobrist hash of the board, side to move, castling rights and en passant square. makeMove keeps it up to date; if you change
    // the state by hand, set it with generateHash()
    uint64_t hash;

    void loadFEN(const std::string& fen);
    // Check text from outside (like the clipboard) with this first: loadFEN trusts what it gets
    static bool isValidFEN(const std::string& fen);
};