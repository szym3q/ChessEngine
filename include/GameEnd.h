#pragma once
#include "GameState.h"
#include <vector>

enum class GameEnd {
    None,
    WhiteMates, BlackMates,
    WhiteWinsOnTime, BlackWinsOnTime,
    Stalemate, Repetition, FiftyMoves, Material, // draws
    TimeButNoMate // out of time, but the other side couldn't win anymore: also a draw
};

// Has the game ended? positions: every position since the start, the current one last
GameEnd findGameEnd(const std::vector<GameState>& positions);
// The result when this side's time is up
GameEnd outOfTime(const Board& board, Side loser);

const char* endTitle(GameEnd end);  // "White wins"
const char* endReason(GameEnd end); // "by checkmate", to go after the title
