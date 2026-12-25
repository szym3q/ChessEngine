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
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#ifdef __linux__
#include <sys/mman.h>
#endif

const int INFINITY_SCORE = 1000000;
const int MATE_SCORE = 99999; // minus the number of moves by either side until mate, so sooner is better
const int MATE_BOUND = 90000; // anything beyond this is a forced mate, not an evaluation

std::atomic<bool> stopSearch(false);
int softTimeLimitMs = 0;
uint64_t searchNodes = 0;
int searchDepth = 0;

// --- ZOBRIST HASHING & TT ---
uint64_t pieceKeys[12][64];
uint64_t sideKey;
uint64_t castlingKeys[16];
uint64_t enPassantKeys[8];

// --- TRUE GAME HISTORY (Draw Detection) ---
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

const Move NO_MOVE = Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'};

struct TTEntry {
    int score = 0;
    int depth = 0;
    TTFlag flag = HASH_EXACT;
    Move bestMove = NO_MOVE;
};

// The table is shared by all search threads, without locks because those would be far too slow. An entry
// is packed into one number, stored next to the position's hash mixed with that number. If two threads
// write to the same slot at once, the halves don't fit together and the slot counts as empty.
class TranspositionTable {
public:
    TranspositionTable() { resize(DEFAULT_HASH_MB); }

    // Uses at most this much memory: the number of slots is always a power of two, so finding one is fast
    void resize(int megabytes) {
        size_t wanted = MIN_SLOTS;
        while (wanted * 2 * sizeof(Slot) <= static_cast<size_t>(megabytes) << 20) wanted *= 2;
        if (slots && wanted == mask + 1) return;
        slots.reset(); // first, so the old and the new table never need memory at the same time
        while (!(slots = allocate(wanted)) && wanted > MIN_SLOTS) wanted /= 2; // not enough memory: take what there is
        if (!slots) throw std::bad_alloc();
        mask = wanted - 1;
    }

    bool find(uint64_t hash, TTEntry& entry) const {
        const Slot& slot = slots[hash & mask];
        const uint64_t data = slot.data.load(std::memory_order_relaxed);
        if ((slot.check.load(std::memory_order_relaxed) ^ data) != hash || data == 0) return false;
        entry.score = static_cast<int>(data & 0x1FFFFF) - SCORE_OFFSET;
        entry.depth = data >> 21 & 0xFF;
        entry.flag = static_cast<TTFlag>(data >> 29 & 3);
        entry.bestMove = {static_cast<Square>(data >> 31 & 63), static_cast<Square>(data >> 37 & 63),
                          LETTERS[data >> 43 & 15], LETTERS[data >> 47 & 15], LETTERS[data >> 51 & 15]};
        return true;
    }
    void store(uint64_t hash, const TTEntry& entry) {
        const Move& m = entry.bestMove;
        const uint64_t data = static_cast<uint64_t>(entry.score + SCORE_OFFSET) | static_cast<uint64_t>(entry.depth) << 21 |
            static_cast<uint64_t>(entry.flag) << 29 | static_cast<uint64_t>(m.from) << 31 | static_cast<uint64_t>(m.to) << 37 |
            code(m.piece) << 43 | code(m.captured) << 47 | code(m.promotion) << 51;
        Slot& slot = slots[hash & mask];
        slot.check.store(hash ^ data, std::memory_order_relaxed);
        slot.data.store(data, std::memory_order_relaxed);
    }
    void clear() {
        for (size_t i = 0; i <= mask; i++) {
            slots[i].check.store(0, std::memory_order_relaxed);
            slots[i].data.store(0, std::memory_order_relaxed);
        }
    }
    int usedPerMille() const {
        int used = 0;
        for (int i = 0; i < 1000; i++) used += slots[i].data.load(std::memory_order_relaxed) != 0;
        return used;
    }

private:
    static constexpr size_t MIN_SLOTS = 65536; // 1 MB
    static constexpr int SCORE_OFFSET = 1 << 20; // more than any score, so what's stored is never negative
    static constexpr char LETTERS[17] = ".PNBRQKpnbrqkce"; // everything a Move's letters can be
    static uint64_t code(char letter) {
        static constexpr auto codes = [] {
            std::array<uint8_t, 128> table{};
            for (int i = 0; i < 15; i++) table[static_cast<int>(LETTERS[i])] = i;
            return table;
        }();
        return codes[static_cast<int>(letter)];
    }
    struct Slot {
        std::atomic<uint64_t> check{0};
        std::atomic<uint64_t> data{0};
    };
    struct Free { void operator()(Slot* memory) const { ::operator delete[](memory, PAGE); } };
    using Slots = std::unique_ptr<Slot[], Free>;

