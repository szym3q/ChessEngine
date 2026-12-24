#include "GameState.h"
#include "Search.h"
#include <sstream>
#include <algorithm>
#include <cctype>

GameState::GameState() : sideToMove(WHITE), whiteKingSide(true), whiteQueenSide(true), blackKingSide(true), blackQueenSide(true), enPassantSquare(-1), halfmoveClock(0) {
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

    // Some programs leave the last two fields out
    halfmoveClock = 0;
    for (char c : halfmove) if (std::isdigit(c)) halfmoveClock = std::min(halfmoveClock * 10 + (c - '0'), 1000);

    if (enPassantSquareStr.size() == 2) {
        int f = enPassantSquareStr[0] - 'a';
        int r = enPassantSquareStr[1] - '1';
        enPassantSquare = r * 8 + f;
    }

    hash = generateHash(*this);
}

bool GameState::isValidFEN(const std::string& fen) {
    std::istringstream ss(fen);
    std::string placement, color, castling = "-", enPassant = "-";
    ss >> placement >> color >> castling >> enPassant;
    if (color != "w" && color != "b") return false;

    std::string squares; // a8 to h1
    int ranks = 0, file = 0;
    for (char c : placement + "/") {
        if (c == '/') {
            if (file != 8) return false;
            file = 0;
            ranks++;
        } else if (c >= '1' && c <= '8') {
            squares.append(c - '0', '.');
            file += c - '0';
        } else if (std::string("PNBRQKpnbrqk").find(c) != std::string::npos) {
            squares += c;
            file++;
        } else return false;
    }
    if (ranks != 8 || squares.size() != 64) return false;
    if (std::count(squares.begin(), squares.end(), 'K') != 1 || std::count(squares.begin(), squares.end(), 'k') != 1) return false;
    for (int i = 0; i < 8; i++) // no pawns on the first and last rank
        for (char c : {squares[i], squares[56 + i]}) if (c == 'P' || c == 'p') return false;

    // Castling needs the king and rook on their first squares
    if (castling != "-")
        for (char c : castling) {
            const bool white = c == 'K' || c == 'Q';
            const int first = white ? 56 : 0;
            if (c != 'K' && c != 'Q' && c != 'k' && c != 'q') return false;
            if (squares[first + 4] != (white ? 'K' : 'k')) return false;
            if (squares[first + (c == 'K' || c == 'k' ? 7 : 0)] != (white ? 'R' : 'r')) return false;
        }
    // En passant: the square behind a pawn that just moved two steps
    if (enPassant != "-") {
        if (enPassant.size() != 2 || enPassant[0] < 'a' || enPassant[0] > 'h') return false;
        const int f = enPassant[0] - 'a';
        if (color == "w" ? (enPassant[1] != '6' || squares[3 * 8 + f] != 'p') : (enPassant[1] != '3' || squares[4 * 8 + f] != 'P')) return false;
    }

    // The side that just moved can't have left its king in check
    GameState state;
    state.loadFEN(fen);
    const bool whiteMoves = state.sideToMove == WHITE;
    const Bitboard king = whiteMoves ? state.board.blackKing : state.board.whiteKing;
    return !state.board.isSquareAttacked(static_cast<Square>(__builtin_ctzll(king)), state.sideToMove);
}
