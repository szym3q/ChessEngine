#pragma once
#include "GameState.h"
#include "Search.h"
#include <random>
#include <vector>

// How long a search may take
struct SearchLimits {
    int depth = 64;
    int hardMs = 0; // stop after this many ms, finished or not (0 = no limit)
    int softMs = 0; // don't start another depth after this many ms (0 = no limit)
};

// Plans one move from what's left on the clock. movesToGo: moves until more time is added, if known
SearchLimits planClock(int leftMs, int incrementMs, int movesToGo = 30);

// Searches within the limits and always finds a move if there is one. Set stopSearch to false first;
// setting it to true from another thread ends the search early
std::vector<AnalyzedMove> think(const GameState& state, const SearchLimits& limits, int exactMoves);

// The computer's levels. The web app has the same ones in web/server.py
struct Level {
    const char* name;
    const char* description;
    SearchLimits limits;
    int spread;     // how many centipawns worse a move can be and still be tempting (0 = always the best)
    bool fullPower; // uses the thinking time and threads the player allows, instead of the limits here
    const char* strength; // roughly, measured against Stockfish limited to a rating (Full power: see fullPowerElo)
};
const int LEVEL_COUNT = 6;
extern const Level LEVELS[LEVEL_COUNT];

// Roughly how strong Full power is on Stockfish's scale, thinking this long per move
int fullPowerElo(int msPerMove, int threads);

// How many moves need exact scores for chooseMove at this level
int exactMovesFor(const Level& level);
// The best move, or on easier levels sometimes a slightly worse one. moves must not be empty
const AnalyzedMove& chooseMove(const std::vector<AnalyzedMove>& moves, const Level& level, std::mt19937& rng);
