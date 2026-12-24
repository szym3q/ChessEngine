// Tunes the evaluation: finds the values in include/EvalWeights.h that best predict who won the games
// from tools/selfplay ("Texel tuning"), and writes them back into that file.
// Usage: tune include/EvalWeights.h DATA...
//   --rounds N        passes over the data (default 200)
//   --result-share X  learn from the game result (1), the search score (0) or a mix (default 0.5). Pure
//                     results predict games slightly better, but 0.5 played clearly stronger
//   --hold N          strength of the pull towards the current values (default 1): stops rare cases,
//                     like a knight in the corner, from running off
// Build: g++ -std=c++20 -O3 -march=native -Iinclude tools/tune.cpp $(ls src/*.cpp | grep -v -e main -e Renderer) -o build/tune
// Rebuild it after every change to EvalWeights.h or Evaluation.cpp.
#include "training_position.h"
#include "EvalWeights.h"
#include "Evaluation.h"
#include "Magics.h"
#include "MoveGen.h"
#include "Search.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

// The score is a sum of (how often something occurs) x (its weight), so one list of numbers describes
// everything. These are the places in that list; each has a middlegame and an endgame weight.
enum : int {
    VALUE = 0, SQUARE = VALUE + 6, DOUBLED = SQUARE + 6 * 64, ISOLATED, PASSED,
    KNIGHT_MOBILITY = PASSED + 8, BISHOP_MOBILITY, ROOK_MOBILITY, OPEN_FILE, HALF_OPEN_FILE,
    DANGER, KING_ATTACK = DANGER + 5, SAFE_CHECK = KING_ATTACK + 16, SHIELD = SAFE_CHECK + 4, STORM = SHIELD + 4,
    TO_MOVE = STORM + 5, BISHOP_PAIR, OUTPOST, THREAT = OUTPOST + 2, CONNECTED = THREAT + 4,
    BLOCKED_PASSED = CONNECTED + 8, PASSED_OWN_KING, PASSED_ENEMY_KING, COUNT
};
using Weights = std::vector<double>; // [phase * COUNT + place]

template <typename Struct, typename Action> void forEachWeight(Struct& w, Action action) {
    for (int phase : {MG, EG}) {
        auto one = [&](int place, auto& value) { action(phase * COUNT + place, value); };
        for (int t = 0; t < 6; t++) {
            one(VALUE + t, w.pieceValue[phase][t]);
            for (int sq = 0; sq < 64; sq++) one(SQUARE + t * 64 + sq, w.pieceSquare[phase][t][sq]);
        }
        one(DOUBLED, w.doubledPawn[phase]);
        one(ISOLATED, w.isolatedPawn[phase]);
        for (int i = 0; i < 8; i++) one(PASSED + i, w.passedPawn[phase][i]);
        one(KNIGHT_MOBILITY, w.knightMobility[phase]);
        one(BISHOP_MOBILITY, w.bishopMobility[phase]);
        one(ROOK_MOBILITY, w.rookMobility[phase]);
        one(OPEN_FILE, w.rookOpenFile[phase]);
        one(HALF_OPEN_FILE, w.rookHalfOpenFile[phase]);
        for (int i = 0; i < 5; i++) one(DANGER + i, w.kingDanger[phase][i]);
        for (int i = 0; i < 16; i++) one(KING_ATTACK + i, w.kingAttack[phase][i]);
        for (int i = 0; i < 4; i++) one(SAFE_CHECK + i, w.safeCheck[phase][i]);
        for (int i = 0; i < 4; i++) one(SHIELD + i, w.pawnShield[phase][i]);
        for (int i = 0; i < 5; i++) one(STORM + i, w.pawnStorm[phase][i]);
        one(TO_MOVE, w.toMove[phase]);
        one(BISHOP_PAIR, w.bishopPair[phase]);
        for (int i = 0; i < 2; i++) one(OUTPOST + i, w.outpost[phase][i]);
        for (int i = 0; i < 4; i++) one(THREAT + i, w.threat[phase][i]);
        for (int i = 0; i < 8; i++) one(CONNECTED + i, w.connectedPawn[phase][i]);
        one(BLOCKED_PASSED, w.blockedPassedPawn[phase]);
        one(PASSED_OWN_KING, w.passedOwnKing[phase]);
        one(PASSED_ENEMY_KING, w.passedEnemyKing[phase]);
    }
}

