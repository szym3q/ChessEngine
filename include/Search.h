#pragma once
#include "GameState.h"
#include "Move.h" 
#include <vector>
#include <string>
#include <atomic>

// A flag we can flip from the GUI to instantly stop the engine's background thread
extern std::atomic<bool> stopSearch;
// When playing on a clock: don't start another depth after this many ms (0 = no limit)
extern int softTimeLimitMs;
extern uint64_t searchNodes; // positions visited by the last search
extern Move killerMoves[64][2];
// History Heuristic table [fromSquare][toSquare]
extern int history[64][64];

//--- History for avoidong 3 fold repetition draws
extern uint64_t gameHistory[1024];
extern int gamePly;

struct AnalyzedMove {
    Move move;
    int score;
    std::string notation;
    std::vector<Move> line = {}; // expected continuation, starting with this move (top moves only)
};

void initZobrist(); // Generates the random keys for hashing
void clearTT();     // Wipes the transposition table memory

int quiescenceSearch(GameState& state, int alpha, int beta);

bool isKingInCheck(const GameState& state);
int search(GameState& state, int depth, int alpha, int beta);
int checkGameOver(const GameState& state);
std::vector<AnalyzedMove> getTopMoves(GameState state, int depth);

uint64_t generateHash(const GameState& state);