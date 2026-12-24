#pragma once

// Every number the evaluation uses, in centipawns. Each has a middlegame value (MG) and an endgame
// value (EG), blended by how many pieces are left.
struct EvalWeights {
    // Order: pawn, knight, bishop, rook, queen, king (kings are always there, so they count nothing)
    int pieceValue[2][6];
    int pieceSquare[2][6][64]; // rank 8 on top, a-file on the left, as White sees the board

    int doubledPawn[2];
    int isolatedPawn[2];
    int passedPawn[2][8]; // by how far it has advanced: 1 is the start rank, 6 is one step from promoting

    // For each square a piece can move to, compared with an average piece
    int knightMobility[2];
    int bishopMobility[2];
    int rookMobility[2];

    int rookOpenFile[2];     // no pawns on the rook's file
    int rookHalfOpenFile[2]; // only enemy pawns on it

    int kingDanger[2][5]; // by enemy pieces right next to the king (4 means 4 or more)

    // Attacking the enemy king: by how many squares around it are attacked and by what, see Evaluation.cpp
    int kingAttack[2][16];
    int safeCheck[2][4]; // could give check with a knight, bishop, rook or queen without being taken

    // For the king's file and both next to it
    int pawnShield[2][4]; // nearest own pawn ahead of the king: 1, 2, 3 or more ranks away, or none
    int pawnStorm[2][5];  // nearest enemy pawn ahead: up to 1, 2, 3, 4 ranks away, or further or none
};

const int MG = 0, EG = 1;

