#include "Evaluation.h"
#include "Board.h"
#include "EvalWeights.h"
#include "GameState.h"
#include "Magics.h"
#include "MoveGen.h"
#include <cstdint>
#include <algorithm>
#include <cstdlib>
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

// How many king moves apart two squares are
static int steps(int a, int b) {
    return std::max(std::abs(a % 8 - b % 8), std::abs(a / 8 - b / 8));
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

bool Evaluation::hasLoneKing(const Board& board) {
    const Occupancy all = board.getOccupancy();
    return all.whitePieces == board.whiteKing || all.blackPieces == board.blackKing;
}

// How far along the winning side is in mating a lone king: that only works at the edge of the board, with
// both kings close together, and is often too far away for the search to see.
// Returns -1 if the winning side doesn't have the pieces to force mate.
static int matingProgress(const Bitboard (&winner)[6], int loneKing) {
    const Bitboard LIGHT_SQUARES = 0x55AA55AA55AA55AAULL;
    const bool lightBishop = winner[2] & LIGHT_SQUARES, darkBishop = winner[2] & ~LIGHT_SQUARES;
    const bool strongPieces = winner[3] | winner[4];
    if (!strongPieces && !(lightBishop && darkBishop) && !((lightBishop || darkBishop) && winner[1])) return -1;

    const int file = loneKing % 8, rank = loneKing / 8, king = __builtin_ctzll(winner[5]);
    const int fromCenter = std::max(3 - file, file - 4) + std::max(3 - rank, rank - 4); // 0 to 6
    const int together = 14 - std::abs(file - king % 8) - std::abs(rank - king / 8);     // 0 to 12
    int progress = 10 * fromCenter + 4 * together;
    if (!strongPieces && !(lightBishop && darkBishop)) {
        // Bishop and knight can only mate in a corner of the bishop's color: a8 and h1 are light, a1 and h8 dark
        const int toCorner = lightBishop ? std::min(file + 7 - rank, 7 - file + rank) : std::min(file + rank, 14 - file - rank);
        progress += 20 * (7 - toCorner);
    }
    return progress;
}

int Evaluation::evaluate(const GameState& state) {
    const Board& board = state.board;
    constexpr const EvalWeights& W = WEIGHTS;

    const Bitboard white[6] = {board.whitePawns, board.whiteKnights, board.whiteBishops, board.whiteRooks, board.whiteQueens, board.whiteKing};
    const Bitboard black[6] = {board.blackPawns, board.blackKnights, board.blackBishops, board.blackRooks, board.blackQueens, board.blackKing};
    const Occupancy occupancy = board.getOccupancy();

    // A LONE KING and no pawns: a draw without the pieces to force mate. Otherwise only getting closer to mate
    // counts, because the usual bonuses for good squares would just distract from it
    if (hasLoneKing(board) && !(white[0] | black[0])) {
        const bool whiteWins = occupancy.blackPieces == black[5];
        const auto& winner = whiteWins ? white : black;
        const int progress = matingProgress(winner, __builtin_ctzll(whiteWins ? black[5] : white[5]));
        if (progress < 0) return 0;
        int score = progress;
        for (int type = 1; type < 5; type++) score += W.pieceValue[EG][type] * __builtin_popcountll(winner[type]);
        return whiteWins == (state.sideToMove == WHITE) ? score : -score;
    }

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
    auto evaluatePieces = [&](const Bitboard (&own)[6], const Bitboard (&enemy)[6], Bitboard ownPieces, Bitboard enemyPieces, Attacks& attacks, auto isWhite) {
        int mg = 0, eg = 0;
        auto add = [&](const int (&weight)[2], int times) {
            mg += weight[MG] * times;
            eg += weight[EG] * times;
        };
        auto addFrom = [&](const auto& weights, int index) {
            mg += weights[MG][index];
            eg += weights[EG][index];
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
        const Bitboard enemyPath = squaresAhead(enemy[0], !isWhite);
        const Bitboard enemyReach = ((enemyPath & ~FILE_A) >> 1) | ((enemyPath & ~FILE_H) << 1); // what enemy pawns could ever attack
        const int ownKing = __builtin_ctzll(own[5]), enemyKing = __builtin_ctzll(enemy[5]);
        for (Bitboard passed = pawns & ~(enemyPath | enemyReach); passed; passed &= passed - 1) {
            const int sq = __builtin_ctzll(passed), front = isWhite ? sq + 8 : sq - 8;
            const int advanced = isWhite ? sq / 8 : 7 - sq / 8;
            addFrom(W.passedPawn, advanced);
            if (enemyPieces >> front & 1) add(W.blockedPassedPawn, 1);
            if (advanced >= 3) {
                add(W.passedOwnKing, steps(ownKing, front) * (advanced - 2));
                add(W.passedEnemyKing, steps(enemyKing, front) * (advanced - 2));
            }
        }

        // Connected pawns
        attacks.by[0] = isWhite ? ((pawns & ~FILE_A) << 7) | ((pawns & ~FILE_H) << 9)
                                : ((pawns & ~FILE_A) >> 9) | ((pawns & ~FILE_H) >> 7);
        const Bitboard beside = ((pawns & ~FILE_A) >> 1) | ((pawns & ~FILE_H) << 1);
        for (Bitboard connected = pawns & (attacks.by[0] | beside); connected; connected &= connected - 1) {
            const int rank = __builtin_ctzll(connected) / 8;
            addFrom(W.connectedPawn, isWhite ? rank : 7 - rank);
        }

        if (__builtin_popcountll(own[2]) >= 2) add(W.bishopPair, 1);
        const Bitboard outposts = attacks.by[0] & ~enemyReach & (isWhite ? 0x0000FFFFFF000000ULL : 0x000000FFFFFF0000ULL);
        for (int type : {1, 2}) {
            mg += W.outpost[MG][type - 1] * __builtin_popcountll(own[type] & outposts);
            eg += W.outpost[EG][type - 1] * __builtin_popcountll(own[type] & outposts);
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
        attacks.by[5] = getKingAttacks(static_cast<Square>(__builtin_ctzll(own[5])));
        for (Bitboard squares : attacks.by) attacks.all |= squares;

        mgScore += isWhite ? mg : -mg;
        egScore += isWhite ? eg : -eg;
    };
    evaluatePieces(white, black, occupancy.whitePieces, occupancy.blackPieces, whiteAttacks, std::true_type{});
    evaluatePieces(black, white, occupancy.blackPieces, occupancy.whitePieces, blackAttacks, std::false_type{});

    // THREATS by one side
    auto evaluateThreats = [&](const Bitboard (&enemy)[6], Bitboard enemyPieces, const Attacks& ownAttacks, const Attacks& enemyAttacks, int sign) {
        auto add = [&](int index, Bitboard targets) {
            mgScore += sign * W.threat[MG][index] * __builtin_popcountll(targets);
            egScore += sign * W.threat[EG][index] * __builtin_popcountll(targets);
        };
        add(0, ownAttacks.by[0] & (enemy[1] | enemy[2] | enemy[3] | enemy[4]));
        add(1, (ownAttacks.by[1] | ownAttacks.by[2]) & (enemy[3] | enemy[4]));
        add(2, ownAttacks.by[3] & enemy[4]);
        add(3, ownAttacks.all & ~enemyAttacks.all & enemyPieces & ~enemy[5]);
    };
    evaluateThreats(black, occupancy.blackPieces, whiteAttacks, blackAttacks, 1);
    evaluateThreats(white, occupancy.whitePieces, blackAttacks, whiteAttacks, -1);

    const int mover = state.sideToMove == WHITE ? 1 : -1;
    mgScore += mover * W.toMove[MG];
    egScore += mover * W.toMove[EG];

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

    return mover * totalScore;
}