    // Every lookup lands somewhere else, so with the usual 4 KB pages the processor keeps having to look up
    // where the page is. Pages of 2 MB make that rare. The system may refuse them, then it's only slower.
    static constexpr std::align_val_t PAGE{2 << 20};
    static Slots allocate(size_t count) {
        void* memory = ::operator new[](count * sizeof(Slot), PAGE, std::nothrow);
        if (!memory) return nullptr;
#ifdef __linux__
        madvise(memory, count * sizeof(Slot), MADV_HUGEPAGE);
#endif
        Slot* first = static_cast<Slot*>(memory);
        std::uninitialized_default_construct_n(first, count); // all empty
        return Slots(first);
    }

    Slots slots;
    size_t mask = 0; // number of slots - 1
};
static TranspositionTable tt;

// The search counts the moves to a mate from the start of the search. The table has to count them from the
// position itself, because the same position can come up at another distance. ply = moves made so far
static int mateFromHere(int score, int ply) { return score > MATE_BOUND ? score + ply : score < -MATE_BOUND ? score - ply : score; }
static int mateFromStart(int score, int ply) { return score > MATE_BOUND ? score - ply : score < -MATE_BOUND ? score + ply : score; }

// --- SEARCH THREADS ---
// Every thread searches the whole position by itself. They end up in different places at different times,
// and what one stores in the table saves the others work, so together they get deeper.

// Positions some thread is searching right now. Another thread that gets to one of them looks at its other
// moves first: when it comes back, the answer is probably in the table already.
class BusyPositions {
public:
    static constexpr int MIN_DEPTH = 3; // below this, waiting costs more than doing it twice
    bool contains(uint64_t hash) const { return slots[hash % SIZE].load(std::memory_order_relaxed) == hash; }
    void add(uint64_t hash) { slots[hash % SIZE].store(hash, std::memory_order_relaxed); }
    void remove(uint64_t hash) {
        std::atomic<uint64_t>& slot = slots[hash % SIZE];
        if (slot.load(std::memory_order_relaxed) == hash) slot.store(0, std::memory_order_relaxed);
    }

private:
    static constexpr int SIZE = 16384;
    std::atomic<uint64_t> slots[SIZE] = {};
};
static BusyPositions busy;

// Marks a position as busy for as long as this object exists, also when the search is stopped halfway
struct BusyMark {
    uint64_t hash;
    bool active;
    BusyMark(uint64_t hash, bool active) : hash(hash), active(active) { if (active) busy.add(hash); }
    ~BusyMark() { if (active) busy.remove(hash); }
    BusyMark(const BusyMark&) = delete;
    BusyMark& operator=(const BusyMark&) = delete;
};

// What one thread knows by itself
class Worker {
public:
    std::atomic<uint64_t> nodes{0}; // written by this thread only, but others may look
    std::atomic<bool> giveUp{false}; // set by others: this depth isn't needed anymore
    int depth = 0; // what it's searching now

    void forget();       // for a new game
    void startSearch();
    // Searches every root move to one depth. previous is the result of the last depth, for move ordering.
    // Returns nothing if it was stopped before it was done.
    std::vector<AnalyzedMove> searchRoot(const GameState& state, int depth, int exactMoves, const std::vector<AnalyzedMove>& previous);

private:
    static constexpr int MAX_KILLER_PLY = 128;
    Move killerMoves[MAX_KILLER_PLY][2]; // the last quiet moves that caused a cutoff at each ply

    // How well quiet moves did: up when they cause a cutoff, down when another move had to do it.
    // By color, from and to, and by piece and target square after a certain move one or two plies earlier
    static constexpr int HISTORY_LIMIT = 8192;
    int16_t history[2][64][64];
    int16_t replyHistory[2][12][64][12][64];
    struct MadeMove { int piece = -1, to = 0; }; // piece -1: none, or a null move
    MadeMove madeMoves[MAX_HISTORY + 8]; // the way to the current position. madeMoves[ply + 2] is made at this ply