struct Occurrence { int16_t place, times; };
struct Example { uint32_t first, last; float middlegame, target, result; };

struct Data {
    std::vector<Example> examples;
    std::vector<Occurrence> occurrences;
};

// Every square a piece attacks. Pawns: as if they belonged to this side
Bitboard attacksFrom(int type, int sq, int side, Bitboard occupied) {
    const Square s = static_cast<Square>(sq);
    if (type == 1) return getKnightAttacks(s);
    if (type == 2) return getBishopAttacks(s, occupied);
    if (type == 3) return getRookAttacks(s, occupied);
    if (type == 4) return getBishopAttacks(s, occupied) | getRookAttacks(s, occupied);
    if (type == 5) return getKingAttacks(s);
    Bitboard squares = 0;
    const int rank = sq / 8 + (side == 0 ? 1 : -1);
    for (int file : {sq % 8 - 1, sq % 8 + 1})
        if (file >= 0 && file < 8 && rank >= 0 && rank < 8) squares |= 1ULL << (rank * 8 + file);
    return squares;
}

// Everything about the safety of one side's king except pieces standing next to it
void findKingSafety(const Board& b, int side, int* times) {
    const Bitboard pieces[2][6] = {
        {b.whitePawns, b.whiteKnights, b.whiteBishops, b.whiteRooks, b.whiteQueens, b.whiteKing},
        {b.blackPawns, b.blackKnights, b.blackBishops, b.blackRooks, b.blackQueens, b.blackKing}};
    const Occupancy all = b.getOccupancy();
    const int sign = side == 0 ? 1 : -1, forward = sign;
    const int king = __builtin_ctzll(pieces[side][5]), kingFile = king % 8, kingRank = king / 8;

    Bitboard defended = 0, attacked[6] = {};
    for (int t = 0; t < 6; t++)
        for (Bitboard left = pieces[side][t]; left; left &= left - 1)
            defended |= attacksFrom(t, __builtin_ctzll(left), side, all.allPieces);

    int strength = 0;
    const int strengths[6] = {0, 2, 2, 3, 5, 0};
    for (int t = 1; t < 5; t++)
        for (Bitboard left = pieces[side ^ 1][t]; left; left &= left - 1) {
            const Bitboard squares = attacksFrom(t, __builtin_ctzll(left), side ^ 1, all.allPieces);
            attacked[t] |= squares;
            for (int sq = 0; sq < 64; sq++) {
                const int ahead = (sq / 8 - kingRank) * forward;
                if ((squares >> sq & 1) && std::abs(sq % 8 - kingFile) <= 1 && ahead >= -1 && ahead <= 2) strength += strengths[t];
            }
        }
    times[KING_ATTACK + std::min(strength / 2, 15)] -= sign;

    const Bitboard safe = ~(defended | (side == 0 ? all.blackPieces : all.whitePieces));
    for (int t = 1; t < 5; t++)
        if (attacked[t] & attacksFrom(t, king, side, all.allPieces) & safe) times[SAFE_CHECK + t - 1] -= sign;

    const int middle = std::min(std::max(kingFile, 1), 6);
    for (int file = middle - 1; file <= middle + 1; file++) {
        int shield = 0, storm = 0; // ranks to the nearest pawn, 0 if there is none
        for (int steps = 7; steps >= 1; steps--) {
            const int rank = kingRank + steps * forward;
            if (rank < 0 || rank > 7) continue;
            if (pieces[side][0] >> (rank * 8 + file) & 1) shield = steps;
            if (pieces[side ^ 1][0] >> (rank * 8 + file) & 1) storm = steps;
        }
        times[SHIELD + (shield ? std::min(shield, 3) - 1 : 3)] += sign;
        times[STORM + (storm ? std::min(storm, 5) - 1 : 4)] += sign;
    }
}

