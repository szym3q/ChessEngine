# Handoff: make the engine stronger

For a new Claude Code session, or for you. Written 23 December 2026.

## Goal

Make this C++ chess engine play stronger, one tested change at a time, without breaking the web app or the desktop window. Do the steps in order. Steps 1 and 2 are the big ones; stopping after them is fine.

## Read first

- `docs/chess-engine-guide.pdf`: how everything works. Sections 7 (search), 18 (what each technique is worth) and 19 (known problems) matter most.
- `src/Search.cpp` and `src/Evaluation.cpp`. Line numbers below are from the code at the time of writing.

## Before changing anything

1. Start from branch `feature/web-app`, not `main`: the web app, clock management, `docs/` and `tools/` are only there until it's merged. Make a new branch from it for this work.
2. Build, and keep the starting engine to compare against (`build/` is ignored by git):

   ```bash
   cmake -B build && cmake --build build -j4 && cp build/ChessEngine build/baseline
   ```
3. Run the three checks below, so you know they pass before your changes.

## Checks

| Check | Command | When |
|---|---|---|
| Move generation | build command is at the top of `tools/perft_check.cpp`, then `build/perft_check` | after touching moves, board, magics or `makeMove` |
| Same search, faster? | `python3 tools/bench.py build/ChessEngine` | after a pure speed-up: move, score and nodes must be identical |
| Stronger? | `python3 tools/match.py build/ChessEngine build/baseline` | after any change to search or evaluation |

A default match takes about a minute and gives around 40 games. That's enough to see a big gain, not a small one: use `--seconds 600` or more for small ones, and a different `--seed` for new openings. Keep `--games-at-once` at 4 or lower. With 8, this laptop was overloaded and engines lost on time for no real reason.

Baseline from `bench.py`:

```
opening   depth  8  f1b5      20 cp     3,119,819 nodes    1930 ms
tactical  depth  6  e2a6      80 cp     5,227,195 nodes    3447 ms
endgame   depth 10  b4f4      25 cp     1,818,553 nodes     926 ms
```

After an improvement is accepted, copy that build to a new file (for example `build/after-step1`) and compare the next step with it.

## Step 1: turn the piece-square tables the right way up

**Problem (confirmed).** All tables except the middlegame king table are written with rank 8 first but read as if rank 1 came first. A lone white pawn scores 160 on a2, 110 on a4 and 90 on a7.

**Fix**, in `evaluatePieces`, `src/Evaluation.cpp:131`:

```cpp
bool isKing = (pieceValue == 20000);
int tableSq = (isWhite == isKing) ? sq : (sq ^ 56);
```

This is the version that was tested. It leaves one small flaw: the king *endgame* table is also written rank 8 first, so it stays upside down, but it's nearly symmetrical and matters little. Cleaner: write the king middlegame table with rank 8 first and use `isWhite ? (sq ^ 56) : sq` for every piece, which fixes both.

**Tested in a copy:** 31 wins, 11 draws, 4 losses against the current engine.

**Done when:** a white pawn's score rises towards a7, a position and its color-flipped mirror evaluate the same for the side to move, and a match confirms the gain.

## Step 2: share the best score between root moves

**Problem (confirmed).** `getTopMoves` (`src/Search.cpp:363`) searches every root move with a full window, so most of the work is wasted.

**Tested in a copy:** passing `-best` as beta, where `best` is the highest score so far at this depth, gave the same move and score with 4 to 10 times fewer nodes. Match: 25 wins, 19 draws, 4 losses. **Steps 1 and 2 together: 35 wins, 2 draws, 1 loss**, and 35–4–1 in a second match with other openings.

**The catch.** Scores of other moves become upper limits instead of exact values. These need exact ones:

- the web app's beginner, easy and medium levels, which pick randomly from **all** `info string ranked` scores (`choose` in `web/server.py`)
- the web app's best lines: top 3, at every level
- the desktop window's analysis: top 4

**Suggested design (not tested).** Set how many moves need exact scores, N, and use the N-th best score so far as the limit; until N moves are scored, keep the full window. N = 1 for normal play, 3 or 4 for lines, all moves for the easier levels. UCI already has an option for this, `MultiPV`; `setoption` isn't handled in `uci.cpp` yet. Measure N = 3 separately, because the results above are for N = 1.

**Done when:** `bench.py` shows the same moves and scores as after step 1, with far fewer nodes, every web level still works, the shown lines have correct scores, and a match confirms the gain.

## Step 3: smaller improvements

One at a time, each checked on its own. These come from reading the code and haven't been tested.

| Change | Where | Note |
|---|---|---|
| Update the hash inside `makeMove` instead of rebuilding it | `generateHash`, `Search.cpp:44` | Pure speed-up. While testing, compare with `generateHash` after every move, including castling, en passant and promotion |
| No null move with only king and pawns, or twice in a row | `Search.cpp:217` | Avoids zugzwang mistakes in endgames |
| Index killers by distance from the root | `Search.cpp:269` | They're indexed by remaining depth now and hardly help |
| Halve the history table before each search | `Search.cpp:273` | It only grows now |
| Repeat reduced searches at full depth when they reach beta too | `Search.cpp:250` | May help or hurt; let the match decide |
| Bounds check for `gameHistory` and `searchStack` (1024) | `Search.cpp`, `uci.cpp` | Safety in very long games |

Then, for more strength: principal variation search, aspiration windows, passed-pawn bonus, rook mobility and open files.

## Step 4: desktop window

- `gameHistory` is never filled, so the engine can repeat a won game into a draw.
- The evaluation seems to have the wrong sign after the engine's own move (`src/gui_main.cpp:277`). Found by reading only: confirm it in the running window first.

## Easy to break

- Every recursive search call must be followed by `if (stopSearch) return 0;` before its score is used. Otherwise fake zeros end up in the transposition table.
- `web/server.py` reads `state`, `info time`, `info string ranked` and `info string line` from the engine. Don't change those formats without changing the server.
- Piece values exist twice: in `evaluatePieces` calls and in `getPieceValue` (`Search.cpp:93`).
- `clearTT()` also clears killers and history.

## Afterwards

- **The family presentation** uses this engine. Ask before replacing the build it runs on if the talk hasn't happened yet. A new engine changes numbers on slides 7 and 11 and in the speaker notes: https://claude.ai/artifact/DkJ56nHNt7eJHpevrS9mat
- The guide PDF describes the engine before these changes. Its measurements, line numbers and section 19 will be out of date.
- The README says C++17, CMake 3.10 and "incremental" hashing. The build uses C++20 and 3.20, and the hash isn't incremental until step 3.

## Starting prompt

> Read `docs/improve-engine.md` and `docs/chess-engine-guide.pdf`. Set up the baseline and run the checks, then do step 1. Show me the match result before moving on to step 2.
