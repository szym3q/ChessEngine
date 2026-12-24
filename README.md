# Chess Engin

A high-performance, UCI-compliant chess engine written entirely in C++ from scratch. 

Currently estimated at **~2000 Elo**, this engine is capable of going toe-to-toe with National Master-level opponents. It uses a highly optimized bitboard architecture, advanced search heuristics, and a dynamic evaluation function to calculate millions of positions per second.

## Features

### Board Representation & Move Generation
* **Bitboards:** The board is represented using 64-bit integers for blazing-fast bitwise operations.
* **Magic Bitboards:** Pre-calculated hash tables for instant sliding piece (Rook/Bishop/Queen) attack lookups.
* **Zobrist Hashing:** Fast, incremental hashing to uniquely identify any board position.
* **Pseudo-Legal Move Generation:** Highly optimized move generation mapped to the UCI protocol.

### Search Algorithm
* **Alpha-Beta Pruning:** The core search algorithm, heavily optimized to shrink the search tree.
* **Iterative Deepening:** Searches progressively deeper, ensuring the engine always has a best move ready when time runs out.
* **Transposition Table (TT):** A massive memory hash table that stores previously evaluated positions, preventing duplicate calculations.
* **Quiescence Search (QS):** Resolves explosive tactical positions (captures and promotions) at the end of the main search to prevent the Horizon Effect.
* **Late Move Reductions (LMR):** Aggressively reduces the search depth for moves deemed unlikely to be good, saving time for critical lines.
* **Check Extensions:** Dynamically extends the search depth when the King is in check to find forced mates and complex evasions.
* **Strict Draw Detection:** Accurately tracks the true game history to detect and force (or avoid) 3-fold repetitions.

### Move Ordering Heuristics
* **Hash Moves:** Instantly searches the best move found in previous iterations from the TT.
* **MVV-LVA (Most Valuable Victim - Least Valuable Attacker):** Orders captures efficiently (e.g., Pawn takes Queen is searched first).
* **Killer Move Heuristic:** Remembers quiet moves that caused beta-cutoffs and searches them early.
* **History Heuristic:** Dynamically tracks the historical success of quiet moves across the entire search tree.

### Static Evaluation
* **Tapered Evaluation:** A seamless, linear interpolation between the Middlegame and Endgame phases. Pawns are pushed to promote, and the King becomes an active fighting piece as the board empties.
* **Piece-Square Tables (PSTs):** Encourages active piece placement and center control.
* **Pawn Structure Evaluation:** Penalizes doubled and isolated pawns.
* **King Safety:** Creates a dynamic "King Ring" to heavily penalize the engine if enemy pieces swarm its King in the middlegame.
* **Mobility Scoring:** Calculates safe squares for Knights and sliding pieces, ensuring minor pieces fight for active outposts.

## Building the Engine

This project uses CMake for building. 

**Prerequisites:**
* C++17 compiler (GCC, Clang, or MSVC)
* CMake (3.10 or higher)

**Build Instructions (Linux/macOS):**
```bash
mkdir build
cd build
cmake ..
make -j


./ChessGUI - play against this engine in a desktop window (start it from the build folder)
./ChessEngine - engine with UCI communication
```

The engine uses one thread by default. In a UCI chess program, set the `Threads` option to let it search on more cores.

## The Desktop Window

The first screen has everything you can choose:
* **Computer:** five levels from Beginner to Full power, the same as in the browser.
* **Clock:** no clock, a preset like 3 + 2 (minutes per player + seconds added per move), or your own times. Your clock starts after your first move. With a clock you can't take moves back.
* **Thinking time** and **CPU threads:** how much the computer may use on Full power and on the analysis board. On Full power with a clock, it plans its time from the clock instead.
* **Paste position:** analyses a position (FEN) from the clipboard.

Level, thinking time and threads can also be changed during a game. Games end by checkmate, stalemate, repeating a position three times, the 50-move rule, too few pieces to checkmate, or time.

Keys: Left/Right take moves back and forward, Up/Down change the level (thinking time on the analysis board), Space pauses the computer so you can move for both sides, F flips the board, Esc goes to the menu.

## Playing in the Browser

Anyone on the same Wi-Fi can play against the engine from a phone or computer. The server needs only Python 3 and the built engine:

```bash
cmake --build build --target ChessEngine
python3 web/server.py
```

It prints the address to open on other devices. Several people can play at once, each in their own game. On "Full power" you can play with a clock (minutes per player plus seconds per move), and the engine plans its thinking time from what it has left. That level searches on most of the computer's cores, shared between the games thinking at that moment. The server has no login, so run it only on a network you trust.
