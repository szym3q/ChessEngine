#include "Thinking.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

const Level LEVELS[LEVEL_COUNT] = {
    {"Beginner", "Looks one half-move ahead and often picks a weak one", {1, 1000, 0}, 400, false, "under 500 Elo"},
    {"Easy", "Looks one half-move ahead and sometimes picks a weak one", {1, 1000, 0}, 130, false, "under 500 Elo"},
    {"Medium", "Looks 3 half-moves ahead, with small slips", {3, 1000, 0}, 35, false, "~1300 Elo"},
    {"Advanced", "Looks 5 half-moves ahead, with a small slip now and then", {5, 1000, 0}, 15, false, "~1800 Elo"},
    {"Hard", "Looks 7 half-moves ahead and plays its best move", {7, 1000, 0}, 0, false, "~2300 Elo"},
    {"Full power", "Looks as far ahead as the time and threads allow", {}, 0, true, ""},
};

SearchLimits planClock(int leftMs, int incrementMs, int movesToGo) {
    // Plan for about 30 more moves, and spend most of the increment
    if (movesToGo <= 0 || movesToGo > 30) movesToGo = 30;
    // Keep a reserve for delays outside the search
    leftMs = std::max(1, leftMs - std::min(200, leftMs / 4 + 20));
    const int target = leftMs / movesToGo + incrementMs * 3 / 4;

    SearchLimits limits;
    // Hard limit: cut the search off. Never risk more than a third of the clock.
    limits.hardMs = std::max(5, std::min(target * 5 / 2, leftMs / 3));
    // Soft limit: the next depth takes a few times longer, so stop early
    limits.softMs = std::max(1, std::min(target / 2, limits.hardMs));
    if (limits.hardMs > 50) limits.hardMs -= 50;
    return limits;
}

std::vector<AnalyzedMove> think(const GameState& state, const SearchLimits& limits, int exactMoves) {
    std::atomic<bool> done(false);
    std::thread timer;
    if (limits.hardMs > 0) {
        timer = std::thread([&done, hardMs = limits.hardMs] {
            const auto start = std::chrono::steady_clock::now();
            while (!done) {
                if (std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(hardMs)) {
                    stopSearch = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
    }

    softTimeLimitMs = limits.softMs;
    auto moves = getTopMoves(state, limits.depth, exactMoves);
    done = true;
    if (timer.joinable()) timer.join();

    // Stopped before even depth 1 was done: finish depth 1 so there is always a move to play
    if (moves.empty()) {
        stopSearch = false;
        moves = getTopMoves(state, 1, exactMoves);
    }
    return moves;
}

int fullPowerElo(int msPerMove, int threads) {
    // Measured with one thread: 2830 at 1 s per move and 2600 at about 0.15 s. What more time and
    // more threads add is a careful guess
    const double doublings = std::log2(msPerMove / 1000.0);
    const double elo = 2830 + (doublings < 0 ? 84 : 50) * doublings + 35 * std::log2(threads);
    return std::min(3200, static_cast<int>(std::lround(elo / 50)) * 50); // Stockfish's scale ends there
}

int exactMovesFor(const Level& level) {
    return level.spread ? 256 : 1; // to pick a weaker move on purpose, every score has to be right
}

const AnalyzedMove& chooseMove(const std::vector<AnalyzedMove>& moves, const Level& level, std::mt19937& rng) {
    if (level.spread == 0) return moves[0];
    std::vector<double> weights;
    for (const auto& m : moves) weights.push_back(std::exp(static_cast<double>(m.score - moves[0].score) / level.spread));
    return moves[std::discrete_distribution<size_t>(weights.begin(), weights.end())(rng)];
}
