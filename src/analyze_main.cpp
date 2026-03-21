#include "GameState.h"
#include "MoveGen.h"
#include "Game.h"
#include "Magics.h"
#include "Search.h"
#include <iostream>
#include <chrono>
#include <iomanip>

// Recursive Perft function (pure node counting, no evaluation!)
uint64_t perft(GameState& state, int depth) {
    if (depth == 0) return 1ULL;

    MoveGen moveGen;
    auto moves = moveGen.generateMoves(state);
    uint64_t nodes = 0;

    for (const auto& move : moves) {
        GameState nextState = state;
        // makeMove must return true ONLY if the move is strictly legal (doesn't leave King in check)
        if (makeMove(nextState, move)) { 
            nodes += perft(nextState, depth - 1);
        }
    }
    return nodes;
}

// Perft Divide function
void perftDivide(GameState& state, int depth) {
    std::cout << "\n=== Perft Divide Depth " << depth << " ===\n";
    auto start = std::chrono::high_resolution_clock::now();

    MoveGen moveGen;
    auto moves = moveGen.generateMoves(state);
    uint64_t totalNodes = 0;
    int legalMoves = 0;

    for (const auto& move : moves) {
        GameState nextState = state;
        if (makeMove(nextState, move)) {
            uint64_t nodes = perft(nextState, depth - 1);
            
            // Format move to UCI string (e.g., "e2e4")
            std::string moveStr = "";
            moveStr += ('a' + (move.from % 8));
            moveStr += ('1' + (move.from / 8));
            moveStr += ('a' + (move.to % 8));
            moveStr += ('1' + (move.to / 8));
            if (move.promotion != '.') moveStr += std::tolower(move.promotion);

            std::cout << moveStr << ": " << nodes << "\n";
            
            totalNodes += nodes;
            legalMoves++;
        }
    }

    auto end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = end - start;

    std::cout << "\nTotal Nodes: " << totalNodes << "\n";
    std::cout << "Legal Moves: " << legalMoves << "\n";
    std::cout << "Time Taken:  " << elapsed.count() << " seconds\n";
    if (elapsed.count() > 0) {
        std::cout << "Speed:       " << std::fixed << std::setprecision(2) 
                  << (totalNodes / elapsed.count() / 1000000.0) << " Mnps\n";
    }
    std::cout << "===========================\n";
}

int main() {
    // Boot up the hash keys and Magic Bitboards
    initZobrist(); 
    initMagics();

    GameState state;
    // Load the standard starting position
    state.loadFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    
    std::cout << "Starting Board:\n";
    state.board.printBoard();

    // Run the Gauntlet: Depths 1 through 5
    for (int d = 1; d <= 5; d++) {
        perftDivide(state, d);
    }

    return 0;
}