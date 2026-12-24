#include "MoveGen.h"
#include "Magics.h"

// --- BITBOARD CONSTANTS ---
const Bitboard FILE_A = 0x0101010101010101ULL;
const Bitboard FILE_H = 0x8080808080808080ULL;
const Bitboard FILE_AB = 0x0303030303030303ULL;
const Bitboard FILE_GH = 0xC0C0C0C0C0C0C0C0ULL;

// leaper attack helpers (O(1) Time) 
Bitboard getKnightAttacks(Square sq) {
    Bitboard n = 1ULL << sq;
    Bitboard l1 = (n >> 1) & ~FILE_H;
    Bitboard l2 = (n >> 2) & ~FILE_GH;
    Bitboard r1 = (n << 1) & ~FILE_A;
    Bitboard r2 = (n << 2) & ~FILE_AB;
    Bitboard h1 = l1 | r1;
    Bitboard h2 = l2 | r2;
    return (h1 << 16) | (h1 >> 16) | (h2 << 8) | (h2 >> 8);
}

Bitboard getKingAttacks(Square sq) {
    Bitboard k = 1ULL << sq;
    Bitboard l = (k >> 1) & ~FILE_H;
    Bitboard r = (k << 1) & ~FILE_A;
    Bitboard h = k | l | r;
    return (h << 8) | (h >> 8) | l | r;
}