// What one side's pieces attack, and pawns that work together
void findThreats(const Board& b, int side, int* times) {
    const Bitboard pieces[2][6] = {
        {b.whitePawns, b.whiteKnights, b.whiteBishops, b.whiteRooks, b.whiteQueens, b.whiteKing},
        {b.blackPawns, b.blackKnights, b.blackBishops, b.blackRooks, b.blackQueens, b.blackKing}};
    const Occupancy all = b.getOccupancy();
    const int sign = side == 0 ? 1 : -1;

    int attackers[64] = {}, defenders[64] = {}; // attackers: one bit per piece type
    for (int s : {side, side ^ 1})
        for (int t = 0; t < 6; t++)
            for (Bitboard left = pieces[s][t]; left; left &= left - 1)
                for (Bitboard to = attacksFrom(t, __builtin_ctzll(left), s, all.allPieces); to; to &= to - 1)
                    (s == side ? attackers : defenders)[__builtin_ctzll(to)] |= 1 << t;

    for (int t = 0; t < 5; t++)
        for (Bitboard left = pieces[side ^ 1][t]; left; left &= left - 1) {
            const int sq = __builtin_ctzll(left);
            if (t >= 1 && (attackers[sq] & 1)) times[THREAT] += sign;
            if (t >= 3 && (attackers[sq] & 6)) times[THREAT + 1] += sign;
            if (t == 4 && (attackers[sq] & 8)) times[THREAT + 2] += sign;
            if (attackers[sq] && !defenders[sq]) times[THREAT + 3] += sign;
        }

    for (Bitboard left = pieces[side][0]; left; left &= left - 1) {
        const int sq = __builtin_ctzll(left);
        const bool beside = (sq % 8 > 0 && (pieces[side][0] >> (sq - 1) & 1)) || (sq % 8 < 7 && (pieces[side][0] >> (sq + 1) & 1));
        if (beside || (attackers[sq] & 1)) times[CONNECTED + (side == 0 ? sq / 8 : 7 - sq / 8)] += sign;
    }
    for (int t : {1, 2})
        for (Bitboard left = pieces[side][t]; left; left &= left - 1) {
            const int sq = __builtin_ctzll(left), advanced = side == 0 ? sq / 8 : 7 - sq / 8;
            if (advanced < 3 || advanced > 5 || !(attackers[sq] & 1)) continue;
            bool chased = false;
            for (Bitboard p = pieces[side ^ 1][0]; p; p &= p - 1) {
                const int pawn = __builtin_ctzll(p);
                chased |= std::abs(pawn % 8 - sq % 8) == 1 && (pawn / 8 - sq / 8) * sign > 0;
            }
            if (!chased) times[OUTPOST + t - 1] += sign;
        }
    if (__builtin_popcountll(pieces[side][2]) >= 2) times[BISHOP_PAIR] += sign;
}

