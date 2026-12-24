#include "GameState.h"
#include "Search.h"
#include <sstream>
#include <cctype>

GameState::GameState() : sideToMove(WHITE), whiteKingSide(true), whiteQueenSide(true), blackKingSide(true), blackQueenSide(true), enPassantSquare(-1) {
    board.createStartPosition();
    hash = generateHash(*this);
}

void GameState::loadFEN(const std::string& fen) {
    board.clear();
    whiteKingSide = whiteQueenSide = blackKingSide = blackQueenSide = false;
    enPassantSquare = -1;

    std::istringstream ss(fen);
    std::string placement, color, castling, enPassantSquareStr, halfmove, fullmove;
    
    //FEN parsing
    ss >> placement >> color >> castling >> enPassantSquareStr >> halfmove >> fullmove;

    
    int rank = 7;
    int file = 0;
    for (char c : placement) {
        if (c == '/') {
            rank--;
            file = 0;
        } else if (std::isdigit(c)) {
            file += (c - '0'); 
        } else {
            Square sq = static_cast<Square>(rank * 8 + file);
            switch (c) {
                case 'P': board.whitePawns   = setBit(board.whitePawns, sq); break;
                case 'N': board.whiteKnights = setBit(board.whiteKnights, sq); break;
                case 'B': board.whiteBishops = setBit(board.whiteBishops, sq); break;
                case 'R': board.whiteRooks   = setBit(board.whiteRooks, sq); break;
                case 'Q': board.whiteQueens  = setBit(board.whiteQueens, sq); break;
                case 'K': board.whiteKing    = setBit(board.whiteKing, sq); break;
                case 'p': board.blackPawns   = setBit(board.blackPawns, sq); break;
                case 'n': board.blackKnights = setBit(board.blackKnights, sq); break;
                case 'b': board.blackBishops = setBit(board.blackBishops, sq); break;
                case 'r': board.blackRooks   = setBit(board.blackRooks, sq); break;
                case 'q': board.blackQueens  = setBit(board.blackQueens, sq); break;
                case 'k': board.blackKing    = setBit(board.blackKing, sq); break;
            }
            file++;
        }
    }

    sideToMove = (color == "w") ? WHITE : BLACK;

    if (castling != "-") {
        for (char c : castling) {
            if (c == 'K') whiteKingSide = true;
            if (c == 'Q') whiteQueenSide = true;
            if (c == 'k') blackKingSide = true;
            if (c == 'q') blackQueenSide = true;
        }
    }

    if (enPassantSquareStr != "-") {
        int f = enPassantSquareStr[0] - 'a';
        int r = enPassantSquareStr[1] - '1';
        enPassantSquare = r * 8 + f;
    }

    hash = generateHash(*this);
}