inline constexpr EvalWeights WEIGHTS = {
    .pieceValue = {{86, 352, 374, 473, 1056, 0}, {111, 315, 325, 535, 935, 0}},
    .pieceSquare = {
    {
     // pawn, middlegame
    {
        0,   0,   0,   0,   0,   0,   0,   0,
       80,  29,  54,  46,  51,  33,  42,  16,
       19,   7,  16,  39,  20,  16,  18,  11,
       -3,   6,   7,  30,  30,  -3,   6,   4,
      -18, -12,   2,  16,  12,   7, -10, -14,
      -11,  -5,  -3,  -6,  -1,  -9,  12,  -5,
      -17,   3,  -5, -22, -20,   5,  14, -13,
        0,   0,   0,   0,   0,   0,   0,   0
    },
     // knight, middlegame
    {
     -111, -46, -29, -26, -17, -45, -36, -93,
      -38, -48,  28,  24,   6,  37, -18, -20,
      -15,  12,  24,  44,  70,  73,  55,  -3,
      -26,   3,  19,  38,  18,  47,  12,  26,
      -10,  13,   2,  17,  11,  20,  12,  -5,
      -35,  -7,   1,  10,   1,   7,  10, -20,
      -27, -19, -25,  -7,  -1,   6, -32, -38,
      -56, -30, -34, -32, -31, -37, -23, -44
    },
     // bishop, middlegame
    {
      -24,  -3,  -8, -13, -14, -29, -11,  26,
      -26, -11, -22,   9, -11,  -8, -13, -21,
      -17,  19,  39,   7,  25,  48,  18,   9,
       -5,   1, -12,  37,  26,  12,   2,   3,
       -8, -29,   1,  -8,  18,   1, -15, -10,
        3,  10,  -6,  -5,  -8,   3,   3,   2,
      -29,  10, -22,  -9,  -3,  11,  18,  -9,
      -38, -33,  -9,  -6,   8,  -7,  -3, -54
    },
     // rook, middlegame
    {
       18,  51,  12,  35,  29,  16,  22,  13,
        4,  18,  27,  64,  56,  54,  24,   1,
      -10,  21,  11,  28,  22,  26,  36, -17,
      -10, -22, -21, -15,  -4,   9,   5,  -9,
      -23,  -3, -23, -26, -15,  -6, -11, -16,
      -26, -21, -28,  -9, -24, -10, -12, -40,
      -24,  -4,  10,   7, -12,   6,   0, -32,
       -9,  -8,  -6,   0,   5,  12,  -4,  -1
    },
     // queen, middlegame
    {
      -14,  -8,  -6,  -5,   2,  16, -18,   5,
       -9, -27,   9,  27,  33,  22,  -2,  16,
      -25,   6,   2,   8,  21,  52,  -3,   5,
      -30, -25, -29,  -5,   0,  -3, -20,   0,
        7, -24,  -3,   0,  -1,  -4,  -4, -18,
      -36,   3,   3,   1,   1,  -1,   2,  -9,
      -30, -13,  11,   7,   6,   0, -18,   4,
      -29,  -2,  -7,   1,  -3, -33, -14, -39
    },
     // king, middlegame
    {
      -17, -32, -27, -36, -40, -32, -30, -18,
      -16, -21, -36, -40, -35, -34, -33, -21,
      -27, -34, -35, -40, -46, -22, -20, -15,
      -23, -44, -29, -58, -47, -32, -26, -18,
      -29, -23, -44, -36, -35, -41, -40, -24,
      -25,   0, -30, -18, -31, -38,   0, -23,
       41,  15,  -6,   4,  -7,  12,  15,  26,
        8,  37,  31, -27,  10, -19,  32,  16
    }
    },
    {
     // pawn, endgame
    {
        0,   0,   0,   0,   0,   0,   0,   0,
       59,  97,  63,  60,  45,  67,  62,  50,
       25,  22,   1,  -4, -11,  20,  17,  16,
       21,  13,   4, -10,  -5,  10,   5,   3,
        9,   9,  -2,  -7,  -4,  -2,   4,   3,
       -3,   3,  -5,  -3,  -4,  -6, -16,  -5,
        7,   6,   6,  -4,   0,  -4, -10,  -7,
        0,   0,   0,   0,   0,   0,   0,   0
    },
     // knight, endgame
    {
      -77, -21, -22, -18, -11, -17, -20, -54,
      -41,  -9,   9,   4,   6,  -1, -12, -38,
        0,   9,  18,  31,  33,  14,   9,  -5,
       -6,  16,  35,  32,  47,  21,  22,  11,
      -19,  17,  32,  32,  42,  16,  11, -15,
      -31,  -5,   9,  21,  24,   7,  -5, -58,
      -38, -19,   7,  10,  -3, -17, -11, -26,
      -50, -56, -22,  -9, -32, -21, -44, -52
    },
     // bishop, endgame
    {
        8,  22,  20,  19,  19,  18,  27,  -3,
       13,   6,  23,   6,  15,  15,  18,   8,
        9,  21,  11,  18,  10,  16,  12,  18,
       17,  18,  13,   5,  -3,   1,  20, -13,
        8,  14,  13,   7,  -4,   6,  11,  19,
       -2,  13,  -2,   4,  12,   3,  28,   5,
       16,  -3,  16,  -6, -15, -10,  -3,  10,
       11,  16, -14, -11,  -2, -15,   0,  14
    },
     // rook, endgame
    {
       20,   6,  14,  15,  14,  21,  19,  27,
       27,  22,  24,  18,  21,  16,  24,  22,
       26,  23,  18,  15,  12,  17,  12,  18,
       19,  20,  31,  25,  16,  16,  14,  11,
       13,  11,  15,  20,  12,  13,  13,  -1,
        7,   5,   7,  -2,  -1,   3,  -5,  -8,
       -5,  -9, -20,  -8,   1, -15, -18, -32,
       -1,  -4,   0,  -6, -10,  -9,  -1, -22
    },
     // queen, endgame
    {
       -3,  14,  30,  25,  38,  28,  20,  10,
        7,  43,  54,  36,  54,  51,  35,  19,
       17,  22,  29,  38,  37,  30,  39,  21,
       21,  49,  35,  51,  58,  38,  52,  32,
      -22,  15,  29,  34,  30,  24,  29,  15,
       15, -17,   1,  -6,   9,  24, -13,  -1,
      -21,  -2, -29, -28,   3,   1,  10, -16,
       -7,  -8, -46, -32, -21,  -9,  -5,  -8
    },
     // king, endgame
    {
       -9,  -6,  24,  42,  32,   5,  -2, -10,
       30,  40,  28,  61,  40,  41,  23,  22,
        9,  27,  14,  43,  45,  -9,  31,  35,
        1,  25,  39,  36,  38,  28,  31,   9,
      -12,  22,  27,  28,  33,  26,  21,   1,
       -3,  11,  27,  21,  24,  23,   5,  -8,
      -14,   2,  12,  14,  12,   7,  -4, -17,
      -19, -27, -14, -11, -25, -12, -26, -38
    }
    }
    },
    .doubledPawn = {-5, -27},
    .isolatedPawn = {-12, -11},
    .passedPawn = {{0, 2, -9, -1, 7, 30, 41, 0}, {0, 19, 23, 39, 71, 124, 142, 0}},
    .knightMobility = {1, 0},
    .bishopMobility = {5, 6},
    .rookMobility = {4, 1},
    .rookOpenFile = {52, -8},
    .rookHalfOpenFile = {12, 23},
    .kingDanger = {{0, 5, -29, -84, -155}, {0, 18, 62, 25, 23}},
    .kingAttack = {{0, -5, -6, 1, 2, 4, 13, 9, 27, 33, 19, 32, 29, 35, 53, 69}, {0, -6, -7, -10, -12, -16, -13, -7, -13, -16, -5, 7, 1, 22, 24, 31}},
    .safeCheck = {{43, 11, 47, 26}, {6, 25, 1, 41}},
    .pawnShield = {{19, 17, 15, 0}, {-8, -11, -16, 0}},
    .pawnStorm = {{7, -15, -2, 0, 0}, {45, 1, -1, 0, 0}},
};
