#include "Evaluation.h"
#include "Board.h"
#include "GameState.h"
#include "Magics.h"
#include <cstdint>
#include <algorithm> // For std::min

// --- BITBOARD CONSTANTS ---
const uint64_t FILE_A = 0x0101010101010101ULL;
const uint64_t FILE_B = 0x0202020202020202ULL;
const uint64_t FILE_G = 0x4040404040404040ULL;
const uint64_t FILE_H = 0x8080808080808080ULL;

// --- PENALTIES & BONUSES ---
const int DOUBLED_PAWN_PENALTY = -15;
const int ISOLATED_PAWN_PENALTY = -20;
const int MOBILITY_BONUS_KNIGHT = 4;
const int MOBILITY_BONUS_BISHOP = 3;

// Passed pawns, by how far they've advanced: index 1 is the start rank, 6 is one step from promoting
const int PASSED_PAWN_MG[8] = {0, 5, 5, 10, 20, 35, 60, 0};
const int PASSED_PAWN_EG[8] = {0, 10, 15, 30, 50, 80, 120, 0};

const int ROOK_MOBILITY_MG = 2;
const int ROOK_MOBILITY_EG = 4;
const int ROOK_OPEN_FILE_MG = 20; // no pawns on the rook's file
const int ROOK_OPEN_FILE_EG = 10;
const int ROOK_HALF_OPEN_FILE_MG = 10; // only enemy pawns on it
const int ROOK_HALF_OPEN_FILE_EG = 5;

// --- MIDDLEGAME PSTs ---
// Every table is written as White sees the board: rank 8 on top, a-file on the left
const int Evaluation::pawnPST[64] = {
      0,  0,  0,  0,  0,  0,  0,  0,
     50, 50, 50, 50, 50, 50, 50, 50,
     10, 10, 20, 30, 30, 20, 10, 10,
      5,  5, 10, 25, 25, 10,  5,  5,
      0,  0,  0, 20, 20,  0,  0,  0,
      5, -5,-10,  0,  0,-10, -5,  5,
      5, 10, 10,-20,-20, 10, 10,  5,
      0,  0,  0,  0,  0,  0,  0,  0
};

const int Evaluation::knightPST[64] = {
    -50,-40,-30,-30,-30,-30,-40,-50,
    -40,-20,  0,  0,  0,  0,-20,-40,
    -30,  0, 10, 15, 15, 10,  0,-30,
    -30,  5, 15, 20, 20, 15,  5,-30,
    -30,  0, 15, 20, 20, 15,  0,-30,
    -30,  5, 10, 15, 15, 10,  5,-30,
    -40,-20,  0,  5,  5,  0,-20,-40,
    -50,-40,-30,-30,-30,-30,-40,-50
};

const int Evaluation::bishopPST[64] = {
    -20,-10,-10,-10,-10,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10, 10, 10, 10, 10, 10, 10,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20
};

const int Evaluation::rookPST[64] = {
      0,  0,  0,  0,  0,  0,  0,  0,
      5, 10, 10, 10, 10, 10, 10,  5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
     -5,  0,  0,  0,  0,  0,  0, -5,
      0,  0,  0,  5,  5,  0,  0,  0
};

const int Evaluation::queenPST[64] = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
     -5,  0,  5,  5,  5,  5,  0, -5,
      0,  0,  5,  5,  5,  5,  0, -5,
    -10,  5,  5,  5,  5,  5,  0,-10,
    -10,  0,  5,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20
};

const int Evaluation::kingPST[64] = {
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -30,-40,-40,-50,-50,-40,-40,-30,
    -20,-30,-30,-40,-40,-30,-30,-20,
    -10,-20,-20,-20,-20,-20,-20,-10,
     20, 20,  0,  0,  0,  0, 20, 20,
     20, 30, 50,-20,-20,-20, 50, 20
};

//endgame
const int Evaluation::pawnEndgamePST[64] = {
      0,  0,  0,  0,  0,  0,  0,  0,
     80, 80, 80, 80, 80, 80, 80, 80,
     50, 50, 50, 50, 50, 50, 50, 50,
     30, 30, 30, 30, 30, 30, 30, 30,
     20, 20, 20, 20, 20, 20, 20, 20,
     10, 10, 10, 10, 10, 10, 10, 10,
     10, 10, 10, 10, 10, 10, 10, 10,
      0,  0,  0,  0,  0,  0,  0,  0
};

