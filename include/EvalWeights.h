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
    .pieceValue = {{82, 355, 370, 479, 1157, 0}, {104, 306, 310, 532, 858, 0}},
    .pieceSquare = {
    {
     // pawn, middlegame
    {
        0,   0,   0,   0,   0,   0,   0,   0,
       74,  25,  49,  59,  72,  34,  38,  17,
       26,  16,  11,  35,  28,  18,  17,  16,
        4,   9,   8,  25,  26,   0,  12,   5,
      -11, -12,   4,  14,  13,   6,  -8, -10,
      -10,  -9,  -6,  -9,  -4, -12,  10,  -8,
      -16,   3,  -6, -20, -19,   6,  14, -13,
        0,   0,   0,   0,   0,   0,   0,   0
    },
     // knight, middlegame
    {
     -121, -54, -29, -26,  -7, -59, -40,-112,
      -36, -52,  19,  34,  10,  31, -15, -13,
       -8,   6,  18,  41,  56,  72,  44,  -9,
      -22,   4,  17,  30,  19,  44,  17,  26,
      -12,  13,   8,  15,  15,  23,  12,   0,
      -36,  -6,   0,  13,   6,   8,  12, -21,
      -31, -18, -20,  -3,  -2,   4, -18, -31,
      -62, -33, -33, -23, -29, -38, -28, -47
    },
     // bishop, middlegame
    {
      -32,  -2,  -2, -18, -18, -41, -16,  37,
      -30, -25, -22,  11, -12,   0, -19, -27,
      -12,   8,  30,  -3,  22,  54,  23,  23,
      -20,   7, -13,  24,  19,  14,   6,   6,
      -15, -19,   6,  -8,  15,   1,  -3,   0,
        1,  15,  -3,  -4,  -8,   5,   4,   3,
      -23,  10, -10,  -8,  -1,   8,  18,  16,
      -31, -46, -12, -14,   7, -12,  -4, -52
    },
     // rook, middlegame
    {
       25,  66,  16,  43,  39,  27,  34,  19,
        8,  17,  35,  78,  68,  64,  26,   9,
       -9,  29,  21,  41,  34,  39,  41,  -9,
        0, -18, -13,  -5,   3,  18,   1, -10,
      -22, -13, -20, -30, -10,  -7, -11, -17,
      -29, -28, -26, -11, -21, -15, -11, -37,
      -30, -11,  12,   2,  -9,   7,  -4, -38,
      -13,  -8,  -6,  -5,   3,   5, -15,  -7
    },
     // queen, middlegame
    {
       -5,   0,  -3,   2,   4,  18, -14,  10,
       -2, -24,   5,  29,  27,  18,  -5,  19,
      -21,   6,  -2,   5,  13,  45,  -7,  -3,
      -25, -17, -29, -11,  -3,  -4, -19,   0,
        2, -16,  -3,  -1,   3,  -3,  -2, -13,
      -38,   5,   1,   3,   4,   0,   6,  -7,
      -25,  -5,  12,   7,   6,   4,  -9,   8,
      -23, -10,  -6,  -4,   0, -31,  -6, -38
    },
     // king, middlegame
    {
      -12, -28, -24, -38, -38, -29, -28, -19,
      -10, -16, -32, -48, -32, -37, -30, -21,
      -27, -29, -29, -44, -51, -12, -11, -12,
      -20, -43, -21, -62, -49, -24, -14, -13,
      -30, -11, -35, -32, -28, -32, -27, -23,
      -22,  21, -15,  -9, -19, -25,  10, -24,
       40,  17,   1,   0, -10,  11,  16,  13,
      -11,  33,  28, -31,   6, -24,  31,  12
    }
    },
    {
     // pawn, endgame
    {
        0,   0,   0,   0,   0,   0,   0,   0,
       26,  76,  58,  67,  55,  65,  48,  36,
       11,  16,  16,  13,   1,  14,  18,  10,
       11,   7,   2,  -9,  -4,   6,   5,   3,
        6,   4,  -6,  -9,  -4,  -6,   5,   1,
       -8,  -4,  -6,   0,  -4,  -6, -16,  -8,
        6,   6,   9,  -1,   7,   3,   0,  -4,
        0,   0,   0,   0,   0,   0,   0,   0
    },
     // knight, endgame
    {
      -75, -14, -19, -14,  -9, -10, -18, -62,
      -40,  -6,   1,   3,  14,  -5,  -8, -45,
       -5,   9,  14,  29,  26,   7,  -6,  -9,
       -2,  10,  24,  28,  36,  15,  22,   7,
      -15,  10,  25,  29,  34,  16,  11, -15,
      -23,  -3,  15,  16,  24,   7,  -8, -44,
      -39, -17,   9,   1,   2, -17, -14, -32,
      -49, -56, -18,  -7, -26, -25, -40, -57
    },
     // bishop, endgame
    {
       15,  23,  19,  25,  19,  26,  26,   2,
       16,   6,  26,  11,  25,  15,  19,  17,
        8,  19,   3,  21,   6,  11,  11,  16,
       27,   8,  15,   0,  -1, -10,  16,  -7,
        5,  16,   7,   7,  -1,   2,   9,  23,
       11,   9,   2,   3,   9,   0,  22,   8,
       17,  -4,   8,  -7, -16, -15,  -5,   0,
       18,  14, -10,  -8,  -3, -12,   2,  35
    },
     // rook, endgame
    {
       16,   3,  14,  11,  12,  14,  10,  16,
       26,  26,  21,  12,  12,  13,  18,  22,
       29,  18,  15,   7,   6,   9,   7,  18,
       13,  23,  26,  16,  14,  10,  11,  11,
       13,  11,  13,  15,  10,  13,  11,   3,
        1,   4,   7,  -6,  -4,   2,  -5,  -2,
       -5, -13, -24, -15,  -8, -26, -20, -22,
        0,  -9,  -1,  -4, -11,  -7,  -1, -20
    },
     // queen, endgame
    {
        6,  21,  44,  36,  48,  34,  38,  18,
       16,  51,  60,  39,  50,  53,  47,  20,
       25,  21,  36,  46,  40,  20,  47,  29,
       20,  47,  48,  61,  62,  46,  54,  25,
      -19,  24,  42,  44,  33,  23,  39,  18,
       23, -16,   3,  -7,   4,  23, -15,   1,
      -27,  -2, -32, -33,  -4,  -8,   1, -25,
       -5, -21, -60, -36, -31, -15, -11,  -3
    },
     // king, endgame
    {
       -4,   1,  23,  13,  39,  17,   8, -23,
       22,  38,  32,  42,  46,  37,  39,  25,
       13,  30,  38,  38,  41,  30,  38,  13,
        7,  29,  31,  37,  38,  34,  26,  18,
       -1,  20,  25,  25,  29,  26,  23,  11,
       12,   7,  16,  14,  17,  19,   9,   4,
      -12,  -5,   4,   8,   7,   4,   0,  -4,
      -16, -29, -19, -10, -26, -14, -25, -38
    }
    }
    },
    .doubledPawn = {-3, -26},
    .isolatedPawn = {-10, -7},
    .passedPawn = {{0, 3, -3, -1, 8, 24, 64, 0}, {0, 21, 24, 29, 52, 93, 99, 0}},
    .knightMobility = {1, 0},
    .bishopMobility = {5, 7},
    .rookMobility = {4, 2},
    .rookOpenFile = {53, -9},
    .rookHalfOpenFile = {19, 19},
    .kingDanger = {{0, 20, -25, -77, -148}, {0, 3, 56, 20, 16}},
    .kingAttack = {{0, -6, -6, 0, 2, 6, 11, 9, 25, 39, 23, 35, 39, 50, 71, 123}, {0, -3, -1, -4, -4, -8, -4, 2, -3, -10, 4, 21, 11, 40, 40, -5}},
    .safeCheck = {{50, 11, 67, 19}, {0, 21, -6, 59}},
    .pawnShield = {{20, 16, 14, 0}, {-8, -8, -10, 0}},
    .pawnStorm = {{24, -13, -2, -1, 0}, {-4, -1, 1, 3, 0}},
    .toMove = {21, 7},
    .bishopPair = {11, 42},
    .outpost = {{22, 23}, {15, 6}},
    .threat = {{45, 42, 51, 14}, {17, 14, 17, 28}},
    .connectedPawn = {{0, 2, 8, 9, 12, 43, 49, 0}, {0, -1, 8, 7, 8, 22, 25, 0}},
    .blockedPassedPawn = {-8, -23},
    .passedOwnKing = {2, -5},
    .passedEnemyKing = {-3, 11},
};
