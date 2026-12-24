// Makes training data for tools/tune: the engine plays itself at a fixed depth from random openings,
// and every calm position is saved together with who won the game.
// Usage: selfplay OUTPUT SECONDS SEED [DEPTH]   (run one copy per free core, each with its own seed)
// Build: g++ -std=c++20 -O3 -march=native -Iinclude tools/selfplay.cpp $(ls src/*.cpp | grep -v -e main -e Renderer) -o build/selfplay
#include "training_position.h"
#include "Search.h"
#include "MoveGen.h"
#include "Game.h"
#include "Magics.h"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <vector>

const int WINNING = 1500;    // both sides agree on this for a few moves: the game is decided
const int OPENING_LIMIT = 400; // skip openings that are already this lopsided

static std::vector<Move> legalMoves(const GameState& state) {
    std::vector<Move> moves;
    for (const auto& m : MoveGen::generateMoves(state)) {
        GameState next = state;
        if (makeMove(next, m)) moves.push_back(m);
    }
    return moves;
}

// Bare kings, or one knight or bishop on the whole board
static bool cantWin(const Board& b) {
    if (b.whitePawns | b.blackPawns | b.whiteRooks | b.blackRooks | b.whiteQueens | b.blackQueens) return false;
    return __builtin_popcountll(b.whiteKnights | b.blackKnights | b.whiteBishops | b.blackBishops) <= 1;
}

int main(int argc, char** argv) {
    if (argc < 4) { std::cerr << "usage: selfplay OUTPUT SECONDS SEED [DEPTH]\n"; return 1; }
    const double seconds = std::atof(argv[2]);
    const uint32_t seed = std::atoi(argv[3]);
    const int depth = argc > 4 ? std::atoi(argv[4]) : 6;
    std::ofstream out(argv[1], std::ios::binary);
    std::mt19937 rng(seed);
    std::cout.setstate(std::ios::failbit); // the search prints its progress, which nobody reads here
    initZobrist();
    initMagics();

    const auto start = std::chrono::steady_clock::now();
    uint32_t games = 0;
    uint64_t saved = 0;
    int results[3] = {};

    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds) {
        GameState state;
        std::vector<uint64_t> seen = {state.hash};
        int halfmoves = 0;
        auto play = [&](const Move& m) {
            const bool forgets = m.piece == 'P' || m.piece == 'p' || (m.captured != '.' && m.captured != 'c');
            makeMove(state, m);
            halfmoves = forgets ? 0 : halfmoves + 1;
            if (forgets) seen.clear();
            seen.push_back(state.hash);
        };

        const int openingMoves = 7 + rng() % 4;
        bool usable = true;
        for (int i = 0; i < openingMoves && usable; i++) {
            const auto moves = legalMoves(state);
            if (moves.empty()) usable = false;
            else play(moves[rng() % moves.size()]);
        }
        if (!usable) continue;

        clearTT();
        std::vector<TrainingPosition> positions;
        int result = 0, decided = 0;
        for (int ply = 0; ply < 400; ply++) {
            if (const int over = checkGameOver(state)) { result = over == 1 ? 1 : over == 2 ? -1 : 0; break; }
            int repeats = 0;
            for (uint64_t h : seen) repeats += h == state.hash;
            if (repeats >= 3 || halfmoves >= 100 || cantWin(state.board)) break;

            gamePly = static_cast<int>(seen.size());
            std::copy(seen.begin(), seen.end(), gameHistory);
            const AnalyzedMove best = getTopMoves(state, depth, 1)[0];
            const int score = state.sideToMove == WHITE ? best.score : -best.score;
            if (ply == 0 && std::abs(score) > OPENING_LIMIT) { usable = false; break; }

            const int side = score > WINNING ? 1 : score < -WINNING ? -1 : 0;
            decided = side == 0 ? 0 : (decided * side > 0 ? decided + side : side);
            if (std::abs(decided) >= 6) { result = side; break; }

            // The evaluation is only asked about calm positions, so only learn from those
            const bool quiet = best.move.captured == '.' && best.move.promotion == '.' && !isKingInCheck(state);
            if (quiet && side == 0)
                positions.push_back({state.board, 0, static_cast<int16_t>(score), 0, state.sideToMove == BLACK});
            play(best.move);
        }
        if (!usable) continue;

        for (auto& p : positions) {
            p.game = seed * 1000000 + games;
            p.result = static_cast<int8_t>(result);
        }
        out.write(reinterpret_cast<const char*>(positions.data()), positions.size() * sizeof(TrainingPosition));
        saved += positions.size();
        results[result + 1]++;
        games++;
    }
    std::cerr << games << " games (White won " << results[2] << ", drew " << results[1] << ", lost " << results[0]
              << "), " << saved << " positions\n";
    return out ? 0 : 1;
}