// --- MAIN MOVE GENERATOR ---
template <bool CAPTURES_ONLY>
static MoveList generate(const GameState& state) {
    MoveList moves;

    Occupancy occ = state.board.getOccupancy();
    Bitboard occupancy = occ.allPieces;
    Bitboard myPieces = (state.sideToMove == WHITE) ? occ.whitePieces : occ.blackPieces;
    Bitboard enemyPieces = (state.sideToMove == WHITE) ? occ.blackPieces : occ.whitePieces;

    // Where pieces may go, and what stands there
    Bitboard targets = CAPTURES_ONLY ? enemyPieces : ~myPieces;
    auto pieceOn = [&](Square sq) { return getBit(enemyPieces, sq) ? state.board.getPieceAt(sq) : '.'; };

    // --- 1. PAWNS ---
    Bitboard pawns = (state.sideToMove == WHITE) ? state.board.whitePawns : state.board.blackPawns;
    char pPiece = (state.sideToMove == WHITE) ? 'P' : 'p'; // The piece actually moving!
    
    while (pawns) {
        Square sq = static_cast<Square>(__builtin_ctzll(pawns));
        Bitboard p = 1ULL << sq;
        
        if (state.sideToMove == WHITE) {
            // Single Push
            if (!((p << 8) & occupancy)) {
                Square to = static_cast<Square>(sq + 8);
                if (sq >= A7) { // Promotion
                    moves.push_back({sq, to, pPiece, '.', 'Q'});
                    if (!CAPTURES_ONLY) {
                        moves.push_back({sq, to, pPiece, '.', 'R'});
                        moves.push_back({sq, to, pPiece, '.', 'B'});
                        moves.push_back({sq, to, pPiece, '.', 'N'});
                    }
                } else if (!CAPTURES_ONLY) {
                    moves.push_back({sq, to, pPiece, '.', '.'});
                    // Double Push
                    if (sq >= A2 && sq <= H2 && !((p << 16) & occupancy)) {
                        moves.push_back({sq, static_cast<Square>(sq + 16), pPiece, '.', '.'});
                    }
                }
            }
            // Captures
            Bitboard attacks = ((p << 7) & ~FILE_H & enemyPieces) | ((p << 9) & ~FILE_A & enemyPieces);
            while (attacks) {
                Square to = static_cast<Square>(__builtin_ctzll(attacks));
                char captured = state.board.getPieceAt(to);
                if (sq >= A7) { 
                    moves.push_back({sq, to, pPiece, captured, 'Q'});
                    moves.push_back({sq, to, pPiece, captured, 'R'});
                    moves.push_back({sq, to, pPiece, captured, 'B'});
                    moves.push_back({sq, to, pPiece, captured, 'N'});
                } else {
                    moves.push_back({sq, to, pPiece, captured, '.'});
                }
                attacks &= attacks - 1;
            }
            // En Passant
            if (state.enPassantSquare != -1) {
                if ((sq % 8 > 0 && state.enPassantSquare == sq + 7) || (sq % 8 < 7 && state.enPassantSquare == sq + 9)) {
                    moves.push_back({sq, static_cast<Square>(state.enPassantSquare), pPiece, 'e', '.'}); 
                }
            }
        } 
        else { // BLACK PAWNS
            // Single Push
            if (!((p >> 8) & occupancy)) {
                Square to = static_cast<Square>(sq - 8);
                if (sq <= H2) { // Promotion
                    moves.push_back({sq, to, pPiece, '.', 'q'});
                    if (!CAPTURES_ONLY) {
                        moves.push_back({sq, to, pPiece, '.', 'r'});
                        moves.push_back({sq, to, pPiece, '.', 'b'});
                        moves.push_back({sq, to, pPiece, '.', 'n'});
                    }
                } else if (!CAPTURES_ONLY) {
                    moves.push_back({sq, to, pPiece, '.', '.'});
                    // Double Push
                    if (sq >= A7 && sq <= H7 && !((p >> 16) & occupancy)) {
                        moves.push_back({sq, static_cast<Square>(sq - 16), pPiece, '.', '.'});
                    }
                }
            }
            // Captures
            Bitboard attacks = ((p >> 9) & ~FILE_H & enemyPieces) | ((p >> 7) & ~FILE_A & enemyPieces);
            while (attacks) {
                Square to = static_cast<Square>(__builtin_ctzll(attacks));
                char captured = state.board.getPieceAt(to);
                if (sq <= H2) { 
                    moves.push_back({sq, to, pPiece, captured, 'q'});
                    moves.push_back({sq, to, pPiece, captured, 'r'});
                    moves.push_back({sq, to, pPiece, captured, 'b'});
                    moves.push_back({sq, to, pPiece, captured, 'n'});
                } else {
                    moves.push_back({sq, to, pPiece, captured, '.'});
                }
                attacks &= attacks - 1;
            }
            // En Passant
            if (state.enPassantSquare != -1) {
                if ((sq % 8 > 0 && state.enPassantSquare == sq - 9) || (sq % 8 < 7 && state.enPassantSquare == sq - 7)) {
                    moves.push_back({sq, static_cast<Square>(state.enPassantSquare), pPiece, 'e', '.'}); 
                }
            }
        }
        pawns &= pawns - 1; 
    }

    // --- 2. KNIGHTS ---
    Bitboard knights = (state.sideToMove == WHITE) ? state.board.whiteKnights : state.board.blackKnights;
    char nPiece = (state.sideToMove == WHITE) ? 'N' : 'n';
    while (knights) {
        Square sq = static_cast<Square>(__builtin_ctzll(knights));
        Bitboard attacks = getKnightAttacks(sq) & targets;
        while (attacks) {
            Square to = static_cast<Square>(__builtin_ctzll(attacks));
            moves.push_back({sq, to, nPiece, pieceOn(to), '.'});
            attacks &= attacks - 1;
        }
        knights &= knights - 1;
    }

    // --- 3. BISHOPS ---
    Bitboard bishops = (state.sideToMove == WHITE) ? state.board.whiteBishops : state.board.blackBishops;
    char bPiece = (state.sideToMove == WHITE) ? 'B' : 'b';
    while (bishops) {
        Square sq = static_cast<Square>(__builtin_ctzll(bishops));
        Bitboard attacks = getBishopAttacks(sq, occupancy) & targets;
        while (attacks) {
            Square to = static_cast<Square>(__builtin_ctzll(attacks));
            moves.push_back({sq, to, bPiece, pieceOn(to), '.'});
            attacks &= attacks - 1;
        }
        bishops &= bishops - 1;
    }

    // --- 4. ROOKS ---
    Bitboard rooks = (state.sideToMove == WHITE) ? state.board.whiteRooks : state.board.blackRooks;
    char rPiece = (state.sideToMove == WHITE) ? 'R' : 'r';
    while (rooks) {
        Square sq = static_cast<Square>(__builtin_ctzll(rooks));
        Bitboard attacks = getRookAttacks(sq, occupancy) & targets;
        while (attacks) {
            Square to = static_cast<Square>(__builtin_ctzll(attacks));
            moves.push_back({sq, to, rPiece, pieceOn(to), '.'});
            attacks &= attacks - 1;
        }
        rooks &= rooks - 1;
    }

    // --- 5. QUEENS ---
    Bitboard queens = (state.sideToMove == WHITE) ? state.board.whiteQueens : state.board.blackQueens;
    char qPiece = (state.sideToMove == WHITE) ? 'Q' : 'q';
    while (queens) {
        Square sq = static_cast<Square>(__builtin_ctzll(queens));
        Bitboard attacks = getQueenAttacks(sq, occupancy) & targets;
        while (attacks) {
            Square to = static_cast<Square>(__builtin_ctzll(attacks));
            moves.push_back({sq, to, qPiece, pieceOn(to), '.'});
            attacks &= attacks - 1;
        }
        queens &= queens - 1;
    }

    // --- 6. KING & CASTLING ---
    Bitboard king = (state.sideToMove == WHITE) ? state.board.whiteKing : state.board.blackKing;
    char kPiece = (state.sideToMove == WHITE) ? 'K' : 'k';
    if (king) {
        Square sq = static_cast<Square>(__builtin_ctzll(king));
        Bitboard attacks = getKingAttacks(sq) & targets;
        while (attacks) {
            Square to = static_cast<Square>(__builtin_ctzll(attacks));
            moves.push_back({sq, to, kPiece, pieceOn(to), '.'});
            attacks &= attacks - 1;
        }

        Side them = (state.sideToMove == WHITE) ? BLACK : WHITE;
        if (CAPTURES_ONLY) {
            // castling is neither
        } else if (state.sideToMove == WHITE) {
            if (state.whiteKingSide && !(occupancy & 0x60ULL) && 
                !const_cast<Board&>(state.board).isSquareAttacked(E1, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(F1, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(G1, them)) {
                moves.push_back({E1, G1, kPiece, 'c', '.'}); 
            }
            if (state.whiteQueenSide && !(occupancy & 0xEULL) && 
                !const_cast<Board&>(state.board).isSquareAttacked(E1, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(D1, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(C1, them)) {
                moves.push_back({E1, C1, kPiece, 'c', '.'});
            }
        } else {
            if (state.blackKingSide && !(occupancy & 0x6000000000000000ULL) && 
                !const_cast<Board&>(state.board).isSquareAttacked(E8, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(F8, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(G8, them)) {
                moves.push_back({E8, G8, kPiece, 'c', '.'});
            }
            if (state.blackQueenSide && !(occupancy & 0x0E00000000000000ULL) && 
                !const_cast<Board&>(state.board).isSquareAttacked(E8, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(D8, them) && 
                !const_cast<Board&>(state.board).isSquareAttacked(C8, them)) {
                moves.push_back({E8, C8, kPiece, 'c', '.'});
            }
        }
    }

    return moves;
}

MoveList MoveGen::generateMoves(const GameState& state) { return generate<false>(state); }
MoveList MoveGen::generateCaptures(const GameState& state) { return generate<true>(state); }