// The same things Evaluation::evaluate looks at, White's count minus Black's
void findOccurrences(const Board& b, bool blackToMove, std::vector<Occurrence>& out) {
    int times[COUNT] = {};
    times[TO_MOVE] = blackToMove ? -1 : 1;
    const Bitboard pieces[2][6] = {
        {b.whitePawns, b.whiteKnights, b.whiteBishops, b.whiteRooks, b.whiteQueens, b.whiteKing},
        {b.blackPawns, b.blackKnights, b.blackBishops, b.blackRooks, b.blackQueens, b.blackKing}};
    const Occupancy all = b.getOccupancy();

    for (int side = 0; side < 2; side++) {
        const int sign = side == 0 ? 1 : -1;
        const auto& own = pieces[side];
        const auto& enemy = pieces[side ^ 1];
        const Bitboard ownPieces = side == 0 ? all.whitePieces : all.blackPieces;
        // Is there a pawn of this list on the file, ahead of the rank (or anywhere, with rank -1)?
        auto pawnOn = [&](Bitboard pawns, int file, int rank) {
            if (file < 0 || file > 7) return false;
            for (int r = 0; r < 8; r++)
                if ((pawns >> (r * 8 + file) & 1) && (rank < 0 || (side == 0 ? r > rank : r < rank))) return true;
            return false;
        };
        int danger = 0;
        const int king = __builtin_ctzll(own[5]);
        for (int t = 0; t < 6; t++)
            for (Bitboard left = own[t]; left; left &= left - 1) {
                const int sq = __builtin_ctzll(left), file = sq % 8, rank = sq / 8;
                times[VALUE + t] += sign;
                times[SQUARE + t * 64 + (side == 0 ? sq ^ 56 : sq)] += sign;
                if (t == 0) {
                    // Doubled counts the pawns that have another of their own behind them
                    bool behind = false;
                    for (int r = side == 0 ? rank - 1 : rank + 1; r >= 0 && r < 8; r += side == 0 ? -1 : 1)
                        behind |= own[0] >> (r * 8 + file) & 1;
                    if (behind) times[DOUBLED] += sign;
                    if (!pawnOn(own[0], file - 1, -1) && !pawnOn(own[0], file + 1, -1)) times[ISOLATED] += sign;
                    if (!pawnOn(enemy[0], file - 1, rank) && !pawnOn(enemy[0], file, rank) && !pawnOn(enemy[0], file + 1, rank))
                    {
                        const int advanced = side == 0 ? rank : 7 - rank, front = sq + 8 * sign;
                        times[PASSED + advanced] += sign;
                        if ((side == 0 ? all.blackPieces : all.whitePieces) >> front & 1) times[BLOCKED_PASSED] += sign;
                        auto steps = [&](int king) { return std::max(std::abs(king % 8 - front % 8), std::abs(king / 8 - front / 8)); };
                        if (advanced >= 3) {
                            times[PASSED_OWN_KING] += sign * steps(king) * (advanced - 2);
                            times[PASSED_ENEMY_KING] += sign * steps(__builtin_ctzll(enemy[5])) * (advanced - 2);
                        }
                    }
                }
                const Square s = static_cast<Square>(sq);
                if (t == 1) times[KNIGHT_MOBILITY] += sign * (__builtin_popcountll(getKnightAttacks(s) & ~ownPieces) - 4);
                if (t == 2) times[BISHOP_MOBILITY] += sign * (__builtin_popcountll(getBishopAttacks(s, all.allPieces)) - 6);
                if (t == 3) {
                    times[ROOK_MOBILITY] += sign * (__builtin_popcountll(getRookAttacks(s, all.allPieces)) - 7);
                    if (!pawnOn(own[0], file, -1)) times[pawnOn(enemy[0], file, -1) ? HALF_OPEN_FILE : OPEN_FILE] += sign;
                }
            }
        for (int t = 1; t < 5; t++)
            for (Bitboard left = enemy[t]; left; left &= left - 1) {
                const int sq = __builtin_ctzll(left);
                danger += std::abs(sq % 8 - king % 8) <= 1 && std::abs(sq / 8 - king / 8) <= 1;
            }
        times[DANGER + std::min(danger, 4)] += sign;
        findKingSafety(b, side, times);
        findThreats(b, side, times);
    }
    for (int i = 0; i < COUNT; i++)
        if (times[i]) out.push_back({static_cast<int16_t>(i), static_cast<int16_t>(times[i])});
}

double scoreOf(const Data& data, const Example& e, const Weights& w) {
    double mg = 0, eg = 0;
    for (uint32_t i = e.first; i < e.last; i++) {
        mg += w[data.occurrences[i].place] * data.occurrences[i].times;
        eg += w[COUNT + data.occurrences[i].place] * data.occurrences[i].times;
    }
    return mg * e.middlegame + eg * (1 - e.middlegame);
}

