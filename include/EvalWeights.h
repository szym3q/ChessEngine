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

    int toMove[2]; // having the move
    int bishopPair[2];
    int outpost[2][2];    // knight or bishop that a pawn defends and no enemy pawn can ever chase away

    // Per attacked piece: pawn attacks a piece, knight or bishop attacks a rook or queen,
    // rook attacks a queen, anything attacks something undefended
    int threat[2][4];

    int connectedPawn[2][8]; // defended by a pawn or right beside one, by how far it has advanced
    int blockedPassedPawn[2]; // an enemy piece stands right in front of it
    // Passed pawns past the middle: for each step from the king to the square in front of the pawn,
    // times 1, 2, 3 or 4 the closer the pawn is to promoting
    int passedOwnKing[2];
    int passedEnemyKing[2];
};

const int MG = 0, EG = 1;

inline constexpr EvalWeights WEIGHTS = {
    .pieceValue = {{85, 353, 368, 477, 1105, 0}, {103, 314, 321, 534, 895, 0}},
    .pieceSquare = {
    {
     // pawn, middlegame
    {
        0,   0,   0,   0,   0,   0,   0,   0,
       79,  17,  53,  48,  60,  30,  41,  16,
       26,  12,  17,  37,  21,  13,  25,  17,
        3,  10,   7,  27,  28,  -4,   8,  10,
      -13, -10,   2,  14,  10,   6,  -8, -11,
      -11,  -6,  -6,  -9,  -3, -13,  10,  -6,
      -15,   4,  -4, -22, -21,   5,  14, -13,
        0,   0,   0,   0,   0,   0,   0,   0
    },
     // knight, middlegame
    {
     -119, -52, -31, -26, -14, -53, -37,-106,
      -37, -55,  24,  28,   7,  33, -18, -16,
      -15,   5,  20,  41,  65,  76,  49,   2,
      -26,   5,  15,  35,  17,  46,  14,  29,
      -11,  16,   4,  19,  12,  22,  14,  -5,
      -37,  -5,   2,  12,   4,   8,  12, -20,
      -25, -17, -22,  -6,   0,   8, -31, -37,
      -59, -34, -32, -31, -29, -37, -27, -42
    },
     // bishop, middlegame
    {
      -27,  -1,  -6, -13, -15, -35, -11,  35,
      -27, -16, -23,  12, -14,  -7, -20, -21,
      -12,  16,  41,   3,  24,  53,  19,  13,
       -7,   6, -13,  35,  24,  15,   4,   5,
       -8, -29,   4,  -8,  21,   3, -12,  -9,
        3,  12,  -4,  -4,  -7,   6,   4,   2,
      -33,  10, -21,  -9,  -1,  14,  19,  -7,
      -40, -38, -13,  -3,  10, -11,   3, -57
    },
     // rook, middlegame
    {
       23,  64,  17,  47,  39,  21,  28,  13,
        5,  21,  29,  75,  64,  64,  29,   0,
      -12,  23,  11,  31,  24,  28,  43, -20,
      -10, -22, -21, -15,  -3,  11,   7,  -9,
      -23,   0, -22, -25, -12,  -3,  -6, -16,
      -26, -20, -26,  -7, -21,  -7,  -9, -39,
      -25,  -3,  13,   8, -12,   5,   0, -33,
      -12, -10,  -6,   0,   5,  10,  -7,  -4
    },
     // queen, middlegame
    {
      -10,  -5,  -6,  -5,   5,  22, -20,  10,
       -7, -27,   7,  32,  35,  21,  -6,  19,
      -26,   6,   0,   4,  16,  53,  -8,   3,
      -30, -24, -32,  -8,  -3,  -4, -23,   1,
        9, -21,  -1,   2,   2,  -3,   0, -17,
      -37,   4,   4,   2,   2,   0,   5,  -6,
      -26, -11,  11,   7,   5,   2, -16,   8,
      -27,   0,  -7,  -3,  -1, -30, -10, -39
    },
     // king, middlegame
    {
      -13, -31, -24, -32, -39, -31, -29, -16,
      -13, -18, -37, -41, -32, -35, -34, -20,
      -29, -34, -34, -38, -47, -14, -15, -13,
      -22, -47, -24, -61, -45, -28, -20, -13,
      -33, -20, -43, -31, -28, -35, -37, -24,
      -30,   9, -23,  -8, -22, -29,   9, -25,
       40,  16,  -2,   4,  -6,  12,  15,  22,
        0,  33,  27, -30,   6, -22,  28,  10
    }
    },
    {
     // pawn, endgame
    {
        0,   0,   0,   0,   0,   0,   0,   0,
       29,  82,  59,  75,  59,  75,  53,  28,
       10,  13,   3,   8,   5,  23,  15,   9,
       14,   8,   3,  -7,  -2,  10,   2,  -1,
        7,   7,  -2,  -7,  -3,  -3,   4,   3,
       -7,  -3,  -6,  -2,  -2,  -7, -19,  -7,
        5,   6,  10,   1,   8,   1,  -6,  -5,
        0,   0,   0,   0,   0,   0,   0,   0
    },
     // knight, endgame
    {
      -81, -19, -22, -17, -10, -15, -18, -56,
      -45,  -6,   7,   1,   5,  -4, -13, -40,
       -1,   6,  15,  26,  29,   6,   6,  -6,
       -5,  11,  31,  29,  41,  15,  19,  10,
      -20,  14,  28,  28,  41,  13,   9, -18,
      -29,  -6,  12,  21,  24,   9,  -4, -57,
      -40, -21,   8,  10,  -1, -18, -12, -26,
      -53, -55, -22,  -7, -32, -21, -42, -55
    },
     // bishop, endgame
    {
       15,  25,  22,  21,  22,  24,  33,  -4,
       18,   7,  24,   6,  17,  17,  20,  11,
        9,  20,   7,  18,   8,  13,  11,  21,
       21,  13,  11,   3,  -6,  -2,  18, -12,
        9,  15,   9,   4,  -6,   3,  11,  21,
        0,  12,  -3,   1,  10,   2,  28,   6,
       19,  -3,  16,  -6, -17, -12,  -3,  12,
       17,  22, -10, -10,  -1, -11,   3,  21
    },
     // rook, endgame
    {
       18,   2,  13,  13,  14,  22,  19,  28,
       25,  19,  19,  11,  14,   9,  19,  21,
       25,  19,  13,   9,   8,  11,   6,  18,
       17,  17,  28,  22,  13,  13,  10,  10,
       12,   8,  12,  18,  10,  10,  11,  -2,
        7,   4,   7,  -3,  -1,   1,  -7,  -8,
       -3,  -9, -21,  -8,   0, -15, -18, -31,
        1,  -4,   1,  -5,  -9,  -7,   1, -19
    },
     // queen, endgame
    {
        1,  18,  37,  30,  48,  33,  27,  16,
        9,  49,  61,  36,  59,  58,  41,  20,
       21,  24,  30,  42,  38,  25,  43,  24,
       25,  57,  39,  56,  64,  39,  59,  32,
      -28,  17,  31,  32,  28,  22,  32,  17,
       22, -18,  -2,  -9,   7,  25, -17,   0,
      -25,  -4, -34, -31,   4,   1,  12, -20,
       -4, -10, -55, -30, -25,  -7,  -5,  -4
    },
     // king, endgame
    {
        3,   0,  39,  60,  47,  14,   5,  -2,
       42,  42,  31,  67,  44,  46,  29,  30,
       16,  27,  16,  42,  43, -10,  31,  41,
       10,  28,  37,  32,  35,  27,  34,  20,
       -2,  23,  27,  23,  28,  25,  25,  14,
        8,  11,  22,  14,  17,  20,   5,   3,
       -5,   0,   7,   9,   6,   5,  -2,  -6,
      -14, -23, -14, -11, -26, -11, -22, -31
    }
    }
    },
    .doubledPawn = {-3, -24},
    .isolatedPawn = {-9, -10},
    .passedPawn = {{0, 2, -9, -5, -1, 16, 43, 0}, {0, 25, 30, 34, 62, 109, 121, 0}},
    .knightMobility = {1, -2},
    .bishopMobility = {5, 7},
    .rookMobility = {4, 2},
    .rookOpenFile = {52, -9},
    .rookHalfOpenFile = {13, 19},
    .kingDanger = {{0, 15, -25, -79, -150}, {0, 8, 63, 23, 20}},
    .kingAttack = {{0, -5, -6, 1, 4, 6, 15, 12, 31, 38, 25, 38, 36, 41, 64, 108}, {0, -3, -2, -5, -10, -13, -11, -5, -13, -16, -7, 11, -1, 33, 31, -1}},
    .safeCheck = {{50, 12, 72, 20}, {4, 22, -10, 60}},
    .pawnShield = {{18, 16, 13, 0}, {-7, -9, -9, 0}},
    .pawnStorm = {{-12, -17, -3, 0, 0}, {7, -2, 0, 0, 0}},
    .toMove = {22, 9},
    .bishopPair = {8, 28},
    .outpost = {{15, 19}, {13, 3}},
    .threat = {{41, 37, 41, 16}, {28, 23, 27, 29}},
    .connectedPawn = {{0, 3, 5, 8, 9, 27, 25, 0}, {0, 0, 8, 4, 6, 17, 9, 0}},
    .blockedPassedPawn = {-9, -26},
    .passedOwnKing = {2, -4},
    .passedEnemyKing = {-2, 8},
};
