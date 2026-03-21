#pragma once
#include "types.h"
#include "Move.h"
#include <string>

const char* squareToStr(Square sq);

std::string formatEval(float eval);
std::string toAlgebraic(const Move& move, char piece);
std::string moveToStr(const Move& move);