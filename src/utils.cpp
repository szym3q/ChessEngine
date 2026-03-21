#include "utils.h"
#include <cctype>
#include <sstream>
#include <iomanip>

static const char* squareToString[64] = {
    "A1","B1","C1","D1","E1","F1","G1","H1",
    "A2","B2","C2","D2","E2","F2","G2","H2",
    "A3","B3","C3","D3","E3","F3","G3","H3",
    "A4","B4","C4","D4","E4","F4","G4","H4",
    "A5","B5","C5","D5","E5","F5","G5","H5",
    "A6","B6","C6","D6","E6","F6","G6","H6",
    "A7","B7","C7","D7","E7","F7","G7","H7",
    "A8","B8","C8","D8","E8","F8","G8","H8"
};

const char* squareToStr(Square sq) {
    return squareToString[sq];
}

std::string formatEval(float eval) {
    std::stringstream stream;
    stream << std::fixed << std::setprecision(2) << eval;
    return stream.str();
}

std::string toAlgebraic(const Move& move, char piece) {
    if (move.captured == 'c') {
        if (move.to == G1 || move.to == G8) return "O-O";
        if (move.to == C1 || move.to == C8) return "O-O-O";
    }
    std::string s = "";
    char p = std::toupper(piece);
    if (p != 'P') s += p; 
    if (move.captured != '.' && move.captured != 'e') {
        if (p == 'P') s += (char)('a' + (move.from % 8)); 
        s += "x";
    } else if (move.captured == 'e') {
        s += (char)('a' + (move.from % 8));
        s += "x";
    }
    s += (char)('a' + (move.to % 8));
    s += (char)('1' + (move.to / 8));
    if (move.promotion != '.') {
        s += "=";
        s += std::toupper(move.promotion);
    }
    return s;
}


std::string moveToStr(const Move& move) {
    if (move.from == static_cast<Square>(-1)) return "0000"; // Null move fallback
    
    std::string s = "";
    s += ('a' + (move.from % 8));
    s += ('1' + (move.from / 8));
    s += ('a' + (move.to % 8));
    s += ('1' + (move.to / 8));
    if (move.promotion != '.') s += std::tolower(move.promotion);
    return s;
}