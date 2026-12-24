#include "Search.h"
#include "Evaluation.h"
#include "Magics.h"
#include "MoveGen.h"
#include "Game.h"
#include "utils.h"
#include "uci.h"
#include "Zobrist.h"
#include <algorithm>
#include <array>
#include <random>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>

const int INFINITY_SCORE = 1000000;
const int MATE_SCORE = 99999;
const int MATE_BOUND = 90000; // anything beyond this is a forced mate, not an evaluation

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
    switch (piece) {
        case 'P': case 'p': return 100;
        case 'N': case 'n': return 320;
        case 'B': case 'b': return 330;
        case 'R': case 'r': return 500;
        case 'Q': case 'q': return 900;
        case 'K': case 'k': return 20000;
        default: return 0;
    }
}

// Static exchange evaluation: what a capture wins or loses in centipawns if both sides keep taking back
// on that square with their cheapest piece, and either side may stop. Ignores pins and promotions.
int exchangeValue(const Board& b, const Move& move) {
    static const char PIECES[7] = "PNBRQK"; // cheapest first
    const Bitboard pieces[2][6] = {
        {b.whitePawns, b.whiteKnights, b.whiteBishops, b.whiteRooks, b.whiteQueens, b.whiteKing},
        {b.blackPawns, b.blackKnights, b.blackBishops, b.blackRooks, b.blackQueens, b.blackKing}};
    const Square to = move.to;
    const Bitboard target = 1ULL << to;
    const Bitboard notA = ~0x0101010101010101ULL, notH = ~0x8080808080808080ULL;
    const Bitboard diagonal = b.whiteBishops | b.blackBishops | b.whiteQueens | b.blackQueens;
    const Bitboard straight = b.whiteRooks | b.blackRooks | b.whiteQueens | b.blackQueens;

    Bitboard occupied = b.getOccupancy().allPieces ^ (1ULL << move.from);
    if (move.captured == 'e') occupied ^= 1ULL << (move.piece == 'P' ? to - 8 : to + 8);

    // Everything of either color that attacks the square. Sliders are added again below as lines open up
    Bitboard attackers =
        ((((target & notA) >> 9) | ((target & notH) >> 7)) & b.whitePawns) |
        ((((target & notA) << 7) | ((target & notH) << 9)) & b.blackPawns) |
        (getKnightAttacks(to) & (b.whiteKnights | b.blackKnights)) |
        (getKingAttacks(to) & (b.whiteKing | b.blackKing));

    int gain[33];
    int n = 0;
    gain[0] = move.captured == 'e' ? getPieceValue('P') : getPieceValue(move.captured);
    int onSquare = getPieceValue(move.piece);       // the piece that can be taken next
    int side = (move.piece >= 'A' && move.piece <= 'Z') ? 1 : 0; // the other side moves next

    while (n < 32) {
        Bitboard all = (attackers | (getBishopAttacks(to, occupied) & diagonal) | (getRookAttacks(to, occupied) & straight)) & occupied;
        int type = 0;
        while (type < 6 && !(all & pieces[side][type])) type++;
        if (type == 6) break;
        if (type == 5) { // a king can't take a defended piece
            Bitboard others = 0;
            for (Bitboard p : pieces[side ^ 1]) others |= p;
            if (all & others) break;
        }
        n++;
        gain[n] = onSquare - gain[n - 1];
        onSquare = getPieceValue(PIECES[type]);
        Bitboard from = all & pieces[side][type];
        occupied ^= from & -from;
        side ^= 1;
    }
    // Work backwards: each side only takes if that's better than stopping
    for (; n > 0; n--) gain[n - 1] = -std::max(-gain[n - 1], gain[n]);
    return gain[0];
}

