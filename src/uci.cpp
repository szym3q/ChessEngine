#include "uci.h"
#include "utils.h"
#include "MoveGen.h"
#include "Game.h"
#include "Evaluation.h"
#include "Search.h"
#include "Magics.h"
#include <algorithm>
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

// Half-moves since the last capture or pawn move (50-move rule)
static int halfmoveClock = 0;

// Remembers a position for repetition detection. A capture or pawn move can't be undone, so
// nothing before it can ever repeat and the list starts over.
static void recordPosition(const GameState& state) {
    if (halfmoveClock == 0) gamePly = 0;
    // Only without any capture or pawn move for hundreds of moves: forget the older half
    if (gamePly >= MAX_HISTORY / 2) {
        std::copy(gameHistory + MAX_HISTORY / 4, gameHistory + gamePly, gameHistory);
        gamePly -= MAX_HISTORY / 4;
    }
    gameHistory[gamePly++] = state.hash;
}

// Parses "position startpos moves e2e4" OR "position fen ... moves ..."
void parsePosition(const std::string& command, GameState& state) {
    std::istringstream ss(command);
    std::string token;
    ss >> token; // Skip "position"
    ss >> token; // "startpos" or "fen"

    // --- NEW: Reset the True Game History ---
    gamePly = 0;
    halfmoveClock = 0;

    if (token == "startpos") {
        state.loadFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
        recordPosition(state); // Save the starting position
        ss >> token; // might be "moves"
    } else if (token == "fen") {
        std::string fen = "";
        while (ss >> token && token != "moves") {
            fen += token + " ";
        }
        state.loadFEN(fen);
        recordPosition(state); // Save the starting position
    }

    // Apply any moves played on top of the position
    if (token == "moves") {
        while (ss >> token) {
            Move m = parseMove(token, state);
            if (m.from != static_cast<Square>(-1)) {
                bool isCapture = (m.captured != '.' && m.captured != 'c');
                bool isPawnMove = (m.piece == 'P' || m.piece == 'p');
                halfmoveClock = (isCapture || isPawnMove) ? 0 : halfmoveClock + 1;

                makeMove(state, m);
                
                // --- NEW: Save the board hash after every single move! ---
                // This builds a perfect memory of the entire match up to this exact moment.
                recordPosition(state);
            }
        }
    }
}

// Notation for people: adds what toAlgebraic leaves out (which of two pieces moved, check, mate)
std::string moveToNotation(const GameState& state, const Move& move) {
    char piece = state.board.getPieceAt(move.from);
    std::string s = toAlgebraic(move, piece);

    if (piece != 'P' && piece != 'p' && move.captured != 'c') {
        bool ambiguous = false, sameFile = false, sameRank = false;
        MoveGen moveGen;
        for (const auto& m : moveGen.generateMoves(state)) {
            GameState next = state;
            if (m.to != move.to || m.from == move.from || state.board.getPieceAt(m.from) != piece || !makeMove(next, m)) continue;
            ambiguous = true;
            if (fileOf(m.from) == fileOf(move.from)) sameFile = true;
            if (rankOf(m.from) == rankOf(move.from)) sameRank = true;
        }
        std::string from = "";
        if (ambiguous && (!sameFile || sameRank)) from += static_cast<char>('a' + fileOf(move.from));
        if (sameFile) from += static_cast<char>('1' + rankOf(move.from));
        s.insert(1, from);
    }

    GameState next = state;
    makeMove(next, move);
    if (isKingInCheck(next)) s += checkGameOver(next) ? "#" : "+";
    return s;
}

// Non-standard "state" command, used by the web app so the engine is the only referee.
// Prints: state <board a8..h1> <w|b> <inCheck> <result> <repetitions> <halfmoveClock> <legal moves...>
// result comes from checkGameOver: 0 = playing, 1 = white won, 2 = black won, 3 = stalemate
void printState(const GameState& state) {
    std::cout << "state ";
    for (int rank = 7; rank >= 0; rank--)
        for (int file = 0; file < 8; file++)
            std::cout << state.board.getPieceAt(static_cast<Square>(rank * 8 + file));

    int repetitions = 0;
    uint64_t hash = state.hash;
    for (int i = 0; i < gamePly; i++) if (gameHistory[i] == hash) repetitions++;

    std::cout << (state.sideToMove == WHITE ? " w " : " b ") << isKingInCheck(state) << " "
              << checkGameOver(state) << " " << repetitions << " " << halfmoveClock;

    MoveGen moveGen;
    for (const auto& m : moveGen.generateMoves(state)) {
        GameState next = state;
        if (makeMove(next, m)) std::cout << " " << moveToStr(m);
    }
    std::cout << std::endl;
}