    struct KnownEvaluation { uint64_t hash = 0; int score = 0; };
    KnownEvaluation evaluations[16384]; // of recent positions, because many come up again

    uint64_t searchStack[MAX_HISTORY]; // positions on the way to the current one, starting with the game's
    int searchPly = 0;

    bool stopped() const { return stopSearch.load(std::memory_order_relaxed) || giveUp.load(std::memory_order_relaxed); }
    void countNode() { nodes.store(nodes.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed); }
    int evaluate(const GameState& state);
    int quietScore(const Move& move, int ply) const;
    void learnQuiet(const Move& move, int ply, int bonus);
    int scoreMove(const Move& move, const Move& ttMove, int ply) const;
    int quiescenceSearch(GameState& state, int alpha, int beta, int ply);
    int search(GameState& state, int depth, int alpha, int beta, bool allowNullMove = true);
};

static std::vector<std::unique_ptr<Worker>> workers;

void setThreads(int count) {
    workers.resize(std::clamp(count, 1, MAX_THREADS));
    for (auto& worker : workers)
        if (!worker) {
            worker = std::make_unique<Worker>();
            worker->forget();
        }
}

void Worker::forget() {
    for (auto& pair : killerMoves) pair[0] = pair[1] = NO_MOVE;
    std::memset(history, 0, sizeof history);
    std::memset(replyHistory, 0, sizeof replyHistory);
}

void Worker::startSearch() {
    nodes = 0;
    depth = 0;
    // The history of earlier searches still helps, but killers belong to a ply and those have shifted
    for (auto& pair : killerMoves) pair[0] = pair[1] = NO_MOVE;
    searchPly = gamePly;
    for (int i = 0; i < gamePly; i++) searchStack[i] = gameHistory[i];
}

void setHash(int megabytes) { tt.resize(std::clamp(megabytes, 1, MAX_HASH_MB)); }

