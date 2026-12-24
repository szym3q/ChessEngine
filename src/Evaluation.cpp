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

// The king, the squares around it and one more rank ahead: where attackers are dangerous
static Bitboard kingZone(Bitboard king, bool isWhite) {
    Bitboard zone = withSides(king);
    zone |= (zone << 8) | (zone >> 8);
    return zone | (isWhite ? zone << 8 : zone >> 8);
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

    // What each side attacks: by piece type, and all together
    struct Attacks {
        Bitboard by[6] = {};
        Bitboard all = 0;
        int onKing = 0; // attacked squares around the enemy king, stronger pieces counting more
    };
    Attacks whiteAttacks, blackAttacks;

    // Adds everything about one side's pieces, or subtracts it for Black. The color is part of the type
    // (true_type or false_type), so the compiler makes a separate fast version for each
    auto evaluatePieces = [&](const Bitboard (&own)[6], const Bitboard (&enemy)[6], Bitboard ownPieces, Attacks& attacks, auto isWhite) {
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

        // MOBILITY, and which squares are attacked on the way
        const Bitboard zone = kingZone(enemy[5], !isWhite);
        auto attack = [&](int type, Bitboard squares) {
            static constexpr int STRENGTH[6] = {0, 2, 2, 3, 5, 0};
            attacks.by[type] |= squares;
            attacks.onKing += __builtin_popcountll(squares & zone) * STRENGTH[type];
            return __builtin_popcountll(squares);
        };
        for (Bitboard b = own[1]; b; b &= b - 1) {
            const Bitboard squares = getKnightAttacks(static_cast<Square>(__builtin_ctzll(b)));
            attack(1, squares);
            add(W.knightMobility, __builtin_popcountll(squares & ~ownPieces) - 4);
        }
        for (Bitboard b = own[2]; b; b &= b - 1)
            add(W.bishopMobility, attack(2, getBishopAttacks(static_cast<Square>(__builtin_ctzll(b)), occupancy.allPieces)) - 6);
        for (Bitboard b = own[3]; b; b &= b - 1) {
            const Square sq = static_cast<Square>(__builtin_ctzll(b));
            add(W.rookMobility, attack(3, getRookAttacks(sq, occupancy.allPieces)) - 7);
            const Bitboard file = FILE_A << fileOf(sq);
            if (!(file & pawns)) add(file & enemy[0] ? W.rookHalfOpenFile : W.rookOpenFile, 1);
        }
        for (Bitboard b = own[4]; b; b &= b - 1) {
            const Square sq = static_cast<Square>(__builtin_ctzll(b));
            attack(4, getBishopAttacks(sq, occupancy.allPieces) | getRookAttacks(sq, occupancy.allPieces));
        }
        attacks.by[0] = isWhite ? ((pawns & ~FILE_A) << 7) | ((pawns & ~FILE_H) << 9)
                                : ((pawns & ~FILE_A) >> 9) | ((pawns & ~FILE_H) >> 7);
        attacks.by[5] = getKingAttacks(static_cast<Square>(__builtin_ctzll(own[5])));
        for (Bitboard squares : attacks.by) attacks.all |= squares;

        mgScore += isWhite ? mg : -mg;
        egScore += isWhite ? eg : -eg;
    };
    evaluatePieces(white, black, occupancy.whitePieces, whiteAttacks, std::true_type{});
    evaluatePieces(black, white, occupancy.blackPieces, blackAttacks, std::false_type{});

    // KING SAFETY of one side
    auto evaluateKing = [&](const Bitboard (&own)[6], const Bitboard (&enemy)[6], Bitboard enemyPieces,
                            const Attacks& ownAttacks, const Attacks& enemyAttacks, auto isWhite) {
        int mg = 0, eg = 0;
        auto add = [&](const auto& weights, int index, int sign) {
            mg += sign * weights[MG][index];
            eg += sign * weights[EG][index];
        };
        const Square king = static_cast<Square>(__builtin_ctzll(own[5]));

        // Enemy pieces right next to the king
        const Bitboard pieces = enemy[1] | enemy[2] | enemy[3] | enemy[4];
        add(W.kingDanger, std::min(__builtin_popcountll(ownAttacks.by[5] & pieces), 4), 1);

        // Enemy attacks around it, and squares where a piece could give check without being taken
        add(W.kingAttack, std::min(enemyAttacks.onKing / 2, 15), -1);
        const Bitboard safe = ~ownAttacks.all & ~enemyPieces;
        const Bitboard diagonal = getBishopAttacks(king, occupancy.allPieces) & safe;
        const Bitboard straight = getRookAttacks(king, occupancy.allPieces) & safe;
        if (getKnightAttacks(king) & safe & enemyAttacks.by[1]) add(W.safeCheck, 0, -1);
        if (diagonal & enemyAttacks.by[2]) add(W.safeCheck, 1, -1);
        if (straight & enemyAttacks.by[3]) add(W.safeCheck, 2, -1);
        if ((diagonal | straight) & enemyAttacks.by[4]) add(W.safeCheck, 3, -1);

        // Pawns ahead of the king, on its file and both next to it (the nearest three at the board's edge)
        const int middle = std::clamp(fileOf(king), 1, 6);
        const Bitboard ahead = squaresAhead(0xFFULL << (rankOf(king) * 8), isWhite);
        auto distance = [&](Bitboard pawns) { // in ranks, or 8 if there is none
            if (!pawns) return 8;
            return isWhite ? __builtin_ctzll(pawns) / 8 - rankOf(king) : rankOf(king) - (63 - __builtin_clzll(pawns)) / 8;
        };
        for (int file = middle - 1; file <= middle + 1; file++) {
            const Bitboard squares = ahead & (FILE_A << file);
            const int shield = distance(own[0] & squares), storm = distance(enemy[0] & squares);
            add(W.pawnShield, shield == 8 ? 3 : std::min(shield, 3) - 1, 1);
            add(W.pawnStorm, std::min(storm, 5) - 1, 1);
        }

        mgScore += isWhite ? mg : -mg;
        egScore += isWhite ? eg : -eg;
    };
    evaluateKing(white, black, occupancy.blackPieces, whiteAttacks, blackAttacks, std::true_type{});
    evaluateKing(black, white, occupancy.whitePieces, blackAttacks, whiteAttacks, std::false_type{});

    // TAPERED EVALUATION - blend two scores based on continuous game phase
    const int totalScore = (mgScore * phase + egScore * (24 - phase)) / 24;

    return (state.sideToMove == WHITE) ? totalScore : -totalScore;
}
