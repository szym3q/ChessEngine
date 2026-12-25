#include "uci.h"
#include "utils.h"
#include "MoveGen.h"
#include "Game.h"
#include "Evaluation.h"
#include "Search.h"
#include "Thinking.h"
#include "Magics.h"
#include <algorithm>
#include <iostream>
#include <sstream>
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

// Remembers a position for repetition detection. A capture or pawn move can't be undone, so
// nothing before it can ever repeat and the list starts over.
static void recordPosition(const GameState& state) {
    if (state.halfmoveClock == 0) gamePly = 0;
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
              << checkGameOver(state) << " " << repetitions << " " << state.halfmoveClock;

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
            std::cout << "option name Threads type spin default 1 min 1 max " << MAX_THREADS << std::endl;
            std::cout << "option name Hash type spin default " << DEFAULT_HASH_MB << " min 1 max " << MAX_HASH_MB << std::endl;
            std::cout << "uciok" << std::endl;
        } 
        else if (command == "isready") {
            std::cout << "readyok" << std::endl;
        } 
        else if (command == "setoption") {
            // setoption name MultiPV value 3, setoption name Threads value 4
            std::string word, name;
            int value = 0;
            ss >> word >> name >> word;
            ss >> value;
            if (name == "MultiPV") multiPV = std::clamp(value, 1, 256);
            if (name == "Threads") setThreads(value);
            if (name == "Hash") setHash(value);
        }
        else if (command == "ucinewgame") {
            clearTT(); 
        }
        else if (command == "position") {
            parsePosition(line, state);
        } 
        else if (command == "go") {
            SearchLimits limits;
            int wtime = -1, btime = -1, winc = 0, binc = 0, movetime = 0;
            int movestogo = 0; 
            
            std::string token;
            while (ss >> token) {
                if (token == "wtime") ss >> wtime;
                else if (token == "btime") ss >> btime;
                else if (token == "winc") ss >> winc;
                else if (token == "binc") ss >> binc;
                else if (token == "movetime") ss >> movetime;
                else if (token == "depth") ss >> limits.depth; 
                else if (token == "movestogo") ss >> movestogo; 
            }

            if (movetime > 0) {
                limits.hardMs = movetime > 50 ? movetime - 50 : movetime;
            } else if (wtime >= 0 || btime >= 0) {
                const int depth = limits.depth;
                limits = state.sideToMove == WHITE ? planClock(wtime, winc, movestogo) : planClock(btime, binc, movestogo);
                limits.depth = depth;
            }

            stopSearch = false;
            auto searchStart = std::chrono::steady_clock::now();
            auto topMoves = think(state, limits, multiPV);
            auto searchMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - searchStart).count();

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