void clearTT() {
    tt.clear();
    for (auto& worker : workers) worker->forget();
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

static bool isSameMove(const Move& a, const Move& b) { return a.from == b.from && a.to == b.to && a.promotion == b.promotion; }

int Worker::evaluate(const GameState& state) {
    KnownEvaluation& known = evaluations[state.hash % 16384];
    if (known.hash != state.hash) known = {state.hash, Evaluation::evaluate(state)};
    return known.score;
}

int Worker::quietScore(const Move& move, int ply) const {
    const int piece = pieceIndex(move.piece);
    int score = history[piece >= 6][move.from][move.to];
    for (int back : {1, 2}) {
        const MadeMove& before = madeMoves[ply + 2 - back];
        if (before.piece >= 0) score += replyHistory[back - 1][before.piece][before.to][piece][move.to];
    }
    return score;
}

void Worker::learnQuiet(const Move& move, int ply, int bonus) {
    // The closer to the limit, the smaller the steps, so it never gets past it and old results fade
    auto learn = [bonus](int16_t& value) { value += bonus - value * std::abs(bonus) / HISTORY_LIMIT; };
    const int piece = pieceIndex(move.piece);
    learn(history[piece >= 6][move.from][move.to]);
    for (int back : {1, 2}) {
        const MadeMove& before = madeMoves[ply + 2 - back];
        if (before.piece >= 0) learn(replyHistory[back - 1][before.piece][before.to][piece][move.to]);
    }
}

// From best to worst: the table's move, captures, killers, other quiet moves. Losing captures start with the
// other captures, but search() moves them to the end
const int CAPTURE_SCORE = 100000;
const int LOSING_CAPTURE_SCORE = -100000;

int Worker::scoreMove(const Move& move, const Move& ttMove, int ply) const {
    if (isSameMove(move, ttMove)) return 1000000;

    int score = 0;
    if (move.captured != '.' && move.captured != 'c' && move.captured != 'e') {
        score = CAPTURE_SCORE + 10 * getPieceValue(move.captured) - getPieceValue(move.piece); 
    } else if (move.captured == 'e') {
        score = CAPTURE_SCORE + 10 * 100 - 100; 
    } else {
        if (ply < MAX_KILLER_PLY) {
            if (move.from == killerMoves[ply][0].from && move.to == killerMoves[ply][0].to) return 90000;
            if (move.from == killerMoves[ply][1].from && move.to == killerMoves[ply][1].to) return 80000;
        }
        score += quietScore(move, ply);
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
    int lastScore() const { return keys[picked - 1] >> 8; }
    // Puts the move just handed out back with another score, to come up again later
    void putBack(int score) {
        picked--;
        keys[picked] = score * 256 + (keys[picked] & 255);
    }
    void dropQuiets() {
        int kept = picked;
        for (int i = picked; i < count; i++) {
            if (moves[i].captured == '.' && moves[i].promotion == '.') continue;
            moves[kept] = moves[i];
            keys[kept++] = keys[i];
        }
        count = kept;
    }

private:
    Move moves[256];
    int keys[256];
    int count = 0;
    int picked = 0;
};

// The table knows nothing about the game so far. Right after our own move, look at the replies
// instead of trusting it, or the opponent could repeat a position for the third time unnoticed.
// The same goes for the 50-move rule when it gets close
static bool canTrustTable(const GameState& state, int ply) { return ply > 1 && state.halfmoveClock < 90; }

// Does the table's score settle whether this position is above beta or below alpha?
static bool isCutoff(const TTEntry& entry, int alpha, int beta) {
    return entry.flag == HASH_EXACT || (entry.flag == HASH_ALPHA && entry.score <= alpha) || (entry.flag == HASH_BETA && entry.score >= beta);
}

static TTFlag tableFlag(int score, int alphaOrig, int beta) {
    return score <= alphaOrig ? HASH_ALPHA : score >= beta ? HASH_BETA : HASH_EXACT;
}

// FAIL-SOFT QUIESCENCE SEARCH
int Worker::quiescenceSearch(GameState& state, int alpha, int beta, int ply) {
    countNode();
    if (stopped()) return 0;

    const int alphaOrig = alpha;
    Move bestMove = NO_MOVE;
    TTEntry tte;
    const bool inTable = tt.find(state.hash, tte);
    if (inTable) {
        tte.score = mateFromStart(tte.score, ply);
        if (canTrustTable(state, ply) && isCutoff(tte, alpha, beta)) return tte.score;
    }

    bool inCheck = isKingInCheck(state);
    int bestScore = -INFINITY_SCORE; // Track true score

    if (!inCheck) {
        bestScore = evaluate(state);
        if (bestScore >= beta) return bestScore;
        if (alpha < bestScore) alpha = bestScore;
    }

    // In check every move counts, otherwise only captures and promotions
    MovePicker picker;
    for (const auto& m : inCheck ? MoveGen::generateMoves(state) : MoveGen::generateCaptures(state))
        picker.add(m, scoreMove(m, inTable ? tte.bestMove : NO_MOVE, ply));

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
            int score = -quiescenceSearch(nextState, -beta, -alpha, ply + 1);
            
            if (stopped()) return 0; 
            
            if (score > bestScore) bestScore = score;
            if (score > alpha) {
                alpha = score;
                bestMove = m;
            }
            if (alpha >= beta) break;
        }
    }
    
    if (inCheck && legalMoves == 0) return -MATE_SCORE + ply;
    // Worth remembering if a move raised the score, but not in place of a real search
    if (bestMove.from != NO_MOVE.from && !(inTable && tte.depth > 0))
        tt.store(state.hash, {mateFromHere(bestScore, ply), 0, tableFlag(bestScore, alphaOrig, beta), bestMove});
    return bestScore;
}

// Anything besides king and pawns?
static bool hasPieces(const GameState& state) {
    const Board& b = state.board;
    return (state.sideToMove == WHITE) ? (b.whiteKnights | b.whiteBishops | b.whiteRooks | b.whiteQueens)
                                       : (b.blackKnights | b.blackBishops | b.blackRooks | b.blackQueens);
}

// Up to this depth, moves and positions that look hopeless are skipped without a real search
const int PRUNING_DEPTH = 6;

// How many levels less to search a late move: more the later it comes and the deeper the search is
static const auto lateMoveReductions = [] {
    std::array<std::array<int, 64>, 64> table{};
    for (int depth = 1; depth < 64; depth++)
        for (int moveNumber = 1; moveNumber < 64; moveNumber++)
            table[depth][moveNumber] = static_cast<int>(0.75 + std::log(depth) * std::log(moveNumber) / 1.9);
    return table;
}();

