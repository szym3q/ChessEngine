#include "Search.h"
#include "Evaluation.h"
#include "MoveGen.h"
#include "Game.h"
#include "utils.h"
#include "uci.h"
#include "Zobrist.h"
#include <algorithm>
#include <random>
#include <chrono>
#include <functional>
#include <iostream>

const int INFINITY_SCORE = 1000000;
const int MATE_SCORE = 99999;

std::atomic<bool> stopSearch(false);
int softTimeLimitMs = 0;
Move killerMoves[64][2];
uint64_t searchNodes = 0;
int history[64][64] = {0};

// --- ZOBRIST HASHING & TT ---
uint64_t pieceKeys[12][64];
uint64_t sideKey;
uint64_t castlingKeys[16];
uint64_t enPassantKeys[8];

// --- TRUE GAME HISTORY (Draw Detection) ---
uint64_t searchStack[MAX_HISTORY]; 
int searchPly = 0;

uint64_t gameHistory[MAX_HISTORY];
int gamePly = 0;

void initZobrist() {
    std::mt19937_64 rng(12345); 
    for (int p = 0; p < 12; p++)
        for (int s = 0; s < 64; s++)
            pieceKeys[p][s] = rng();
    sideKey = rng();
    for (int i = 0; i < 16; i++) castlingKeys[i] = rng();
    for (int i = 0; i < 8; i++) enPassantKeys[i] = rng();
}

// Computes the hash from scratch. makeMove updates state.hash instead, which is much faster.
uint64_t generateHash(const GameState& state) {
    uint64_t hash = 0;
    for (int sq = 0; sq < 64; sq++) {
        char p = const_cast<Board&>(state.board).getPieceAt(static_cast<Square>(sq));
        if (p != '.') {
            hash ^= pieceKeys[pieceIndex(p)][sq];
        }
    }
    if (state.sideToMove == BLACK) hash ^= sideKey;
    hash ^= castlingKey(state) ^ enPassantKey(state);
    return hash;
}

enum TTFlag { HASH_EXACT, HASH_ALPHA, HASH_BETA };

struct TTEntry {
    uint64_t key = 0;
    int score = 0;
    int depth = -1;
    TTFlag flag;
    Move bestMove = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'}; 
};

const int TT_SIZE = 1048576; 
TTEntry tt[TT_SIZE];

void clearTT() {
    for (int i = 0; i < TT_SIZE; i++) tt[i] = TTEntry();
    
    // Wipe between games
    for (int i = 0; i < 64; i++) {
        killerMoves[i][0] = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'};
        killerMoves[i][1] = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'};
        for (int j = 0; j < 64; j++) {
            history[i][j] = 0;
        }
    }
}

// --- MOVE ORDERING ---
int getPieceValue(char piece) {
    switch (std::tolower(piece)) {
        case 'p': return 100; case 'n': return 320; case 'b': return 330;
        case 'r': return 500; case 'q': return 900; case 'k': return 20000;
        default: return 0;
    }
}

int scoreMove(const Move& move, const GameState& state, const Move& ttMove, int depth) {
    if (move.from == ttMove.from && move.to == ttMove.to && move.promotion == ttMove.promotion) {
        return 1000000; 
    }
    
    int score = 0;
    if (move.captured != '.' && move.captured != 'c' && move.captured != 'e') {
        score = 100000 + 10 * getPieceValue(move.captured) - getPieceValue(state.board.getPieceAt(move.from)); 
    } else if (move.captured == 'e') {
        score = 100000 + 10 * 100 - 100; 
    } else {
        if (depth >= 0 && depth < 64) {
            if (move.from == killerMoves[depth][0].from && move.to == killerMoves[depth][0].to) {
                return 90000; 
            } else if (move.from == killerMoves[depth][1].from && move.to == killerMoves[depth][1].to) {
                return 80000; 
            }
        }
        score += std::min(history[move.from][move.to], 50000);
    }
    if (move.promotion != '.') score += getPieceValue(move.promotion);
    
    return score;
}

bool isKingInCheck(const GameState& state) {
    Side us = state.sideToMove;
    Side them = (us == WHITE) ? BLACK : WHITE;
    Bitboard myKingBoard = (us == WHITE) ? state.board.whiteKing : state.board.blackKing;
    if (myKingBoard == 0) return false; 
    Square myKingSq = static_cast<Square>(__builtin_ctzll(myKingBoard));
    return state.board.isSquareAttacked(myKingSq, them);
}

