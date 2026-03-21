#pragma once
#include "types.h"
#include "Board.h"
#include <string>


class GameState {
public:
    GameState() : sideToMove(WHITE), whiteKingSide(true), whiteQueenSide(true), blackKingSide(true), blackQueenSide(true), enPassantSquare(-1) {
        board.createStartPosition();
    }
    Board board;

    Side sideToMove;

    // castling rights
    bool whiteKingSide;
    bool whiteQueenSide;
    bool blackKingSide;
    bool blackQueenSide;

    // en passant target square (-1 if none)
    int enPassantSquare;

    void loadFEN(const std::string& fen);
};