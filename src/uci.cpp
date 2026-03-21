#include "uci.h"
#include "utils.h"
#include "MoveGen.h"
#include "Game.h"
#include "Evaluation.h"
#include "Search.h"
#include "Magics.h"
#include <iostream>
#include <sstream>
#include <thread>
#include <chrono>


// Helper to find our internal Move struct from a string like "e2e4"
Move parseMove(const std::string& moveStr, const GameState& state) {
    MoveGen moveGen;
    auto moves = moveGen.generateMoves(state);
    for (const auto& m : moves) {
        if (moveToStr(m) == moveStr) {
            return m; 
        }
    }
    return Move{static_cast<Square>(-1), static_cast<Square>(-1), '.', '.', '.'}; 
}

// Parses "position startpos moves e2e4" OR "position fen ... moves ..."
void parsePosition(const std::string& command, GameState& state) {
    std::istringstream ss(command);
    std::string token;
    ss >> token; // Skip "position"
    ss >> token; // "startpos" or "fen"

    // --- NEW: Reset the True Game History ---
    gamePly = 0;

    if (token == "startpos") {
        state.loadFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        gameHistory[gamePly++] = generateHash(state); // Save the starting position
        ss >> token; // might be "moves"
    } else if (token == "fen") {
        std::string fen = "";
        while (ss >> token && token != "moves") {
            fen += token + " ";
        }
        state.loadFEN(fen);
        gameHistory[gamePly++] = generateHash(state); // Save the starting position
    }

    // Apply any moves played on top of the position
    if (token == "moves") {
        while (ss >> token) {
            Move m = parseMove(token, state);
            if (m.from != static_cast<Square>(-1)) {
                makeMove(state, m);
                
                // --- NEW: Save the board hash after every single move! ---
                // This builds a perfect memory of the entire match up to this exact moment.
                gameHistory[gamePly++] = generateHash(state); 
            }
        }
    }
}
void uciLoop() {
    // 1. Boot the Engine (Calculates Magic numbers and hashes!)
    initZobrist();
    initMagics();
    clearTT();

    GameState state;
    state.loadFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    
    std::string line;

    // Listen for commands from the GUI
    while (std::getline(std::cin, line)) {
        std::istringstream ss(line);
        std::string command;
        ss >> command;

        if (command == "uci") {
            std::cout << "id name My C++ Engine" << std::endl;
            std::cout << "id author You" << std::endl;
            std::cout << "uciok" << std::endl;
        } 
        else if (command == "isready") {
            std::cout << "readyok" << std::endl;
        } 
        else if (command == "ucinewgame") {
            clearTT(); 
        }
        else if (command == "position") {
            parsePosition(line, state);
        } 
        else if (command == "go") {
            int depth = 64; 
            int wtime = 0, btime = 0, winc = 0, binc = 0, movetime = 0;
            int movestogo = 40; 
            
            std::string token;
            while (ss >> token) {
                if (token == "wtime") ss >> wtime;
                else if (token == "btime") ss >> btime;
                else if (token == "winc") ss >> winc;
                else if (token == "binc") ss >> binc;
                else if (token == "movetime") ss >> movetime;
                else if (token == "depth") ss >> depth; 
                else if (token == "movestogo") ss >> movestogo; 
            }

            int allocatedTimeMs = -1;
            if (movetime > 0) {
                allocatedTimeMs = movetime;
            } else {
                int myTime = (state.sideToMove == WHITE) ? wtime : btime;
                int myInc = (state.sideToMove == WHITE) ? winc : binc;
                if (myTime > 0) {
                    if (movestogo == 0) movestogo = 40; 
                    
                    allocatedTimeMs = (myTime / movestogo) + (myInc / 2);
                    
                    // Failsafes to prevent flagging
                    if (allocatedTimeMs > myTime) allocatedTimeMs = myTime - 500; 
                    if (allocatedTimeMs < 50) allocatedTimeMs = 50; 
                }
            }

            stopSearch = false;
            std::thread timerThread;
            
            if (allocatedTimeMs > 0) {
                if (allocatedTimeMs > 50) allocatedTimeMs -= 50; 
                
                timerThread = std::thread([allocatedTimeMs]() {
                    auto startTime = std::chrono::steady_clock::now();
                    while (!stopSearch) {
                        auto now = std::chrono::steady_clock::now();
                        int elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
                        if (elapsed >= allocatedTimeMs) {
                            stopSearch = true; 
                            break;
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                });
            }

            auto topMoves = getTopMoves(state, depth);
            
            stopSearch = true; 
            if (timerThread.joinable()) timerThread.join();

            if (!topMoves.empty()) std::cout << "bestmove " << moveToStr(topMoves[0].move) << std::endl;
            else std::cout << "bestmove 0000" << std::endl; 
        } 
        else if (command == "quit") {
            break;
        }
    }
}