#include "Magics.h"
#include <random>
#include <iostream>
#include <vector>

Bitboard rookMasks[64];
Bitboard bishopMasks[64];
Bitboard rookAttacks[64][4096];
Bitboard bishopAttacks[64][512];
uint64_t rookMagics[64];
uint64_t bishopMagics[64];
int rookShifts[64];
int bishopShifts[64];

// preprocessing: slow functions used ONLY during startup
Bitboard maskRook(Square sq) {
    Bitboard mask = 0;
    int r = sq / 8, f = sq % 8;
    for (int i = r + 1; i < 7; i++) mask |= (1ULL << (i * 8 + f));
    for (int i = r - 1; i > 0; i--) mask |= (1ULL << (i * 8 + f));
    for (int i = f + 1; i < 7; i++) mask |= (1ULL << (r * 8 + i));
    for (int i = f - 1; i > 0; i--) mask |= (1ULL << (r * 8 + i));
    return mask;
}

Bitboard maskBishop(Square sq) {
    Bitboard mask = 0;
    int r = sq / 8, f = sq % 8;
    for (int i = r + 1, j = f + 1; i < 7 && j < 7; i++, j++) mask |= (1ULL << (i * 8 + j));
    for (int i = r + 1, j = f - 1; i < 7 && j > 0; i++, j--) mask |= (1ULL << (i * 8 + j));
    for (int i = r - 1, j = f + 1; i > 0 && j < 7; i--, j++) mask |= (1ULL << (i * 8 + j));
    for (int i = r - 1, j = f - 1; i > 0 && j > 0; i--, j--) mask |= (1ULL << (i * 8 + j));
    return mask;
}

Bitboard rookAttacksSlow(Square sq, Bitboard block) {
    Bitboard attacks = 0;
    int r = sq / 8, f = sq % 8;
    for (int i = r + 1; i <= 7; i++) { attacks |= (1ULL << (i * 8 + f)); if (block & (1ULL << (i * 8 + f))) break; }
    for (int i = r - 1; i >= 0; i--) { attacks |= (1ULL << (i * 8 + f)); if (block & (1ULL << (i * 8 + f))) break; }
    for (int i = f + 1; i <= 7; i++) { attacks |= (1ULL << (r * 8 + i)); if (block & (1ULL << (r * 8 + i))) break; }
    for (int i = f - 1; i >= 0; i--) { attacks |= (1ULL << (r * 8 + i)); if (block & (1ULL << (r * 8 + i))) break; }
    return attacks;
}

Bitboard bishopAttacksSlow(Square sq, Bitboard block) {
    Bitboard attacks = 0;
    int r = sq / 8, f = sq % 8;
    for (int i = r + 1, j = f + 1; i <= 7 && j <= 7; i++, j++) { attacks |= (1ULL << (i * 8 + j)); if (block & (1ULL << (i * 8 + j))) break; }
    for (int i = r + 1, j = f - 1; i <= 7 && j >= 0; i++, j--) { attacks |= (1ULL << (i * 8 + j)); if (block & (1ULL << (i * 8 + j))) break; }
    for (int i = r - 1, j = f + 1; i >= 0 && j <= 7; i--, j++) { attacks |= (1ULL << (i * 8 + j)); if (block & (1ULL << (i * 8 + j))) break; }
    for (int i = r - 1, j = f - 1; i >= 0 && j >= 0; i--, j--) { attacks |= (1ULL << (i * 8 + j)); if (block & (1ULL << (i * 8 + j))) break; }
    return attacks;
}

uint64_t findMagic(Square sq, bool isBishop) {
    Bitboard mask = isBishop ? maskBishop(sq) : maskRook(sq);
    int numBits = __builtin_popcountll(mask);
    int numVariations = 1 << numBits;

    std::vector<Bitboard> blockers(numVariations);
    std::vector<Bitboard> attacks(numVariations);

    Bitboard b = 0;
    int idx = 0;
    do {
        blockers[idx] = b;
        attacks[idx] = isBishop ? bishopAttacksSlow(sq, b) : rookAttacksSlow(sq, b);
        idx++;
        b = (b - mask) & mask;
    } while (b);

    std::mt19937_64 rng(12345);
    std::uniform_int_distribution<uint64_t> dist;

    for (int i = 0; i < 100000000; i++) {
        uint64_t magic = dist(rng) & dist(rng) & dist(rng); // Sparse random number
        if (__builtin_popcountll((mask * magic) & 0xFF00000000000000ULL) < 6) continue;

        std::vector<Bitboard> used(numVariations, 0ULL);
        bool fail = false;
        for (int j = 0; j < numVariations; j++) {
            int magicIndex = (blockers[j] * magic) >> (64 - numBits);
            if (used[magicIndex] == 0ULL) used[magicIndex] = attacks[j];
            else if (used[magicIndex] != attacks[j]) { fail = true; break; }
        }
        if (!fail) return magic;
    }
    return 0ULL;
}

void initMagics() {
    for (int sq = 0; sq < 64; sq++) {
        rookMasks[sq] = maskRook((Square)sq);
        rookShifts[sq] = 64 - __builtin_popcountll(rookMasks[sq]);
        rookMagics[sq] = findMagic((Square)sq, false);

        Bitboard b = 0;
        do {
            int idx = (b * rookMagics[sq]) >> rookShifts[sq];
            rookAttacks[sq][idx] = rookAttacksSlow((Square)sq, b);
            b = (b - rookMasks[sq]) & rookMasks[sq];
        } while (b);

        bishopMasks[sq] = maskBishop((Square)sq);
        bishopShifts[sq] = 64 - __builtin_popcountll(bishopMasks[sq]);
        bishopMagics[sq] = findMagic((Square)sq, true);

        b = 0;
        do {
            int idx = (b * bishopMagics[sq]) >> bishopShifts[sq];
            bishopAttacks[sq][idx] = bishopAttacksSlow((Square)sq, b);
            b = (b - bishopMasks[sq]) & bishopMasks[sq];
        } while (b);
    }
    std::cout << "Done!" << std::endl;
}

Bitboard getBishopAttacks(Square sq, Bitboard blockers) {
    blockers &= bishopMasks[sq];
    int idx = (blockers * bishopMagics[sq]) >> bishopShifts[sq];
    return bishopAttacks[sq][idx];
}

Bitboard getRookAttacks(Square sq, Bitboard blockers) {
    blockers &= rookMasks[sq];
    int idx = (blockers * rookMagics[sq]) >> rookShifts[sq];
    return rookAttacks[sq][idx];
}