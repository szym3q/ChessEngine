#include "Game.h"
#include "Zobrist.h"

// Helper to remove a specific piece from the board (and from the hash)
static void removePiece(GameState& state, Square sq, char piece) {
    Board& board = state.board;
    state.hash ^= pieceKeys[pieceIndex(piece)][sq];
    switch (piece) {
        case 'P': board.whitePawns = clearBit(board.whitePawns, sq); break;
        case 'N': board.whiteKnights = clearBit(board.whiteKnights, sq); break;
        case 'B': board.whiteBishops = clearBit(board.whiteBishops, sq); break;
        case 'R': board.whiteRooks = clearBit(board.whiteRooks, sq); break;
        case 'Q': board.whiteQueens = clearBit(board.whiteQueens, sq); break;
        case 'K': board.whiteKing = clearBit(board.whiteKing, sq); break;
        case 'p': board.blackPawns = clearBit(board.blackPawns, sq); break;
        case 'n': board.blackKnights = clearBit(board.blackKnights, sq); break;
        case 'b': board.blackBishops = clearBit(board.blackBishops, sq); break;
        case 'r': board.blackRooks = clearBit(board.blackRooks, sq); break;
        case 'q': board.blackQueens = clearBit(board.blackQueens, sq); break;
        case 'k': board.blackKing = clearBit(board.blackKing, sq); break;
    }
}

// Helper to add a specific piece to the board (and to the hash)
static void addPiece(GameState& state, Square sq, char piece) {
    Board& board = state.board;
    state.hash ^= pieceKeys[pieceIndex(piece)][sq];
    switch (piece) {
        case 'P': board.whitePawns = setBit(board.whitePawns, sq); break;
        case 'N': board.whiteKnights = setBit(board.whiteKnights, sq); break;
        case 'B': board.whiteBishops = setBit(board.whiteBishops, sq); break;
        case 'R': board.whiteRooks = setBit(board.whiteRooks, sq); break;
        case 'Q': board.whiteQueens = setBit(board.whiteQueens, sq); break;
        case 'K': board.whiteKing = setBit(board.whiteKing, sq); break;
        case 'p': board.blackPawns = setBit(board.blackPawns, sq); break;
        case 'n': board.blackKnights = setBit(board.blackKnights, sq); break;
        case 'b': board.blackBishops = setBit(board.blackBishops, sq); break;
        case 'r': board.blackRooks = setBit(board.blackRooks, sq); break;
        case 'q': board.blackQueens = setBit(board.blackQueens, sq); break;
        case 'k': board.blackKing = setBit(board.blackKing, sq); break;
    }
}

bool makeMove(GameState& state, const Move& move) {
    Board& board = state.board;
    Side us = state.sideToMove;
    Side them = (us == WHITE) ? BLACK : WHITE;
    
    char myPiece = (us == WHITE) ? move.piece : std::tolower(move.piece);
    
    // Take the old castling rights and en passant square out of the hash; the new ones go in below
    state.hash ^= castlingKey(state) ^ enPassantKey(state);

    removePiece(state, move.from, myPiece);
    
    // captures
    if (move.captured != '.' && move.captured != 'c' && move.captured != 'e') {
        char enemyPiece = board.getPieceAt(move.to); 
        removePiece(state, move.to, enemyPiece);
    }
    
    // En Passant 
    if (move.captured == 'e') {
        Square epPawnSq = static_cast<Square>((us == WHITE) ? move.to - 8 : move.to + 8);
        removePiece(state, epPawnSq, (us == WHITE) ? 'p' : 'P');
    }
    
    // Promotions
    if (move.promotion != '.') {
        char promPiece = (us == WHITE) ? move.promotion : std::tolower(move.promotion);
        addPiece(state, move.to, promPiece);
    } else {
        addPiece(state, move.to, myPiece);
    }
    
    // castling 
    if (move.captured == 'c') {
        if (move.to == G1) { removePiece(state, H1, 'R'); addPiece(state, F1, 'R'); }      // White King Side
        else if (move.to == C1) { removePiece(state, A1, 'R'); addPiece(state, D1, 'R'); } // White Queen Side
        else if (move.to == G8) { removePiece(state, H8, 'r'); addPiece(state, F8, 'r'); } // Black King Side
        else if (move.to == C8) { removePiece(state, A8, 'r'); addPiece(state, D8, 'r'); } // Black Queen Side
    }
    
    // uppdate En Passant Target Square
    state.enPassantSquare = -1;
    if (move.piece == 'P' || move.piece == 'p') {
        int diff = move.to - move.from;
        if (diff == 16) state.enPassantSquare = move.from + 8; // White double push
        else if (diff == -16) state.enPassantSquare = move.from - 8; // Black double push
    }
    
    // pdate Castling Rights
    if (move.from == E1) { state.whiteKingSide = false; state.whiteQueenSide = false; }
    if (move.from == E8) { state.blackKingSide = false; state.blackQueenSide = false; }
    
    if (move.from == H1 || move.to == H1) state.whiteKingSide = false;
    if (move.from == A1 || move.to == A1) state.whiteQueenSide = false;
    if (move.from == H8 || move.to == H8) state.blackKingSide = false;
    if (move.from == A8 || move.to == A8) state.blackQueenSide = false;
    
    //Swap Turns
    state.sideToMove = them;
    state.hash ^= castlingKey(state) ^ enPassantKey(state) ^ sideKey;
    
    const bool isCapture = move.captured != '.' && move.captured != 'c';
    const bool isPawnMove = move.piece == 'P' || move.piece == 'p';
    state.halfmoveClock = isCapture || isPawnMove ? 0 : state.halfmoveClock + 1;

    // legality check: Did this move leave our King in check?
    Bitboard myKingBoard = (us == WHITE) ? board.whiteKing : board.blackKing;
    if (myKingBoard == 0) return false; // Fail-safe (should never happen in normal chess)
    
    Square myKingSq = static_cast<Square>(__builtin_ctzll(myKingBoard));
    
    // If the square our king is on is attacked by the opponent, the move was illegal
    if (board.isSquareAttacked(myKingSq, them)) {
        return false; 
    }
    
    return true; //ok 
}
