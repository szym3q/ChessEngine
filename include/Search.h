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
extern uint64_t searchNodes; // positions visited by the last search, all threads together
extern int searchDepth;      // the depth its result comes from

// How many threads search at once (default 1). Never call it while a search is running
const int MAX_THREADS = 64;
void setThreads(int count);

// Memory for the table of positions already searched. A new size empties the table, and like
// setThreads it can't change during a search
const int DEFAULT_HASH_MB = 32;
const int MAX_HASH_MB = 32768;
void setHash(int megabytes);

//--- History for avoidong 3 fold repetition draws
const int MAX_HISTORY = 1024;
extern uint64_t gameHistory[MAX_HISTORY];
extern int gamePly;

const int MATE_SCORE = 99999; // minus the number of moves by either side until mate, so sooner is better
const int MATE_BOUND = 90000; // anything beyond this is a forced mate, not an evaluation

const size_t MAX_LINES = 4; // how many of the best moves come with a line
struct AnalyzedMove {
    Move move;
    int score;
    std::string notation;
    std::vector<Move> line = {}; // expected continuation, starting with this move (top moves only)
};

void initZobrist(); // Generates the random keys for hashing
void clearTT();     // Forgets everything learned from earlier searches, for a new game

int exchangeValue(const Board& board, const Move& move); // what a capture wins or loses, in centipawns

bool isKingInCheck(const GameState& state);
int checkGameOver(const GameState& state);
// The best exactMoves moves get exact scores. The rest only get an upper limit, which is much
// faster: use 1 to just play the best move, and more when other moves' scores matter too.
std::vector<AnalyzedMove> getTopMoves(GameState state, int depth, int exactMoves);

uint64_t generateHash(const GameState& state);