// --- 2. MAIN SEARCH ---
int Worker::search(GameState& state, int depth, int alpha, int beta, bool allowNullMove) {
    countNode();
    if (stopped()) return 0;

    if (searchPly >= MAX_HISTORY) return Evaluation::evaluate(state); // no room left to track positions

    int alphaOrig = alpha;
    const int ply = searchPly - gamePly + 1; // moves made since the start of the search
    uint64_t hash = state.hash;

    int repCount = 0;
    for (int i = searchPly - 2; i >= 0; i -= 2) {
        if (searchStack[i] == hash) {
            repCount++;
            if (i >= gamePly) return 0; 
            if (repCount >= 2) return 0; 
        }
    }

    // 50-move rule, unless this move is checkmate. If the game went on past it anyway, it no longer matters
    if (state.halfmoveClock >= 100 && state.halfmoveClock - ply < 100 && !(isKingInCheck(state) && checkGameOver(state))) return 0;

    struct PlyTracker {
        Worker& worker;
        PlyTracker(Worker& w, uint64_t h) : worker(w) { worker.searchStack[worker.searchPly++] = h; }
        ~PlyTracker() { worker.searchPly--; }
    } tracker(*this, hash);

    TTEntry tte;
    Move ttBestMove = NO_MOVE;
    
    const bool inTable = tt.find(hash, tte);
    if (inTable) {
        ttBestMove = tte.bestMove;
        tte.score = mateFromStart(tte.score, ply);
        // Return true tte.score (flattening to alpha/beta was giving some bad results)
        if (tte.depth >= depth && canTrustTable(state, ply) && isCutoff(tte, alpha, beta)) return tte.score;
    }

    if (depth <= 0) return quiescenceSearch(state, alpha, beta, ply);
    
    const bool inCheck = isKingInCheck(state);

    // With a null window the only question is whether this position beats beta, not its exact score
    const bool isNullWindow = beta - alpha == 1;

    MadeMove& madeMove = madeMoves[ply + 2];
    madeMove.piece = -1;

    // How good it looks without searching. The table's score is better if it says which way the evaluation is off
    int staticEval = 0;
    if (!inCheck) {
        staticEval = evaluate(state);
        if (inTable && std::abs(tte.score) < MATE_BOUND && (tte.flag == HASH_EXACT || (tte.flag == HASH_BETA) == (tte.score > staticEval)))
            staticEval = tte.score;
    }

    // Without a move from the table to try first, searching is slow. Do it one level less deep: next time there is one
    if (depth >= 4 && !inTable) depth--;

    // Reverse futility: so far ahead this close to the end that the opponent can't make up for it
    if (isNullWindow && depth <= PRUNING_DEPTH && !inCheck && std::abs(beta) < MATE_BOUND && hasPieces(state) && staticEval - 60 * depth >= beta)
        return staticEval;

    // Null move: if even passing is good enough, a real move will be too. That's not true when every
    // move makes things worse (zugzwang), which mostly happens with only king and pawns.
    if (allowNullMove && isNullWindow && depth >= 3 && !inCheck && staticEval >= beta && std::abs(beta) < MATE_BOUND && hasPieces(state)) {
        GameState nullState = state;
        nullState.sideToMove = (state.sideToMove == WHITE) ? BLACK : WHITE;
        nullState.enPassantSquare = -1; 
        nullState.hash ^= sideKey ^ enPassantKey(state);
        const int nullDepth = depth - 4 - depth / 4 - std::min((staticEval - beta) / 200, 3);
        int nullScore = -search(nullState, nullDepth, -beta, -beta + 1, false);
        if (stopped()) return 0; 
        // A mate found after passing isn't proven, so don't pass that score on
        if (nullScore >= beta) return nullScore < MATE_BOUND ? nullScore : beta;
    }

    MovePicker picker;
    for (const auto& m : MoveGen::generateMoves(state)) picker.add(m, scoreMove(m, ttBestMove, ply));

    Move quietsTried[64]; // without a cutoff
    int quietCount = 0;
    int maxScore = -INFINITY_SCORE;
    int legalMoves = 0;
    int movesSearched = 0; // place of the current move in the order, starting with 1
    Move currentBestMove = NO_MOVE;
    
    // Moves put off because another thread is searching them, with their place in the order
    const bool canPutOff = workers.size() > 1 && depth >= BusyPositions::MIN_DEPTH;
    struct PutOff { Move move; int number; } putOff[256];
    int putOffCount = 0, putOffDone = 0;

    while (true) {
        const Move* next = picker.next();
        const bool isSecondTry = !next;
        if (isSecondTry && putOffDone == putOffCount) break;
        const Move m = isSecondTry ? putOff[putOffDone].move : *next;
        const bool isQuiet = (m.captured == '.' && m.promotion == '.');
        const bool isCapture = (m.captured != '.' && m.captured != 'c' && m.captured != 'e');
        const bool canLose = isCapture && getPieceValue(m.piece) > getPieceValue(m.captured);

        // Captures that lose material come last. Working that out is slow, so only do it when it's their turn
        if (!isSecondTry && canLose && picker.lastScore() > 0 && !isSameMove(m, ttBestMove) && exchangeValue(state.board, m) < 0) {
            picker.putBack(LOSING_CAPTURE_SCORE + picker.lastScore() - CAPTURE_SCORE);
            continue;
        }
        const bool isLosingCapture = !isSecondTry && picker.lastScore() < 0 && isCapture;

        // Close to the end, skip moves that are very unlikely to help, once there's a move that doesn't get mated
        const bool canSkip = !isSecondTry && depth <= PRUNING_DEPTH && legalMoves > 0 && maxScore > -MATE_BOUND && !inCheck && hasPieces(state);
        if (canSkip && isQuiet) {
            const bool triedEnough = isNullWindow && quietCount >= 3 + depth * depth;
            const bool tooFarBehind = std::abs(alpha) < MATE_BOUND && staticEval + 100 + 60 * depth <= alpha;
            if (triedEnough || tooFarBehind) {
                picker.dropQuiets(); // the same goes for all that are left
                continue;
            }
        }

        GameState nextState = state;
        if (makeMove(nextState, m)) {
            const bool givesCheck = isKingInCheck(nextState);
            if (canSkip && !givesCheck) { // moves that lose too much material
                if (isQuiet && exchangeValue(state.board, m) < -50 * depth) { legalMoves++; continue; }
                if (canLose && m.promotion == '.' && exchangeValue(state.board, m) < -100 * depth) { legalMoves++; continue; }
            }
            if (isSecondTry) movesSearched = putOff[putOffDone++].number;
            else movesSearched = ++legalMoves;
            if (canPutOff && !isSecondTry && movesSearched > 1 && busy.contains(nextState.hash)) {
                putOff[putOffCount++] = {m, movesSearched};
                continue;
            }
            const BusyMark mark(nextState.hash, canPutOff);
            int score;

            madeMove = {pieceIndex(m.piece), m.to};

            // Look one level deeper after a check, unless it just gives something away
            const int extension = givesCheck && exchangeValue(state.board, m) >= 0 ? 1 : 0;
            const int fullDepth = depth - 1 + extension;

            if (movesSearched == 1) {
                score = -search(nextState, fullDepth, -beta, -alpha);
            } else {
                // Principal variation search: the first move is probably best, so only ask whether this one
                // beats it (null window), and look at late moves less deeply
                int reduction = 0;
                if (movesSearched >= 4 && depth >= 3 && (isQuiet || isLosingCapture) && !inCheck && !givesCheck) {
                    reduction = lateMoveReductions[std::min(depth, 63)][std::min(movesSearched, 63)];
                    if (!isNullWindow) reduction--;
                    if (isQuiet) reduction -= std::clamp(quietScore(m, ply) / 6000, -2, 2); // less if it often did well
                    reduction = std::clamp(reduction, 1, depth - 2);
                }
                score = -search(nextState, fullDepth - reduction, -alpha - 1, -alpha);

                // Better than expected: check at full depth, then get the exact score
                if (stopped()) return 0;
                if (reduction > 0 && score > alpha) score = -search(nextState, fullDepth, -alpha - 1, -alpha);
                if (stopped()) return 0;
                if (score > alpha && score < beta) score = -search(nextState, fullDepth, -beta, -alpha);
            }
            
            if (stopped()) return 0; 

            if (score > maxScore) {
                maxScore = score;
                currentBestMove = m; 
            }
            if (alpha < score) alpha = score;
            if (alpha >= beta) {
                if (isQuiet) {
                    if (ply < MAX_KILLER_PLY && (killerMoves[ply][0].from != m.from || killerMoves[ply][0].to != m.to)) {
                        killerMoves[ply][1] = killerMoves[ply][0];
                        killerMoves[ply][0] = m;
                    }
                    const int bonus = std::min(12 * depth * depth + 60 * depth, 1500);
                    learnQuiet(m, ply, bonus);
                    for (int i = 0; i < quietCount; i++) learnQuiet(quietsTried[i], ply, -bonus);
                }
                break;
            }
            if (isQuiet && quietCount < 64) quietsTried[quietCount++] = m;
        }
    }
    
    if (stopped()) return 0; 

    if (legalMoves == 0) return inCheck ? -MATE_SCORE + ply : 0;

    tte.depth = depth;
    tte.score = mateFromHere(maxScore, ply);
    tte.flag = tableFlag(maxScore, alphaOrig, beta);
    // If every move was too bad, the "best" one says little. Then an older move from the table is a better guess
    if (tte.flag != HASH_ALPHA || !inTable) tte.bestMove = currentBestMove;
    tt.store(hash, tte);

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
        TTEntry tte;
        // Only exact entries hold a real best move, the others are just cutoffs
        if (!tt.find(state.hash, tte) || tte.flag != HASH_EXACT) break;
        line.push_back(tte.bestMove);
        makeMove(state, tte.bestMove);
    }
    return line;
}

