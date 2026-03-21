#include "types.h"
#include "Board.h"
#include "Magics.h"

//  BITBOARD CONSTANTS 
const Bitboard FILE_A = 0x0101010101010101ULL;
const Bitboard FILE_H = 0x8080808080808080ULL;
const Bitboard FILE_AB = 0x0303030303030303ULL;
const Bitboard FILE_GH = 0xC0C0C0C0C0C0C0C0ULL;

// lepaer hlperoers: O(1) checks 
static Bitboard getKnightAttacks(Square sq) {
    Bitboard n = 1ULL << sq;
    Bitboard l1 = (n >> 1) & ~FILE_H;
    Bitboard l2 = (n >> 2) & ~FILE_GH;
    Bitboard r1 = (n << 1) & ~FILE_A;
    Bitboard r2 = (n << 2) & ~FILE_AB;
    Bitboard h1 = l1 | r1;
    Bitboard h2 = l2 | r2;
    return (h1 << 16) | (h1 >> 16) | (h2 << 8) | (h2 >> 8);
}

static Bitboard getKingAttacks(Square sq) {
    Bitboard k = 1ULL << sq;
    Bitboard l = (k >> 1) & ~FILE_H;
    Bitboard r = (k << 1) & ~FILE_A;
    Bitboard h = k | l | r;
    return (h << 8) | (h >> 8) | l | r;
}

// --- BOARD FUNCTIONS ---
void Board::createStartPosition() {
    this->whitePawns = 0x000000000000FF00ULL;
    this->blackPawns = 0x00FF000000000000ULL;
    this->whiteRooks = 0x0000000000000081ULL;
    this->blackRooks = 0x8100000000000000ULL;
    this->whiteKnights = 0x0000000000000042ULL;
    this->blackKnights = 0x4200000000000000ULL;
    this->whiteBishops = 0x0000000000000024ULL;
    this->blackBishops = 0x2400000000000000ULL;
    this->whiteQueens = 0x0000000000000008ULL;
    this->blackQueens = 0x0800000000000000ULL;
    this->whiteKing = 0x0000000000000010ULL;
    this->blackKing = 0x1000000000000000ULL;
}

Occupancy Board::getOccupancy() const {
    Occupancy occ;
    occ.whitePieces = this->whitePawns | this->whiteKnights | this->whiteBishops | this->whiteRooks | this->whiteQueens | this->whiteKing;
    occ.blackPieces = this->blackPawns | this->blackKnights | this->blackBishops | this->blackRooks | this->blackQueens | this->blackKing;
    occ.allPieces = occ.whitePieces | occ.blackPieces;
    return occ;        
}

void Board::clear() {
    whitePawns = whiteKnights = whiteBishops = whiteRooks = whiteQueens = whiteKing = 0ULL;
    blackPawns = blackKnights = blackBishops = blackRooks = blackQueens = blackKing = 0ULL;
}

//  CHECKER FOR WHETHER A GIVEN SQUARE IS ATTACKED BY THE OPPONENT
bool Board::isSquareAttacked(Square sq, Side attackerSide) const {
    Bitboard target = 1ULL << sq;
    Occupancy occ = getOccupancy();
    
    if (attackerSide == WHITE) {
        // 1. Check White Pawns (Attacking "up" means we shift the target "down" to look for pawns)
        Bitboard pawnAttacks = ((target & ~FILE_A) >> 9) | ((target & ~FILE_H) >> 7);
        if (pawnAttacks & whitePawns) return true;
        
        // 2. Check White Knights & King
        if (getKnightAttacks(sq) & whiteKnights) return true;
        if (getKingAttacks(sq) & whiteKing) return true;
        
        //MAGICS
        // 3. Check White Bishops & Queens 
        if (getBishopAttacks(sq, occ.allPieces) & (whiteBishops | whiteQueens)) return true;
        
        // 4. Check White Rooks & Queens 
        if (getRookAttacks(sq, occ.allPieces) & (whiteRooks | whiteQueens)) return true;
        
    } else {
        // 1. Check Black Pawns (Attacking "down" means we shift the target "up" to look for pawns)
        Bitboard pawnAttacks = ((target & ~FILE_A) << 7) | ((target & ~FILE_H) << 9);
        if (pawnAttacks & blackPawns) return true;
        
        // 2. Check Black Knights & King
        if (getKnightAttacks(sq) & blackKnights) return true;
        if (getKingAttacks(sq) & blackKing) return true;
        
        // 3. Check Black Bishops & Queens 
        if (getBishopAttacks(sq, occ.allPieces) & (blackBishops | blackQueens)) return true;
        
        // 4. Check Black Rooks & Queens 
        if (getRookAttacks(sq, occ.allPieces) & (blackRooks | blackQueens)) return true;
    }
    
    return false; // Square is completely safe
}