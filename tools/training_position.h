#pragma once
#include "Board.h"
#include <cstdint>

// One line of training data: tools/selfplay writes them, tools/tune reads them
struct TrainingPosition {
    Board board;
    uint32_t game;     // positions from the same game share a number
    int16_t score;     // what the search said, for White
    int8_t result;     // who won: 1 White, 0 draw, -1 Black
    uint8_t blackToMove;
};
