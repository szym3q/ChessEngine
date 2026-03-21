#include "uci.h"

int main() {
    uciLoop(); 
    return 0;
}

// #include "Board.h"
// #include "MoveGen.h"
// #include "GameState.h"
// #include "utils.h"
// #include <iostream>
// #include <chrono>
// #include "Game.h"


// // Perft: Performance Test / Node Counter
// uint64_t perft(GameState state, int depth) {
//     if (depth == 0) return 1ULL;

//     uint64_t nodes = 0;
//     MoveGen moveGen;
//     auto moves = moveGen.generateMoves(state);

//     for (const auto& move : moves) {
//         GameState nextState = state; // Create a copy of the board state
        
//         // Only count the move if it doesn't leave the king in check
//         if (makeMove(nextState, move)) {
//             nodes += perft(nextState, depth - 1);
//         }
//     }
    
//     return nodes;
// }

// int main() {
//     GameState state = GameState();
    
//     std::cout << "Starting Board:\n";
//     state.board.printBoard();
    
//     int depth = 5; // Start with depth 4 or 5. Depth 6 might take a few seconds!
//     std::cout << "\nRunning Perft at depth " << depth << "...\n";
    
//     auto start = std::chrono::high_resolution_clock::now();
//     uint64_t nodes = perft(state, depth);
//     auto end = std::chrono::high_resolution_clock::now();
    
//     std::chrono::duration<double> elapsed = end - start;
    
//     std::cout << "Nodes searched: " << nodes << "\n";
//     std::cout << "Time taken:     " << elapsed.count() << " seconds\n";
//     std::cout << "Speed:          " << (nodes / elapsed.count() / 1000000.0) << " Million nodes/sec\n";
    
//     // Known Perft values for the starting position:
//     // Depth 1: 20
//     // Depth 2: 400
//     // Depth 3: 8902
//     // Depth 4: 197281
//     // Depth 5: 4865609
//     // Depth 6: 119060324
// }