// FAIL-SOFT QUIESCENCE SEARCH 
int quiescenceSearch(GameState& state, int alpha, int beta) {
    searchNodes++;
    if (stopSearch) return 0;

    bool inCheck = isKingInCheck(state);
    int bestScore = -INFINITY_SCORE; // Track true score 

    if (!inCheck) {
        bestScore = Evaluation::evaluate(state);
        if (bestScore >= beta) return bestScore;
        if (alpha < bestScore) alpha = bestScore;
    }

    MoveGen moveGen;
    auto moves = moveGen.generateMoves(state);

    std::vector<std::pair<Move, int>> scoredMoves;
    scoredMoves.reserve(moves.size());
    for (const auto& m : moves) {
        if (inCheck || m.captured != '.' || m.promotion == 'Q' || m.promotion == 'q') {
            scoredMoves.push_back({m, scoreMove(m, state, Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'}, 0)});
        }
    }
    std::sort(scoredMoves.begin(), scoredMoves.end(), [](const auto& a, const auto& b) { return a.second > b.second; });

    int legalMoves = 0;
    for (const auto& scoredMove : scoredMoves) {
        GameState nextState = state;
        if (makeMove(nextState, scoredMove.first)) {
            legalMoves++;
            int score = -quiescenceSearch(nextState, -beta, -alpha);
            
            if (stopSearch) return 0; 
            
            if (score > bestScore) bestScore = score;
            if (score > alpha) alpha = score;
            if (alpha >= beta) break;
        }
    }
    
    if (inCheck && legalMoves == 0) return -MATE_SCORE;
    return bestScore;
}

// Anything besides king and pawns?
static bool hasPieces(const GameState& state) {
    const Board& b = state.board;
    return (state.sideToMove == WHITE) ? (b.whiteKnights | b.whiteBishops | b.whiteRooks | b.whiteQueens)
                                       : (b.blackKnights | b.blackBishops | b.blackRooks | b.blackQueens);
}

// --- 2. MAIN SEARCH ---
int search(GameState& state, int depth, int alpha, int beta, bool allowNullMove) {
    searchNodes++;
    if (stopSearch) return 0;

    if (searchPly >= MAX_HISTORY) return Evaluation::evaluate(state); // no room left to track positions

    int alphaOrig = alpha;
    uint64_t hash = state.hash;

    int repCount = 0;
    for (int i = searchPly - 2; i >= 0; i -= 2) {
        if (searchStack[i] == hash) {
            repCount++;
            if (i >= gamePly) return 0; 
            if (repCount >= 2) return 0; 
        }
    }

    struct PlyTracker {
        PlyTracker(uint64_t h) { searchStack[searchPly++] = h; }
        ~PlyTracker() { searchPly--; }
    } tracker(hash);

    TTEntry& tte = tt[hash % TT_SIZE];
    Move ttBestMove = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'};
    
    if (tte.key == hash) {
        ttBestMove = tte.bestMove; 
        if (tte.depth >= depth) {
            if (tte.flag == HASH_EXACT) return tte.score;
            // Return true tte.score instead (flattening to alpha/beta was giving some bad results)
            if (tte.flag == HASH_ALPHA && tte.score <= alpha) return tte.score;
            if (tte.flag == HASH_BETA && tte.score >= beta) return tte.score;
        }
    }

    if (depth <= 0) return quiescenceSearch(state, alpha, beta);
    
    const bool inCheck = isKingInCheck(state);

    // Null move: if even passing is good enough, a real move will be too. That's not true when every
    // move makes things worse (zugzwang), which mostly happens with only king and pawns.
    if (allowNullMove && depth >= 3 && !inCheck && hasPieces(state)) {
        GameState nullState = state;
        nullState.sideToMove = (state.sideToMove == WHITE) ? BLACK : WHITE;
        nullState.enPassantSquare = -1; 
        nullState.hash ^= sideKey ^ enPassantKey(state);
        int nullScore = -search(nullState, depth - 3, -beta, -beta + 1, false);
        if (stopSearch) return 0; 
        if (nullScore >= beta) return nullScore; 
    }

    MoveGen moveGen;
    auto moves = moveGen.generateMoves(state);
    
    std::vector<std::pair<Move, int>> scoredMoves;
    scoredMoves.reserve(moves.size());
    for (const auto& m : moves) scoredMoves.push_back({m, scoreMove(m, state, ttBestMove, depth)});
    std::sort(scoredMoves.begin(), scoredMoves.end(), [](const auto& a, const auto& b) { return a.second > b.second; });

    int maxScore = -INFINITY_SCORE;
    int legalMoves = 0;
    int movesSearched = 0; 
    Move currentBestMove = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'};
    
    for (const auto& scoredMove : scoredMoves) {
        GameState nextState = state;
        if (makeMove(nextState, scoredMove.first)) {
            legalMoves++;
            movesSearched++;
            int score;

            bool isQuiet = (scoredMove.first.captured == '.' && scoredMove.first.promotion == '.');
            bool givesCheck = isKingInCheck(nextState);
            int extension = givesCheck ? 1 : 0; 

            if (movesSearched >= 4 && depth >= 3 && isQuiet && !inCheck && !givesCheck) {
                // search with a NULL WINDOW to avoid false scores
                score = -search(nextState, depth - 2 + extension, -alpha - 1, -alpha);
                if (score > alpha && score < beta) {
                    score = -search(nextState, depth - 1 + extension, -beta, -alpha);
                }
            } else {
                score = -search(nextState, depth - 1 + extension, -beta, -alpha);
            }
            
            if (stopSearch) return 0; 

            if (score > maxScore) {
                maxScore = score;
                currentBestMove = scoredMove.first; 
            }
            if (alpha < score) alpha = score;
            if (alpha >= beta) {
                if (isQuiet && depth >= 0 && depth < 64) {
                    if (killerMoves[depth][0].from != scoredMove.first.from || killerMoves[depth][0].to != scoredMove.first.to) {
                        killerMoves[depth][1] = killerMoves[depth][0]; 
                        killerMoves[depth][0] = scoredMove.first;      
                    }
                    history[scoredMove.first.from][scoredMove.first.to] += (depth * depth);
                }
                break; 
            }
        }
    }
    
    if (stopSearch) return 0; 

    if (legalMoves == 0) return inCheck ? -MATE_SCORE - depth : 0;

    tte.key = hash;
    tte.depth = depth;
    tte.score = maxScore;
    tte.bestMove = currentBestMove; 
    
    if (maxScore <= alphaOrig) tte.flag = HASH_ALPHA;
    else if (maxScore >= beta) tte.flag = HASH_BETA;
    else tte.flag = HASH_EXACT;

    return maxScore;
}

int checkGameOver(const GameState& state) {
    MoveGen moveGen;
    auto moves = moveGen.generateMoves(state);
    int legalMoves = 0;
    for (const auto& move : moves) {
        GameState temp = state;
        if (makeMove(temp, move)) legalMoves++;
    }
    if (legalMoves == 0) return isKingInCheck(state) ? ((state.sideToMove == WHITE) ? 2 : 1) : 3;
    return 0; 
}

// Follows the best moves stored in the TT, starting with a given first move
std::vector<Move> getLine(GameState state, const Move& first, int maxLength) {
    std::vector<Move> line = {first};
    makeMove(state, first);
    while (static_cast<int>(line.size()) < maxLength) {
        uint64_t h = state.hash;
        const TTEntry& tte = tt[h % TT_SIZE];
        // Only exact entries hold a real best move, the others are just cutoffs
        if (tte.key != h || tte.flag != HASH_EXACT || tte.bestMove.from == static_cast<Square>(-1)) break;
        line.push_back(tte.bestMove);
        makeMove(state, tte.bestMove);
    }
    return line;
}

std::vector<AnalyzedMove> getTopMoves(GameState state, int targetDepth, int exactMoves) {
    exactMoves = std::max(1, exactMoves);
    std::vector<AnalyzedMove> finalAnalyzed;
    auto startTime = std::chrono::high_resolution_clock::now(); 
    searchNodes = 0;
    int lastScore = 0; 

    // What worked in earlier searches still helps, but newer results should count more
    for (auto& row : history) for (int& value : row) value /= 2;
    
    searchPly = gamePly;
    for (int i = 0; i < gamePly; i++) searchStack[i] = gameHistory[i];

    for (int d = 1; d <= targetDepth; d++) {
        if (stopSearch) break;
        
        MoveGen moveGen;
        auto moves = moveGen.generateMoves(state);
        std::vector<std::pair<Move, int>> scoredMoves;

        for (const auto& m : moves) {
            int score = scoreMove(m, state, Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'}, d);
            for (size_t i = 0; i < finalAnalyzed.size(); i++) {
                if (finalAnalyzed[i].move.from == m.from && finalAnalyzed[i].move.to == m.to) {
                    score += 1000000 - (i * 1000); 
                    break;
                }
            }
            scoredMoves.push_back({m, score});
        }
        // stable sort ensures to not scramble ties
        std::stable_sort(scoredMoves.begin(), scoredMoves.end(), [](const auto& a, const auto& b) { return a.second > b.second; });

        std::vector<AnalyzedMove> currentDepthAnalyzed;
        std::vector<int> bestScores; // the best exactMoves scores at this depth, highest first

        for (const auto& scoredMove : scoredMoves) {
            if (stopSearch) break;
            
            GameState nextState = state;
            if (makeMove(nextState, scoredMove.first)) {
                char piece = const_cast<Board&>(state.board).getPieceAt(scoredMove.first.from);
                std::string notation = toAlgebraic(scoredMove.first, piece);
                
                // A move that can't get into the top exactMoves only has to be proven worse than them.
                // Until that many moves have a score, every move gets a full window.
                bool topIsFull = static_cast<int>(bestScores.size()) == exactMoves;
                int scoreToBeat = topIsFull ? bestScores.back() : -INFINITY_SCORE;
                int score = -search(nextState, d - 1, -INFINITY_SCORE, -scoreToBeat);

                if (stopSearch) break; 
                if (score > scoreToBeat) {
                    if (topIsFull) bestScores.pop_back();
                    bestScores.insert(std::upper_bound(bestScores.begin(), bestScores.end(), score, std::greater<int>()), score);
                }
                currentDepthAnalyzed.push_back({scoredMove.first, score, notation});
            }
        }
        
        if (stopSearch) break;

        // Stable, so an exact score stays ahead of an equal upper limit found after it
        std::stable_sort(currentDepthAnalyzed.begin(), currentDepthAnalyzed.end(), [](const AnalyzedMove& a, const AnalyzedMove& b) {
            return a.score > b.score;
        });

        if (!currentDepthAnalyzed.empty()) {
            bool bestMoveChanged = !finalAnalyzed.empty() &&
                moveToStr(finalAnalyzed[0].move) != moveToStr(currentDepthAnalyzed[0].move);
            finalAnalyzed = currentDepthAnalyzed;
            lastScore = finalAnalyzed[0].score; 
            
            std::string pvLine = "";
            for (size_t i = 0; i < finalAnalyzed.size() && i < 3 && static_cast<int>(i) < exactMoves; i++)
                finalAnalyzed[i].line = getLine(state, finalAnalyzed[i].move, d);
            for (const auto& m : finalAnalyzed[0].line) pvLine += moveToStr(m) + " ";

            int hashUsed = 0;
            for (int i = 0; i < 1000; i++) { if (tt[i].key != 0) hashUsed++; }

            auto currentTime = std::chrono::high_resolution_clock::now();
            int timeMs = std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - startTime).count();
            if (timeMs == 0) timeMs = 1; 
            uint64_t nps = (timeMs > 0) ? (searchNodes * 1000) / timeMs : 0;
            
            std::cout << "info depth " << d << " score cp " << lastScore << " time " << timeMs 
                      << " nodes " << searchNodes << " nps " << nps << " hashfull " << hashUsed
                      << " pv " << pvLine << std::endl;

            if (softTimeLimitMs > 0) {
                // Nothing left to think about: a forced move or a mate already found
                if (finalAnalyzed.size() == 1 || lastScore >= MATE_SCORE) break;
                // A new favourite move means the position is tricky, so allow extra time
                if (timeMs >= (bestMoveChanged ? softTimeLimitMs * 2 : softTimeLimitMs)) break;
            }
        }
    }
    
    return finalAnalyzed;
}