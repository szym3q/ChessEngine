#pragma once
#include "types.h"

struct Move {
    Square from;
    Square to;

    char piece;
    char captured;
    char promotion;
};

// A list of moves without memory allocation. No chess position has more than 218 legal moves
class MoveList {
public:
    void push_back(const Move& move) { moves[count++] = move; }
    int size() const { return count; }
    const Move* begin() const { return moves; }
    const Move* end() const { return moves + count; }

private:
    Move moves[256];
    int count = 0;
};