int scoreMove(const Move& move, const Move& ttMove, int depth) {
    if (move.from == ttMove.from && move.to == ttMove.to && move.promotion == ttMove.promotion) {
        return 1000000; 
    }
    
    int score = 0;
    if (move.captured != '.' && move.captured != 'c' && move.captured != 'e') {
        score = 100000 + 10 * getPieceValue(move.captured) - getPieceValue(move.piece); 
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

// Hands out moves from best to worst score. Usually only the first few are needed before a cutoff,
// so it finds the next best one on request instead of sorting them all.
class MovePicker {
public:
    // Equal scores keep the order they were added in
    void add(const Move& move, int score) {
        moves[count] = move;
        keys[count] = score * 256 + (255 - count);
        count++;
    }
    // The next best move, or nullptr when there are none left
    const Move* next() {
        if (picked == count) return nullptr;
        int best = picked;
        for (int i = picked + 1; i < count; i++) if (keys[i] > keys[best]) best = i;
        std::swap(moves[picked], moves[best]);
        std::swap(keys[picked], keys[best]);
        return &moves[picked++];
    }

private:
    Move moves[256];
    int keys[256];
    int count = 0;
    int picked = 0;
};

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

    // In check every move counts, otherwise only captures and promotions
    MovePicker picker;
    for (const auto& m : inCheck ? MoveGen::generateMoves(state) : MoveGen::generateCaptures(state))
        picker.add(m, scoreMove(m, Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'}, 0));

    int legalMoves = 0;
    const int standPat = bestScore;
    while (const Move* next = picker.next()) {
        const Move& m = *next;
        if (!inCheck && m.promotion == '.') {
            // Skip captures that can't reach alpha, even with two pawns' worth of positional gains on top
            if (std::abs(alpha) < MATE_BOUND) {
                int most = standPat + getPieceValue(m.captured == 'e' ? 'P' : m.captured) + 200;
                if (most <= alpha) { bestScore = std::max(bestScore, most); continue; }
            }
            // Skip captures that lose material. Taking something at least as valuable never does
            if (m.captured != 'e' && getPieceValue(m.piece) > getPieceValue(m.captured) && exchangeValue(state.board, m) < 0) continue;
        }

        GameState nextState = state;
        if (makeMove(nextState, m)) {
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

// How many levels less to search a late quiet move: more the later it comes and the deeper the search is
static const auto lateMoveReductions = [] {
    std::array<std::array<int, 64>, 64> table{};
    for (int depth = 1; depth < 64; depth++)
        for (int moveNumber = 1; moveNumber < 64; moveNumber++)
            table[depth][moveNumber] = static_cast<int>(0.75 + std::log(depth) * std::log(moveNumber) / 2.25);
    return table;
}();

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

    // With a null window the only question is whether this position beats beta, not its exact score
    const bool isNullWindow = beta - alpha == 1;

    // Reverse futility: so far ahead this close to the end that the opponent can't make up for it
    if (isNullWindow && depth <= 6 && !inCheck && std::abs(beta) < MATE_BOUND && hasPieces(state)) {
        int staticEval = Evaluation::evaluate(state);
        if (staticEval - 80 * depth >= beta) return staticEval;
    }

    // Null move: if even passing is good enough, a real move will be too. That's not true when every
    // move makes things worse (zugzwang), which mostly happens with only king and pawns.
    if (allowNullMove && depth >= 3 && !inCheck && hasPieces(state)) {
        GameState nullState = state;
        nullState.sideToMove = (state.sideToMove == WHITE) ? BLACK : WHITE;
        nullState.enPassantSquare = -1; 
        nullState.hash ^= sideKey ^ enPassantKey(state);
        int nullScore = -search(nullState, depth - 3, -beta, -beta + 1, false);
        if (stopSearch) return 0; 
        // A mate found after passing isn't proven, so don't pass that score on
        if (nullScore >= beta) return nullScore < MATE_BOUND ? nullScore : beta;
    }

    MovePicker picker;
    for (const auto& m : MoveGen::generateMoves(state)) picker.add(m, scoreMove(m, ttBestMove, depth));

    int maxScore = -INFINITY_SCORE;
    int legalMoves = 0;
    int movesSearched = 0; 
    Move currentBestMove = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'};
    
    while (const Move* next = picker.next()) {
        const Move& m = *next;
        GameState nextState = state;
        if (makeMove(nextState, m)) {
            legalMoves++;
            movesSearched++;
            int score;

            bool isQuiet = (m.captured == '.' && m.promotion == '.');
            bool givesCheck = isKingInCheck(nextState);
            int extension = givesCheck ? 1 : 0; 

            const int fullDepth = depth - 1 + extension;

            if (movesSearched == 1) {
                score = -search(nextState, fullDepth, -beta, -alpha);
            } else {
                // Principal variation search: the first move is probably best, so only ask whether this one
                // beats it (null window), and look at late quiet moves less deeply
                int reduction = 0;
                if (movesSearched >= 4 && depth >= 3 && isQuiet && !inCheck && !givesCheck) {
                    reduction = lateMoveReductions[std::min(depth, 63)][std::min(movesSearched, 63)];
                    if (!isNullWindow) reduction--;
                    reduction = std::clamp(reduction, 1, depth - 2);
                }
                score = -search(nextState, fullDepth - reduction, -alpha - 1, -alpha);

                // Better than expected: check at full depth, then get the exact score
                if (stopSearch) return 0;
                if (reduction > 0 && score > alpha) score = -search(nextState, fullDepth, -alpha - 1, -alpha);
                if (stopSearch) return 0;
                if (score > alpha && score < beta) score = -search(nextState, fullDepth, -beta, -alpha);
            }
            
            if (stopSearch) return 0; 

            if (score > maxScore) {
                maxScore = score;
                currentBestMove = m; 
            }
            if (alpha < score) alpha = score;
            if (alpha >= beta) {
                if (isQuiet && depth >= 0 && depth < 64) {
                    if (killerMoves[depth][0].from != m.from || killerMoves[depth][0].to != m.to) {
                        killerMoves[depth][1] = killerMoves[depth][0]; 
                        killerMoves[depth][0] = m;      
                    }
                    history[m.from][m.to] += (depth * depth);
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
            int score = scoreMove(m, Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'}, d);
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
                int score = scoreToBeat + 1;
                if (topIsFull) score = -search(nextState, d - 1, -scoreToBeat - 1, -scoreToBeat);
                if (stopSearch) break;
                if (score > scoreToBeat) score = -search(nextState, d - 1, -INFINITY_SCORE, -scoreToBeat);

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