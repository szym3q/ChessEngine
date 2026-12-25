# Chess Engine

A high-performance, UCI-compliant chess engine written entirely in C++ from scratch. 

It plays at roughly **2600 Elo** on Stockfish's scale, measured in fast games (2 to 5 seconds per player, one thread) against Stockfish limited to that strength. Ratings of human players use a different scale. The engine uses a highly optimized bitboard architecture, advanced search heuristics, and a dynamic evaluation function to calculate millions of positions per second.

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
* **Check Extensions:** Looks one level deeper after a check that doesn't just give material away, to find forced mates and complex evasions.
* **Pruning Near the End of a Line:** Skips quiet moves that come late or can't catch up anymore, and moves that lose too much material.
* **Aspiration Windows:** Starts each depth expecting a score close to the last one, and widens the window only if that's wrong.
* **Strict Draw Detection:** Accurately tracks the true game history to detect and force (or avoid) 3-fold repetitions.

### Move Ordering Heuristics
* **Hash Moves:** Instantly searches the best move found in previous iterations from the TT.
* **MVV-LVA (Most Valuable Victim - Least Valuable Attacker):** Orders captures efficiently (e.g., Pawn takes Queen is searched first).
* **Killer Move Heuristic:** Remembers quiet moves that caused beta-cutoffs and searches them early.
* **History Heuristic:** Tracks which quiet moves worked and which didn't, by themselves and as a reply to the moves before.
* **Losing Captures Last:** Captures that lose material (by static exchange evaluation) come after the quiet moves.

### Static Evaluation
* **Tapered Evaluation:** A seamless, linear interpolation between the Middlegame and Endgame phases. Pawns are pushed to promote, and the King becomes an active fighting piece as the board empties.
* **Piece-Square Tables (PSTs):** Encourages active piece placement and center control.
* **Pawn Structure Evaluation:** Penalizes doubled and isolated pawns.
* **Passed Pawns:** Rewards them by how far they are, whether something blocks them and how close both kings stand.
* **King Safety:** Counts attacks on the squares around the King, safe checks, the pawns in front of it and enemy pawns coming at it.
* **Threats:** Rewards attacking pieces that are worth more or aren't defended.
* **Mobility Scoring:** Calculates safe squares for Knights and sliding pieces, ensuring minor pieces fight for active outposts.
* **Tuned on Its Own Games:** `tools/selfplay` lets the engine play itself, and `tools/tune` finds the values that best predict the results of millions of those positions.

## Building the Engine

This project uses CMake for building. 

**Prerequisites:**
* C++20 compiler (GCC, Clang, or MSVC)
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

The engine uses one thread by default. In a UCI chess program, set the `Threads` option to let it search on more cores, and `Hash` to give its table of searched positions more memory (in MB, 32 by default). Sizes are rounded down to a power of two.

## The Desktop Window

The first screen has everything you can choose:
* **Computer:** five levels from Beginner to Full power, the same as in the browser. Next to it stands roughly how strong it plays with your settings, on the scale of Stockfish limited to a rating. Against people that can be quite different.
* **Clock:** no clock, a preset like 3 + 2 (minutes per player + seconds added per move), or your own times. Your clock starts after your first move. With a clock you can't take moves back.
* **Thinking time** and **CPU threads:** how much the computer may use on Full power and on the analysis board. On Full power with a clock, it plans its time from the clock instead.
* **Memory:** how much it may use to remember positions it has already searched. More helps when it thinks for long.
* **Paste position:** analyses a position (FEN) from the clipboard.

The analysis board shows the four best moves, each with its score and the moves the engine expects after it. Scores are in pawns, with a plus when White is better; `+M3` means White mates in 3.

Level, thinking time and threads can also be changed during a game. Games end by checkmate, stalemate, repeating a position three times, the 50-move rule, too few pieces to checkmate, or time.

Keys: Left/Right take moves back and forward, Up/Down change the level (thinking time on the analysis board), Space pauses the computer so you can move for both sides, F flips the board, Esc goes to the menu.

## Playing in the Browser

Anyone on the same Wi-Fi can play against the engine from a phone or computer. The server needs only Python 3 and the built engine:

```bash
cmake --build build --target ChessEngine
python3 web/server.py
```

It prints the address to open on other devices. Several people can play at once, each in their own game. On "Full power" you can play with a clock (minutes per player plus seconds per move), and the engine plans its thinking time from what it has left. That level searches on most of the computer's cores, shared between the games thinking at that moment. The server has no login, so run it only on a network you trust.
