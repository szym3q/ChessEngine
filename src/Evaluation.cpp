#include "Evaluation.h"
#include "Board.h"
#include "EvalWeights.h"
#include "GameState.h"
#include "Magics.h"
#include "MoveGen.h"
#include <cstdint>
#include <algorithm> // For std::min
#include <type_traits>

// --- BITBOARD CONSTANTS ---
const uint64_t FILE_A = 0x0101010101010101ULL;
const uint64_t FILE_H = 0x8080808080808080ULL;

// The squares themselves plus their neighbours to the left and right
static Bitboard withSides(Bitboard b) {
    return b | ((b & ~FILE_A) >> 1) | ((b & ~FILE_H) << 1);
}

// Every square in front of these, as White or Black moves
static Bitboard squaresAhead(Bitboard b, bool isWhite) {
    if (isWhite) { b <<= 8; b |= b << 8; b |= b << 16; b |= b << 32; }
    else         { b >>= 8; b |= b >> 8; b |= b >> 16; b |= b >> 32; }
    return b;
}

// What a piece is worth on each square: material and position added up once, when compiling
struct PieceTable { int value[6][64][2]; };
static constexpr PieceTable PIECES = [] {
    PieceTable table{};
    for (int type = 0; type < 6; type++)
        for (int sq = 0; sq < 64; sq++)
            for (int phase : {MG, EG})
                table.value[type][sq][phase] = WEIGHTS.pieceValue[phase][type] + WEIGHTS.pieceSquare[phase][type][sq];
    return table;
}();

int Evaluation::evaluate(const GameState& state) {
    const Board& board = state.board;
    constexpr const EvalWeights& W = WEIGHTS;

    const Bitboard white[6] = {board.whitePawns, board.whiteKnights, board.whiteBishops, board.whiteRooks, board.whiteQueens, board.whiteKing};
    const Bitboard black[6] = {board.blackPawns, board.blackKnights, board.blackBishops, board.blackRooks, board.blackQueens, board.blackKing};
    const Occupancy occupancy = board.getOccupancy();

    int mgScore = 0;
    int egScore = 0;

    // GAME PHASE CALCULATION
    // Weights: N=1, B=1, R=2, Q=4. Starting phase = 24.
    auto count = [&](int type) { return __builtin_popcountll(white[type] | black[type]); };
    const int phase = std::min(count(1) + count(2) + count(3) * 2 + count(4) * 4, 24);

    // Adds everything about one side's pieces, or subtracts it for Black. The color is part of the type
    // (true_type or false_type), so the compiler makes a separate fast version for each
    auto evaluateSide = [&](const Bitboard (&own)[6], const Bitboard (&enemy)[6], Bitboard ownPieces, auto isWhite) {
        int mg = 0, eg = 0;
        auto add = [&](const int (&weight)[2], int times) {
            mg += weight[MG] * times;
            eg += weight[EG] * times;
        };

        // MATERIAL AND POSITION
        for (int type = 0; type < 6; type++) {
            for (Bitboard b = own[type]; b; b &= b - 1) {
                const int sq = __builtin_ctzll(b);
                add(PIECES.value[type][isWhite ? (sq ^ 56) : sq], 1); // tables are written with rank 8 first
            }
        }

        // PAWN STRUCTURE
        const Bitboard pawns = own[0];
        const Bitboard ahead = squaresAhead(pawns, isWhite);
        add(W.doubledPawn, __builtin_popcountll(pawns & ahead));

        const Bitboard files = ahead | squaresAhead(pawns, !isWhite) | pawns;
        const Bitboard neighbourFiles = ((files & ~FILE_A) >> 1) | ((files & ~FILE_H) << 1);
        add(W.isolatedPawn, __builtin_popcountll(pawns & ~neighbourFiles));

        // Passed pawns: no enemy pawn ahead on the same or a neighbouring file
        const Bitboard enemyPath = withSides(squaresAhead(enemy[0], !isWhite));
        for (Bitboard passed = pawns & ~enemyPath; passed; passed &= passed - 1) {
            const int rank = __builtin_ctzll(passed) / 8;
            const int advanced = isWhite ? rank : 7 - rank;
            mg += W.passedPawn[MG][advanced];
            eg += W.passedPawn[EG][advanced];
        }

        // MOBILITY
        for (Bitboard b = own[1]; b; b &= b - 1)
            add(W.knightMobility, __builtin_popcountll(getKnightAttacks(static_cast<Square>(__builtin_ctzll(b))) & ~ownPieces) - 4);
        for (Bitboard b = own[2]; b; b &= b - 1)
            add(W.bishopMobility, __builtin_popcountll(getBishopAttacks(static_cast<Square>(__builtin_ctzll(b)), occupancy.allPieces)) - 6);
        for (Bitboard b = own[3]; b; b &= b - 1) {
            const Square sq = static_cast<Square>(__builtin_ctzll(b));
            add(W.rookMobility, __builtin_popcountll(getRookAttacks(sq, occupancy.allPieces)) - 7);
            const Bitboard file = FILE_A << fileOf(sq);
            if (!(file & pawns)) add(file & enemy[0] ? W.rookHalfOpenFile : W.rookOpenFile, 1);
        }

        // KING SAFETY: enemy pieces right next to the king
        Bitboard kingZone = withSides(own[5]);
        kingZone |= (kingZone << 8) | (kingZone >> 8);
        const int danger = std::min(__builtin_popcountll(kingZone & (enemy[1] | enemy[2] | enemy[3] | enemy[4])), 4);
        mg += W.kingDanger[MG][danger];
        eg += W.kingDanger[EG][danger];

        mgScore += isWhite ? mg : -mg;
        egScore += isWhite ? eg : -eg;
    };
    evaluateSide(white, black, occupancy.whitePieces, std::true_type{});
    evaluateSide(black, white, occupancy.blackPieces, std::false_type{});

    // TAPERED EVALUATION - blend two scores based on continuous game phase
    const int totalScore = (mgScore * phase + egScore * (24 - phase)) / 24;

    return (state.sideToMove == WHITE) ? totalScore : -totalScore;
}