// Expected result for a score: 0 lost, 0.5 even, 1 won
double expected(double score, double scale) { return 1 / (1 + std::exp(-score / scale)); }

const int THREADS = 4;

// Average squared error of the prediction. With a slope it also finds out which way to move every weight
double error(const Data& data, const Weights& w, double scale, bool againstResult, Weights* slope = nullptr) {
    std::vector<double> sums(THREADS, 0);
    std::vector<Weights> slopes(THREADS, Weights(slope ? 2 * COUNT : 0, 0));
    std::vector<std::thread> threads;
    const size_t n = data.examples.size();
    for (int t = 0; t < THREADS; t++)
        threads.emplace_back([&, t] {
            double sum = 0;
            for (size_t k = n * t / THREADS; k < n * (t + 1) / THREADS; k++) {
                const Example& e = data.examples[k];
                const double p = expected(scoreOf(data, e, w), scale);
                const double miss = p - (againstResult ? e.result : e.target);
                sum += miss * miss;
                if (!slope) continue;
                const double push = 2 * miss * p * (1 - p) / scale;
                for (uint32_t i = e.first; i < e.last; i++) {
                    const Occurrence o = data.occurrences[i];
                    slopes[t][o.place] += push * o.times * e.middlegame;
                    slopes[t][COUNT + o.place] += push * o.times * (1 - e.middlegame);
                }
            }
            sums[t] = sum;
        });
    for (auto& t : threads) t.join();
    double total = 0;
    for (double s : sums) total += s;
    if (slope) {
        slope->assign(2 * COUNT, 0);
        for (const auto& s : slopes) for (int i = 0; i < 2 * COUNT; i++) (*slope)[i] += s[i] / n;
    }
    return total / n;
}

double bestScale(const Data& data, const Weights& w) {
    double low = 50, high = 1000;
    while (high - low > 0.5) {
        const double a = low + (high - low) / 3, b = high - (high - low) / 3;
        if (error(data, w, a, true) < error(data, w, b, true)) high = b;
        else low = a;
    }
    return (low + high) / 2;
}

std::string format(const EvalWeights& w) {
    std::ostringstream s;
    auto list = [&](const int* v, int n) { s << "{"; for (int i = 0; i < n; i++) s << (i ? ", " : "") << v[i]; s << "}"; };
    auto pair = [&](const char* name, const int (&v)[2]) { s << "    ." << name << " = "; list(v, 2); s << ",\n"; };
    auto lists = [&](const char* name, const int* mg, const int* eg, int n) {
        s << "    ." << name << " = {"; list(mg, n); s << ", "; list(eg, n); s << "},\n"; };
    const char* names[6] = {"pawn", "knight", "bishop", "rook", "queen", "king"};
    lists("pieceValue", w.pieceValue[MG], w.pieceValue[EG], 6);
    s << "    .pieceSquare = {\n";
    for (int phase : {MG, EG}) {
        s << "    {\n";
        for (int t = 0; t < 6; t++) {
            s << "     // " << names[t] << (phase == MG ? ", middlegame" : ", endgame") << "\n    {\n";
            for (int sq = 0; sq < 64; sq++) {
                char number[8];
                std::snprintf(number, sizeof number, "%4d", w.pieceSquare[phase][t][sq]);
                s << (sq % 8 ? "" : "     ") << number << (sq < 63 ? "," : "") << (sq % 8 == 7 ? "\n" : "");
            }
            s << "    }" << (t < 5 ? "," : "") << "\n";
        }
        s << "    }" << (phase == MG ? "," : "") << "\n";
    }
    s << "    },\n";
    pair("doubledPawn", w.doubledPawn);
    pair("isolatedPawn", w.isolatedPawn);
    lists("passedPawn", w.passedPawn[MG], w.passedPawn[EG], 8);
    pair("knightMobility", w.knightMobility);
    pair("bishopMobility", w.bishopMobility);
    pair("rookMobility", w.rookMobility);
    pair("rookOpenFile", w.rookOpenFile);
    pair("rookHalfOpenFile", w.rookHalfOpenFile);
    lists("kingDanger", w.kingDanger[MG], w.kingDanger[EG], 5);
    lists("kingAttack", w.kingAttack[MG], w.kingAttack[EG], 16);
    lists("safeCheck", w.safeCheck[MG], w.safeCheck[EG], 4);
    lists("pawnShield", w.pawnShield[MG], w.pawnShield[EG], 4);
    lists("pawnStorm", w.pawnStorm[MG], w.pawnStorm[EG], 5);
    pair("toMove", w.toMove);
    pair("bishopPair", w.bishopPair);
    lists("outpost", w.outpost[MG], w.outpost[EG], 2);
    lists("threat", w.threat[MG], w.threat[EG], 4);
    lists("connectedPawn", w.connectedPawn[MG], w.connectedPawn[EG], 8);
    pair("blockedPassedPawn", w.blockedPassedPawn);
    pair("passedOwnKing", w.passedOwnKing);
    pair("passedEnemyKing", w.passedEnemyKing);
    return s.str() + "};\n";
}

