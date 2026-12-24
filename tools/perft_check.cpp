// Checks move generation against published perft counts on five positions,
// and that makeMove's updated hash always equals one computed from scratch.
// Build: g++ -std=c++20 -O3 -march=native -Iinclude tools/perft_check.cpp $(ls src/*.cpp | grep -v -e main -e Renderer) -o build/perft_check
#include "Search.h"
#include "MoveGen.h"
#include "Game.h"
#include "Magics.h"
#include <iostream>

static uint64_t wrongHashes = 0;

static uint64_t perft(const GameState& state, int depth) {
    if (depth == 0) return 1;
    MoveGen gen;
    uint64_t nodes = 0;
    for (const auto& m : gen.generateMoves(state)) {
        GameState next = state;
        if (!makeMove(next, m)) continue;
        if (next.hash != generateHash(next)) wrongHashes++;
        nodes += perft(next, depth - 1);
    }
    return nodes;
}

int main() {
    initZobrist();
    initMagics();
    struct { const char* fen; int depth; uint64_t expected; } tests[] = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
    };
    bool ok = true;
    for (const auto& t : tests) {
        GameState s;
        s.loadFEN(t.fen);
        uint64_t n = perft(s, t.depth);
        ok &= n == t.expected;
        std::cout << (n == t.expected ? "OK   " : "BAD  ") << n << " (expected " << t.expected << ")\n";
    }
    std::cout << (wrongHashes ? "BAD  " : "OK   ") << wrongHashes << " wrong hashes\n";
    return ok && !wrongHashes ? 0 : 1;
}