std::vector<AnalyzedMove> Worker::searchRoot(const GameState& state, int depth, int exactMoves, const std::vector<AnalyzedMove>& previous) {
    std::vector<std::pair<Move, int>> scoredMoves;
    for (const auto& m : MoveGen::generateMoves(state)) {
        int score = scoreMove(m, NO_MOVE, 0);
        for (size_t i = 0; i < previous.size(); i++) {
            if (previous[i].move.from == m.from && previous[i].move.to == m.to) {
                score += 1000000 - (i * 1000); 
                break;
            }
        }
        scoredMoves.push_back({m, score});
    }
    // stable sort ensures to not scramble ties
    std::stable_sort(scoredMoves.begin(), scoredMoves.end(), [](const auto& a, const auto& b) { return a.second > b.second; });

    std::vector<AnalyzedMove> analyzed;
    std::vector<int> bestScores; // the best exactMoves scores at this depth, highest first

    const bool canPutOff = workers.size() > 1 && depth > BusyPositions::MIN_DEPTH;
    const size_t moveCount = scoredMoves.size(); // moves that are put off are added again after these
    for (size_t i = 0; i < scoredMoves.size(); i++) {
        if (stopped()) return {};
        const auto scoredMove = scoredMoves[i];
        
        GameState nextState = state;
        if (makeMove(nextState, scoredMove.first)) {
            if (canPutOff && i < moveCount && !analyzed.empty() && busy.contains(nextState.hash)) {
                scoredMoves.push_back(scoredMove);
                continue;
            }
            const BusyMark mark(nextState.hash, canPutOff);
            madeMoves[2] = {pieceIndex(scoredMove.first.piece), scoredMove.first.to};

            // The best score rarely changes much from one depth to the next. Searching for it in a narrow
            // window is faster, even though the window has to be widened now and then
            if (i == 0 && exactMoves == 1 && depth >= 5 && !previous.empty() && std::abs(previous[0].score) < MATE_BOUND) {
                const int expected = previous[0].score;
                int below = 20, above = 20, score;
                while (true) {
                    const int low = std::max(expected - below, -INFINITY_SCORE), high = std::min(expected + above, INFINITY_SCORE);
                    score = -search(nextState, depth - 1, -high, -low);
                    if (stopped()) return {};
                    if (score <= low && low > -INFINITY_SCORE) below = below > 300 ? 2 * INFINITY_SCORE : below * 3;
                    else if (score >= high && high < INFINITY_SCORE) above = above > 300 ? 2 * INFINITY_SCORE : above * 3;
                    else break;
                }
                bestScores.push_back(score);
                analyzed.push_back({scoredMove.first, score, toAlgebraic(scoredMove.first, scoredMove.first.piece)});
                continue;
            }

            // A move that can't get into the top exactMoves only has to be proven worse than them.
            // Until that many moves have a score, every move gets a full window.
            bool topIsFull = static_cast<int>(bestScores.size()) == exactMoves;
            int scoreToBeat = topIsFull ? bestScores.back() : -INFINITY_SCORE;
            int score = scoreToBeat + 1;
            if (topIsFull) score = -search(nextState, depth - 1, -scoreToBeat - 1, -scoreToBeat);
            if (stopped()) return {};
            if (score > scoreToBeat) score = -search(nextState, depth - 1, -INFINITY_SCORE, -scoreToBeat);

            if (stopped()) return {};
            if (score > scoreToBeat) {
                if (topIsFull) bestScores.pop_back();
                bestScores.insert(std::upper_bound(bestScores.begin(), bestScores.end(), score, std::greater<int>()), score);
            }
            analyzed.push_back({scoredMove.first, score, toAlgebraic(scoredMove.first, scoredMove.first.piece)});
        }
    }

    // Stable, so an exact score stays ahead of an equal upper limit found after it
    std::stable_sort(analyzed.begin(), analyzed.end(), [](const AnalyzedMove& a, const AnalyzedMove& b) {
        return a.score > b.score;
    });
    return analyzed;
}

