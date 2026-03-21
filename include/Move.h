#pragma once
#include "types.h"

struct Move {
    Square from;
    Square to;

    int piece;
    int captured;
    int promotion;
};