const int Evaluation::kingEndgamePST[64] = {
    -50,-40,-30,-20,-20,-30,-40,-50,
    -30,-20,-10,  0,  0,-10,-20,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-30,  0,  0,  0,  0,-30,-30,
    -50,-30,-30,-30,-30,-30,-30,-50
};

int Evaluation::evaluate(const GameState& state) {
    const Board& board = state.board;
    
    int mgScore = 0; 
    int egScore = 0; 

    // GAME PHASE CALCULATION 
    int knightCount = __builtin_popcountll(board.whiteKnights | board.blackKnights);
    int bishopCount = __builtin_popcountll(board.whiteBishops | board.blackBishops);
    int rookCount   = __builtin_popcountll(board.whiteRooks | board.blackRooks);
    int queenCount  = __builtin_popcountll(board.whiteQueens | board.blackQueens);

    // Weights: N=1, B=1, R=2, Q=4. Starting phase = 24.
    int phase = knightCount * 1 + bishopCount * 1 + rookCount * 2 + queenCount * 4;
    phase = std::min(phase, 24); 

    // material and postion eval
    auto evaluatePieces = [&](Bitboard pieces, int pieceValue, const int* mgPst, const int* egPst, bool isWhite) {
        int mg = 0, eg = 0, mat = 0;
        while (pieces) {
            int sq = __builtin_ctzll(pieces);
            mat += pieceValue;
            int tableSq = isWhite ? (sq ^ 56) : sq; // tables are written with rank 8 first
            mg += mgPst[tableSq];
            eg += egPst[tableSq];
            pieces &= pieces - 1;
        }
        mgScore += isWhite ? (mat + mg) : -(mat + mg);
        egScore += isWhite ? (mat + eg) : -(mat + eg);
    };

    // Pawns and Kings --> special Endgame tables
    evaluatePieces(board.whitePawns, 100, pawnPST, pawnEndgamePST, true);
    evaluatePieces(board.whiteKing, 20000, kingPST, kingEndgamePST, true);
    evaluatePieces(board.blackPawns, 100, pawnPST, pawnEndgamePST, false);
    evaluatePieces(board.blackKing, 20000, kingPST, kingEndgamePST, false);

    // Knights, Bishops, Rooks, and Queens: one table for both phases 
    evaluatePieces(board.whiteKnights, 320, knightPST, knightPST, true);
    evaluatePieces(board.whiteBishops, 330, bishopPST, bishopPST, true);
    evaluatePieces(board.whiteRooks, 500, rookPST, rookPST, true);
    evaluatePieces(board.whiteQueens, 900, queenPST, queenPST, true);
    evaluatePieces(board.blackKnights, 320, knightPST, knightPST, false);
    evaluatePieces(board.blackBishops, 330, bishopPST, bishopPST, false);
    evaluatePieces(board.blackRooks, 500, rookPST, rookPST, false);
    evaluatePieces(board.blackQueens, 900, queenPST, queenPST, false);

    // PAWN STRUCTURE 
    int pawnStructureScore = 0;

    Bitboard wFront = (board.whitePawns << 8) | (board.whitePawns << 16) | (board.whitePawns << 24) | (board.whitePawns << 32) | (board.whitePawns << 40) | (board.whitePawns << 48);
    int wDoubled = __builtin_popcountll(board.whitePawns & wFront);
    pawnStructureScore += wDoubled * DOUBLED_PAWN_PENALTY;

    Bitboard bFront = (board.blackPawns >> 8) | (board.blackPawns >> 16) | (board.blackPawns >> 24) | (board.blackPawns >> 32) | (board.blackPawns >> 40) | (board.blackPawns >> 48);
    int bDoubled = __builtin_popcountll(board.blackPawns & bFront);
    pawnStructureScore -= bDoubled * DOUBLED_PAWN_PENALTY; 

    Bitboard wFileFill = board.whitePawns | (board.whitePawns << 8) | (board.whitePawns >> 8);
    wFileFill |= (wFileFill << 16) | (wFileFill >> 16);
    wFileFill |= (wFileFill << 32) | (wFileFill >> 32);
    Bitboard wAdjFiles = ((wFileFill & ~FILE_A) >> 1) | ((wFileFill & ~FILE_H) << 1);
    int wIsolated = __builtin_popcountll(board.whitePawns & ~wAdjFiles);
    pawnStructureScore += wIsolated * ISOLATED_PAWN_PENALTY;

    Bitboard bFileFill = board.blackPawns | (board.blackPawns << 8) | (board.blackPawns >> 8);
    bFileFill |= (bFileFill << 16) | (bFileFill >> 16);
    bFileFill |= (bFileFill << 32) | (bFileFill >> 32);
    Bitboard bAdjFiles = ((bFileFill & ~FILE_A) >> 1) | ((bFileFill & ~FILE_H) << 1);
    int bIsolated = __builtin_popcountll(board.blackPawns & ~bAdjFiles);
    pawnStructureScore -= bIsolated * ISOLATED_PAWN_PENALTY;

    //it perfroms vbetter when calculation for both phases
    mgScore += pawnStructureScore;
    egScore += pawnStructureScore;

    // PASSED PAWNS: no enemy pawn ahead on the same or a neighbouring file
    // Squares that enemy pawns block or guard now, or could once they advance
    Bitboard bPawnPath = board.blackPawns >> 8;
    bPawnPath |= bPawnPath >> 8;
    bPawnPath |= bPawnPath >> 16;
    bPawnPath |= bPawnPath >> 32;
    bPawnPath |= ((bPawnPath & ~FILE_A) >> 1) | ((bPawnPath & ~FILE_H) << 1);

    Bitboard wPawnPath = board.whitePawns << 8;
    wPawnPath |= wPawnPath << 8;
    wPawnPath |= wPawnPath << 16;
    wPawnPath |= wPawnPath << 32;
    wPawnPath |= ((wPawnPath & ~FILE_A) >> 1) | ((wPawnPath & ~FILE_H) << 1);

    for (Bitboard passed = board.whitePawns & ~bPawnPath; passed; passed &= passed - 1) {
        int advanced = __builtin_ctzll(passed) / 8;
        mgScore += PASSED_PAWN_MG[advanced];
        egScore += PASSED_PAWN_EG[advanced];
    }
    for (Bitboard passed = board.blackPawns & ~wPawnPath; passed; passed &= passed - 1) {
        int advanced = 7 - __builtin_ctzll(passed) / 8;
        mgScore -= PASSED_PAWN_MG[advanced];
        egScore -= PASSED_PAWN_EG[advanced];
    }

    //KING SAFETY 
    int kingSafetyScore = 0;

    Bitboard wKingZone = board.whiteKing | ((board.whiteKing & ~FILE_A) >> 1) | ((board.whiteKing & ~FILE_H) << 1);
    wKingZone |= (wKingZone << 8) | (wKingZone >> 8);
    int wDanger = __builtin_popcountll(wKingZone & (board.blackKnights | board.blackBishops | board.blackRooks | board.blackQueens));
    if (wDanger > 1) kingSafetyScore -= (wDanger * wDanger * 10); 

    Bitboard bKingZone = board.blackKing | ((board.blackKing & ~FILE_A) >> 1) | ((board.blackKing & ~FILE_H) << 1);
    bKingZone |= (bKingZone << 8) | (bKingZone >> 8);
    int bDanger = __builtin_popcountll(bKingZone & (board.whiteKnights | board.whiteBishops | board.whiteRooks | board.whiteQueens));
    if (bDanger > 1) kingSafetyScore += (bDanger * bDanger * 10); 

    mgScore += kingSafetyScore; 

    //knight and bishop mobility
    int mobilityScore = 0;
    
    Bitboard wPieces = board.whitePawns | board.whiteKnights | board.whiteBishops | board.whiteRooks | board.whiteQueens | board.whiteKing;
    Bitboard bPieces = board.blackPawns | board.blackKnights | board.blackBishops | board.blackRooks | board.blackQueens | board.blackKing;
    Bitboard allPieces = wPieces | bPieces;

    Bitboard wKnights = board.whiteKnights;
    while (wKnights) {
        int sq = __builtin_ctzll(wKnights);
        Bitboard k = (1ULL << sq);
        Bitboard attacks = 0;
        attacks |= (k & ~(FILE_A | FILE_B)) << 6;
        attacks |= (k & ~FILE_A) << 15;
        attacks |= (k & ~FILE_H) << 17;
        attacks |= (k & ~(FILE_G | FILE_H)) << 10;
        attacks |= (k & ~(FILE_A | FILE_B)) >> 10;
        attacks |= (k & ~FILE_A) >> 17;
        attacks |= (k & ~FILE_H) >> 15;
        attacks |= (k & ~(FILE_G | FILE_H)) >> 6;
        int safeSquares = __builtin_popcountll(attacks & ~wPieces);
        mobilityScore += (safeSquares - 4) * MOBILITY_BONUS_KNIGHT; 
        wKnights &= wKnights - 1; 
    }

    Bitboard bKnights = board.blackKnights;
    while (bKnights) {
        int sq = __builtin_ctzll(bKnights);
        Bitboard k = (1ULL << sq);
        Bitboard attacks = 0;
        attacks |= (k & ~(FILE_A | FILE_B)) << 6;
        attacks |= (k & ~FILE_A) << 15;
        attacks |= (k & ~FILE_H) << 17;
        attacks |= (k & ~(FILE_G | FILE_H)) << 10;
        attacks |= (k & ~(FILE_A | FILE_B)) >> 10;
        attacks |= (k & ~FILE_A) >> 17;
        attacks |= (k & ~FILE_H) >> 15;
        attacks |= (k & ~(FILE_G | FILE_H)) >> 6;
        int safeSquares = __builtin_popcountll(attacks & ~bPieces);
        mobilityScore -= (safeSquares - 4) * MOBILITY_BONUS_KNIGHT; 
        bKnights &= bKnights - 1; 
    }

    Bitboard wBishops = board.whiteBishops;
    while (wBishops) {
        int sq = __builtin_ctzll(wBishops);
        int moves = __builtin_popcountll(getBishopAttacks(static_cast<Square>(sq), allPieces));
        mobilityScore += (moves - 6) * MOBILITY_BONUS_BISHOP; 
        wBishops &= wBishops - 1;
    }

    Bitboard bBishops = board.blackBishops;
    while (bBishops) {
        int sq = __builtin_ctzll(bBishops);
        int moves = __builtin_popcountll(getBishopAttacks(static_cast<Square>(sq), allPieces));
        mobilityScore -= (moves - 6) * MOBILITY_BONUS_BISHOP; 
        bBishops &= bBishops - 1;
    }

    //lik pawns structure 
    mgScore += mobilityScore;
    egScore += mobilityScore;

    // ROOKS: mobility and open files
    auto evaluateRooks = [&](Bitboard rooks, Bitboard ownPawns, Bitboard enemyPawns, int sign) {
        for (; rooks; rooks &= rooks - 1) {
            Square sq = static_cast<Square>(__builtin_ctzll(rooks));
            int moves = __builtin_popcountll(getRookAttacks(sq, allPieces)) - 7;
            int mg = moves * ROOK_MOBILITY_MG;
            int eg = moves * ROOK_MOBILITY_EG;

            Bitboard file = FILE_A << fileOf(sq);
            if (!(file & ownPawns)) {
                bool open = !(file & enemyPawns);
                mg += open ? ROOK_OPEN_FILE_MG : ROOK_HALF_OPEN_FILE_MG;
                eg += open ? ROOK_OPEN_FILE_EG : ROOK_HALF_OPEN_FILE_EG;
            }
            mgScore += sign * mg;
            egScore += sign * eg;
        }
    };
    evaluateRooks(board.whiteRooks, board.whitePawns, board.blackPawns, 1);
    evaluateRooks(board.blackRooks, board.blackPawns, board.whitePawns, -1);

    // TAPERED EVALUATION - blend two scores beased on continuoas game phase
    int totalScore = (mgScore * phase + egScore * (24 - phase)) / 24;

    return (state.sideToMove == WHITE) ? totalScore : -totalScore;
}