static uint64_t totalNodes() {
    uint64_t total = 0;
    for (const auto& worker : workers) total += worker->nodes.load(std::memory_order_relaxed);
    return total;
}

std::vector<AnalyzedMove> getTopMoves(GameState state, int targetDepth, int exactMoves) {
    exactMoves = std::max(1, exactMoves);
    auto startTime = std::chrono::high_resolution_clock::now(); 

    if (workers.empty()) setThreads(1);
    for (auto& worker : workers) worker->startSearch();

    // Shared by the threads, so only touched while holding the lock
    std::mutex lock;
    std::vector<AnalyzedMove> best; // from the deepest search that's done
    int bestDepth = 0;
    bool finished = checkGameOver(state) != 0;

    // A thread finished a depth first: this is the new result
    auto publish = [&](std::vector<AnalyzedMove>&& result, int depth) {
        bool bestMoveChanged = !best.empty() && moveToStr(best[0].move) != moveToStr(result[0].move);
        best = std::move(result);
        bestDepth = depth;
        const int score = best[0].score; 
        
        std::string pvLine = "";
        for (size_t i = 0; i < best.size() && i < 3 && static_cast<int>(i) < exactMoves; i++)
            best[i].line = getLine(state, best[i].move, depth);
        for (const auto& m : best[0].line) pvLine += moveToStr(m) + " ";

        auto currentTime = std::chrono::high_resolution_clock::now();
        int timeMs = std::chrono::duration_cast<std::chrono::milliseconds>(currentTime - startTime).count();
        if (timeMs == 0) timeMs = 1; 
        const uint64_t nodes = totalNodes();
        
        std::cout << "info depth " << depth << " score cp " << score << " time " << timeMs 
                  << " nodes " << nodes << " nps " << nodes * 1000 / timeMs << " hashfull " << tt.usedPerMille()
                  << " pv " << pvLine << std::endl;

        finished = depth >= targetDepth;
        if (softTimeLimitMs > 0) {
            // Nothing left to think about: a forced move or a mate already found
            if (best.size() == 1 || score > MATE_BOUND) finished = true;
            // A new favourite move means the position is tricky, so allow extra time
            if (timeMs >= (bestMoveChanged ? softTimeLimitMs * 2 : softTimeLimitMs)) finished = true;
        }
        // Whoever is still on this depth or a lower one can move on
        for (auto& worker : workers)
            if (finished || worker->depth <= depth) worker->giveUp = true;
    };

    auto work = [&](Worker& worker) {
        std::unique_lock<std::mutex> holding(lock);
        while (!finished && !stopSearch) {
            // Take the next depth that isn't done, or the one after it if half the threads are already on it
            int onNext = 0;
            for (const auto& other : workers) onNext += other->depth == bestDepth + 1;
            const bool crowded = onNext > 0 && onNext * 2 >= static_cast<int>(workers.size());
            const int depth = std::min(bestDepth + (crowded ? 2 : 1), targetDepth);
            worker.depth = depth;
            worker.giveUp = false;
            const auto previous = best;

            holding.unlock();
            auto result = worker.searchRoot(state, depth, exactMoves, previous);
            holding.lock();

            worker.depth = 0;
            if (!result.empty() && depth > bestDepth && !finished) publish(std::move(result), depth);
        }
    };
    std::vector<std::thread> helpers;
    for (size_t i = 1; i < workers.size(); i++) helpers.emplace_back(work, std::ref(*workers[i]));
    work(*workers[0]);
    for (auto& helper : helpers) helper.join();

    searchNodes = totalNodes();
    searchDepth = bestDepth;
    return best;
}