int main(int argc, char** argv) {
    int rounds = 200;
    double resultShare = 0.5, hold = 1;
    std::vector<std::string> files;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a.rfind("--", 0) == 0 && i + 1 < argc) {
            const double value = std::atof(argv[++i]);
            if (a == "--rounds") rounds = static_cast<int>(value);
            else if (a == "--result-share") resultShare = value;
            else if (a == "--hold") hold = value;
            else { std::cerr << "unknown option " << a << "\n"; return 1; }
        } else files.push_back(a);
    }
    if (files.size() < 2) { std::cerr << "usage: tune include/EvalWeights.h DATA...\n"; return 1; }
    initZobrist();
    initMagics();

    Weights start(2 * COUNT);
    forEachWeight(WEIGHTS, [&](int i, const int& value) { start[i] = value; });

    // Every tenth game is only used to check the result, so that learning the games by heart shows up
    Data train, check;
    std::vector<int16_t> trainScores, checkScores;
    for (size_t f = 1; f < files.size(); f++) {
        std::ifstream in(files[f], std::ios::binary);
        if (!in) { std::cerr << "can't open " << files[f] << "\n"; return 1; }
        TrainingPosition p;
        while (in.read(reinterpret_cast<char*>(&p), sizeof p)) {
            if (Evaluation::hasLoneKing(p.board)) continue;
            Data& data = p.game % 10 == 0 ? check : train;
            (p.game % 10 == 0 ? checkScores : trainScores).push_back(p.score);
            const Board& b = p.board;
            const int phase = std::min(24, __builtin_popcountll(b.whiteKnights | b.blackKnights | b.whiteBishops | b.blackBishops)
                + 2 * __builtin_popcountll(b.whiteRooks | b.blackRooks) + 4 * __builtin_popcountll(b.whiteQueens | b.blackQueens));
            Example e;
            e.first = static_cast<uint32_t>(data.occurrences.size());
            findOccurrences(b, p.blackToMove, data.occurrences);
            e.last = static_cast<uint32_t>(data.occurrences.size());
            e.middlegame = phase / 24.0f;
            e.result = e.target = (p.result + 1) / 2.0f;

            GameState state;
            state.board = b;
            state.sideToMove = p.blackToMove ? BLACK : WHITE;
            const int score = p.blackToMove ? -Evaluation::evaluate(state) : Evaluation::evaluate(state);
            if (std::abs(scoreOf(data, e, start) - score) > 1.01) {
                std::cerr << "STOPPED: findOccurrences doesn't match Evaluation::evaluate. Update it, or rebuild tune.\n";
                return 1;
            }
            data.examples.push_back(e);
        }
    }
    if (train.examples.empty() || check.examples.empty()) { std::cerr << "not enough games\n"; return 1; }
    std::cout << train.examples.size() << " positions to learn from, " << check.examples.size() << " to check with; all match the engine's evaluation\n";

    const double scale = bestScale(train, start);
    for (auto [data, scores] : {std::pair{&train, &trainScores}, std::pair{&check, &checkScores}})
        for (size_t i = 0; i < data->examples.size(); i++)
            data->examples[i].target = static_cast<float>(resultShare * data->examples[i].result + (1 - resultShare) * expected((*scores)[i], scale));
    std::cout << "scale " << scale << "\n";
    auto report = [&](const char* name, const Weights& w) {
        std::printf("%-14s error %.6f learning, %.6f checking\n", name, error(train, w, scale, true), error(check, w, scale, true));
        std::fflush(stdout);
    };
    report("start", start);

    // Adam: step every weight downhill, with a step size that adapts to how steady its slope is
    Weights w = start, slope, average(2 * COUNT, 0), spread(2 * COUNT, 0);
    for (int round = 1; round <= rounds; round++) {
        error(train, w, scale, false, &slope);
        const double step = round < rounds * 2 / 3 ? 1.0 : 0.2;
        for (int i = 0; i < 2 * COUNT; i++) {
            const double g = slope[i] + hold * 1e-9 * (w[i] - start[i]);
            average[i] = 0.9 * average[i] + 0.1 * g;
            spread[i] = 0.999 * spread[i] + 0.001 * g * g;
            w[i] -= step * (average[i] / (1 - std::pow(0.9, round))) / (std::sqrt(spread[i] / (1 - std::pow(0.999, round))) + 1e-10);
        }
        if (round % 100 == 0) report(("round " + std::to_string(round)).c_str(), w);
    }

    // Moving a constant from a whole table into the piece's value changes nothing, so make every table
    // average 0 over the squares the piece really stands on. Then the values can be compared.
    std::vector<double> visits(6 * 64, 0);
    for (const auto& o : train.occurrences) if (o.place >= SQUARE && o.place < DOUBLED) visits[o.place - SQUARE] += std::abs(o.times);
    for (int phase : {MG, EG}) {
        for (int t = 0; t < 6; t++) {
            double sum = 0, n = 0;
            for (int sq = 0; sq < 64; sq++) { sum += visits[t * 64 + sq] * w[phase * COUNT + SQUARE + t * 64 + sq]; n += visits[t * 64 + sq]; }
            for (int sq = 0; sq < 64; sq++) {
                double& value = w[phase * COUNT + SQUARE + t * 64 + sq];
                value = t == 0 && (sq < 8 || sq >= 56) ? 0 : value - sum / n; // no pawns on the first and last rank
            }
            w[phase * COUNT + VALUE + t] = t == 5 ? 0 : w[phase * COUNT + VALUE + t] + sum / n;
        }
        // The same goes for lists where exactly one entry always counts: make the harmless one 0
        auto shift = [&](int first, int length, int harmless) {
            const double value = w[phase * COUNT + first + harmless];
            for (int i = 0; i < length; i++) w[phase * COUNT + first + i] -= value;
        };
        shift(DANGER, 5, 0);
        shift(KING_ATTACK, 16, 0);
        shift(SHIELD, 4, 3);
        shift(STORM, 5, 4);
    }

    EvalWeights tuned{};
    forEachWeight(tuned, [&](int i, int& value) { value = static_cast<int>(std::lround(w[i])); w[i] = value; });
    report("final, rounded", w);

    std::ifstream old(files[0]);
    std::string text((std::istreambuf_iterator<char>(old)), std::istreambuf_iterator<char>());
    const std::string marker = "WEIGHTS = {\n";
    const size_t at = text.find(marker);
    if (at == std::string::npos) { std::cerr << "no weights found in " << files[0] << "\n"; return 1; }
    std::ofstream(files[0]) << text.substr(0, at + marker.size()) << format(tuned);
    std::cout << "wrote " << files[0] << "\n";
}
