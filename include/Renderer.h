#pragma once
#include <SFML/Graphics.hpp>
#include "GameEnd.h"
#include "GameState.h"
#include "Move.h"
#include <map>
#include <string>
#include <vector>

// What a click on a button means. Values that step up or down use value -1 and 1
enum class Action {
    None,
    // New game screen
    PickColor, PickLevel, StepMoveTime, StepThreads, StepMemory, PickClock, StepMinutes, StepIncrement,
    StartGame, StartAnalysis, LoadPosition,
    // During a game (the steppers above work there too)
    StepLevel, Undo, Redo, Flip, TogglePause, OpenMenu, PlayAgain, HideResult,
    Promote, CancelPromotion, LeaveGame, StayInGame
};

struct Click {
    Action action = Action::None;
    int value = 0;
};

// Everything the player can choose. The steppers move along the lists in gui_main.cpp
struct Settings {
    int color = 0; // you play 0 White, 1 Black, 2 random
    int level = 1; // index in LEVELS
    int moveTimeMs = 2500;
    int threads = 1;
    int maxThreads = 1;
    int memoryMb = 256; // for positions the engine has already searched
    bool useClock = false;
    int minutes = 5;
    int increment = 0;
};

struct ClockPreset { const char* name; int minutes, increment; };
const ClockPreset CLOCKS[] = {{"No clock", 0, 0}, {"1 + 0", 1, 0}, {"3 + 2", 3, 2}, {"5 + 0", 5, 0}, {"10 + 0", 10, 0}, {"15 + 10", 15, 10}};

struct PlayerView {
    std::string name;
    bool isComputer = false;
    bool showClock = false;
    int timeLeftMs = 0;
    bool active = false; // it's this side's turn
};

// One of the best moves on the analysis board, with what the computer expects after it
struct AnalysisLine {
    std::string score;              // for White
    std::vector<std::string> moves; // with move numbers, the best move first
};

struct GameView {
    const GameState* state;
    const Settings* settings;
    bool analysis = false;
    bool flipped = false;
    bool paused = false;
    bool canUndo = false, canRedo = false;

    int selectedSquare = -1;
    std::vector<int> destinations;
    const Move* lastMove = nullptr;
    int checkedKing = -1; // its square, or -1

    std::vector<std::string> moves;
    int firstMoveIsBlack = 0; // 1 if the game started from a position with Black to move
    int currentMove = 0;      // how many of the moves have been played on the shown board
    int scroll = 0;           // rows scrolled up from the current move

    PlayerView players[2]; // White, Black
    std::string status;
    GameEnd end = GameEnd::None;
    bool showResult = true; // the band across the board after a game

    float evaluation = 0; // in pawns, for White
    std::vector<AnalysisLine> lines; // analysis results, best first
};

// Draws the screens. It also remembers where the buttons of the last screen are, so a click can never
// miss what's shown
class Renderer {
public:
    bool loadAssets();

    void drawSetup(sf::RenderWindow& window, const Settings& settings, const std::string& message, sf::Vector2f mouse);
    void drawGame(sf::RenderWindow& window, const GameView& view, sf::Vector2f mouse);
    // Drawn on top of the game. Only their own buttons work while they're open
    void drawPromotion(sf::RenderWindow& window, Side side, sf::Vector2f mouse);
    void drawConfirmLeave(sf::RenderWindow& window, sf::Vector2f mouse);

    Click clickAt(sf::Vector2f point) const;
    static int squareAt(sf::Vector2f point, bool flipped); // -1 outside the board

private:
    enum class Style { Normal, Chosen, Main };
    enum class Align { Left, Center, Right };
    struct Button { sf::FloatRect area; Click click; };

    void text(sf::RenderWindow& window, const std::string& string, float x, float middleY, int size, sf::Color color, Align align = Align::Left);
    // Continues on the next row where needed, and leaves out what doesn't fit in the rows. The first word is bright
    void words(sf::RenderWindow& window, const std::vector<std::string>& list, sf::FloatRect area, float rowHeight, int size);
    void box(sf::RenderWindow& window, sf::FloatRect area, sf::Color color);
    void button(sf::RenderWindow& window, sf::FloatRect area, const std::string& label, Click click, sf::Vector2f mouse,
                Style style = Style::Normal, bool enabled = true, int size = 20);
    // "- value +"
    void stepper(sf::RenderWindow& window, sf::FloatRect area, const std::string& value, Action action, sf::Vector2f mouse, bool enabled = true);

    void drawBoard(sf::RenderWindow& window, const GameView& view);
    void drawPanel(sf::RenderWindow& window, const GameView& view, sf::Vector2f mouse);
    void drawPlayer(sf::RenderWindow& window, const PlayerView& player, const std::string& strength, float y);
    void drawMoveList(sf::RenderWindow& window, const GameView& view, sf::FloatRect area);
    void drawEnd(sf::RenderWindow& window, const GameView& view, sf::Vector2f mouse);

    std::map<char, sf::Texture> pieceTextures;
    sf::Font font;
    std::vector<Button> buttons;
};
