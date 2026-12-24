#include "GameEnd.h"
#include "Search.h"

// Only a king, or a king and one knight or bishop: can't checkmate a lone king
static bool cantMate(Bitboard pawns, Bitboard knights, Bitboard bishops, Bitboard rooks, Bitboard queens) {
    return !(pawns | rooks | queens) && __builtin_popcountll(knights | bishops) <= 1;
}

GameEnd findGameEnd(const std::vector<GameState>& positions) {
    const GameState& state = positions.back();
    switch (checkGameOver(state)) {
        case 1: return GameEnd::WhiteMates;
        case 2: return GameEnd::BlackMates;
        case 3: return GameEnd::Stalemate;
    }
    int repetitions = 0;
    for (const auto& p : positions) repetitions += p.hash == state.hash;
    if (repetitions >= 3) return GameEnd::Repetition;
    if (state.halfmoveClock >= 100) return GameEnd::FiftyMoves;

    const Board& b = state.board;
    if (cantMate(b.whitePawns | b.blackPawns, b.whiteKnights | b.blackKnights, b.whiteBishops | b.blackBishops,
                 b.whiteRooks | b.blackRooks, b.whiteQueens | b.blackQueens)) return GameEnd::Material;
    return GameEnd::None;
}

GameEnd outOfTime(const Board& b, Side loser) {
    // Same rule as the web app: with a single knight or bishop the other side can't win anymore
    const bool draw = loser == WHITE ? cantMate(b.blackPawns, b.blackKnights, b.blackBishops, b.blackRooks, b.blackQueens)
                                     : cantMate(b.whitePawns, b.whiteKnights, b.whiteBishops, b.whiteRooks, b.whiteQueens);
    if (draw) return GameEnd::TimeButNoMate;
    return loser == WHITE ? GameEnd::BlackWinsOnTime : GameEnd::WhiteWinsOnTime;
}

const char* endTitle(GameEnd end) {
    switch (end) {
        case GameEnd::None: return "";
        case GameEnd::WhiteMates: case GameEnd::WhiteWinsOnTime: return "White wins";
        case GameEnd::BlackMates: case GameEnd::BlackWinsOnTime: return "Black wins";
        default: return "Draw";
    }
}

const char* endReason(GameEnd end) {
    switch (end) {
        case GameEnd::None: return "";
        case GameEnd::WhiteMates: case GameEnd::BlackMates: return "by checkmate";
        case GameEnd::WhiteWinsOnTime: case GameEnd::BlackWinsOnTime: return "on time";
        case GameEnd::Stalemate: return "by stalemate";
        case GameEnd::Repetition: return "by repeating the position three times";
        case GameEnd::FiftyMoves: return "by the 50-move rule";
        case GameEnd::Material: return "with too few pieces to checkmate";
        case GameEnd::TimeButNoMate: return "on time: the other side can't checkmate";
    }
    return "";
}