void uciLoop() {
    // 1. Boot the Engine (Calculates Magic numbers and hashes!)
    initZobrist();
    initMagics();
    clearTT();

    GameState state;
    state.loadFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    
    int multiPV = 1; // how many moves get exact scores and a line, set with setoption
    std::string line;

    // Listen for commands from the GUI
    while (std::getline(std::cin, line)) {
        std::istringstream ss(line);
        std::string command;
        ss >> command;

        if (command == "uci") {
            std::cout << "id name My C++ Engine" << std::endl;
            std::cout << "id author You" << std::endl;
            std::cout << "option name MultiPV type spin default 1 min 1 max 256" << std::endl;
            std::cout << "uciok" << std::endl;
        } 
        else if (command == "isready") {
            std::cout << "readyok" << std::endl;
        } 
        else if (command == "setoption") {
            // setoption name MultiPV value 3
            std::string word, name;
            int value = 0;
            ss >> word >> name >> word;
            if (name == "MultiPV" && ss >> value) multiPV = std::clamp(value, 1, 256);
        }
        else if (command == "ucinewgame") {
            clearTT(); 
        }
        else if (command == "position") {
            parsePosition(line, state);
        } 
        else if (command == "go") {
            int depth = 64; 
            int wtime = -1, btime = -1, winc = 0, binc = 0, movetime = 0;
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
            int softLimit = 0;
            if (movetime > 0) {
                allocatedTimeMs = movetime;
            } else {
                int myTime = (state.sideToMove == WHITE) ? wtime : btime;
                int myInc = (state.sideToMove == WHITE) ? winc : binc;
                if (wtime >= 0 || btime >= 0) {
                    // Plan for about 30 more moves, and spend most of the increment
                    if (movestogo <= 0 || movestogo > 30) movestogo = 30;
                    // Keep a reserve for delays outside the search
                    myTime = std::max(1, myTime - std::min(200, myTime / 4 + 20));
                    int target = myTime / movestogo + myInc * 3 / 4;

                    // Hard limit: cut the search off. Never risk more than a third of the clock.
                    allocatedTimeMs = std::max(5, std::min(target * 5 / 2, myTime / 3));
                    // Soft limit: the next depth takes a few times longer, so stop early
                    softLimit = std::max(1, std::min(target / 2, allocatedTimeMs));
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

            softTimeLimitMs = softLimit;
            auto searchStart = std::chrono::steady_clock::now();
            auto topMoves = getTopMoves(state, depth, multiPV);
            auto searchMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - searchStart).count();
            
            stopSearch = true; 
            if (timerThread.joinable()) timerThread.join();

            // Stopped before even depth 1 was done: finish depth 1 so there is always a move to play
            if (topMoves.empty()) {
                stopSearch = false;
                topMoves = getTopMoves(state, 1, multiPV);
            }

            // Totals for the whole search, including a last depth that was cut off
            std::cout << "info time " << searchMs << " nodes " << searchNodes << std::endl;

            // Every root move with its score, best first (lets the web app play weaker levels).
            // Only the first MultiPV scores are exact, the others are upper limits.
            std::cout << "info string ranked";
            for (const auto& m : topMoves) std::cout << " " << moveToStr(m.move) << ":" << m.score;
            std::cout << std::endl;

            // The best lines: info string line <score> <first move> <notation...>
            for (const auto& m : topMoves) {
                if (m.line.empty()) break;
                std::cout << "info string line " << m.score << " " << moveToStr(m.move);
                GameState lineState = state;
                for (const auto& step : m.line) {
                    std::cout << " " << moveToNotation(lineState, step);
                    makeMove(lineState, step);
                }
                std::cout << std::endl;
            }

            if (!topMoves.empty()) std::cout << "bestmove " << moveToStr(topMoves[0].move) << std::endl;
            else std::cout << "bestmove 0000" << std::endl; 
        } 
        else if (command == "state") {
            printState(state);
        }
        else if (command == "quit") {
            break;
        }
    }
}