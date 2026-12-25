#include <SFML/Graphics.hpp>
#include "Game.h"
#include "GameEnd.h"
#include "GameState.h"
#include "Magics.h"
#include "MoveGen.h"
#include "Renderer.h"
#include "Search.h"
#include "Thinking.h"
#include "uci.h"
#include "utils.h"
#include <algorithm>
#include <future>
#include <random>
#include <thread>
#include <vector>

// What the steppers go through
const std::vector<int> MOVE_TIMES = {250, 500, 1000, 2500, 5000, 10000, 20000, 30000, 60000};
const std::vector<int> MEMORY_SIZES = {32, 64, 128, 256, 512, 1024, 2048}; // MB
const std::vector<int> MINUTES = {1, 2, 3, 5, 10, 15, 20, 30, 45, 60, 90, 120, 180};
const std::vector<int> INCREMENTS = {0, 1, 2, 3, 5, 10, 15, 20, 30, 60};
const int ANALYSIS_LINES = 4;

// The next or previous value in a list, or the same one at its end
static int step(const std::vector<int>& values, int current, int direction) {
    const int i = std::lower_bound(values.begin(), values.end(), current) - values.begin();
    return values[std::clamp(i + direction, 0, static_cast<int>(values.size()) - 1)];
}

// One game or analysis: the positions, the clocks and the computer's thinking. Knows nothing about drawing
class Session {
public:
    Settings settings;
    bool analysis = false;
    bool paused = false; // the computer doesn't answer, so you can move for both sides
    bool flipped = false;
    int current = 0;     // the shown position
    GameEnd end = GameEnd::None;

    ~Session() { cancelSearch(); }

    void start(const GameState& position, bool analyse) {
        cancelSearch();
        clearTT();
        analysis = analyse;
        paused = false;
        positions.assign(1, position);
        moves.clear();
        notation.clear();
        current = 0;
        evaluation = 0;
        lines.clear();
        depthReached = 0;
        computer = settings.color == 0 ? BLACK : settings.color == 1 ? WHITE : (std::random_device{}() % 2 ? WHITE : BLACK);
        flipped = !analysis && computer == WHITE;
        timeLeft[WHITE] = timeLeft[BLACK] = settings.minutes * 60000.0;
        positionChanged();
    }

    const GameState& state() const { return positions[current]; }
    const Move* lastMove() const { return current > 0 ? &moves[current - 1] : nullptr; }
    const std::vector<std::string>& moveList() const { return notation; }
    bool blackStarted() const { return positions[0].sideToMove == BLACK; }
    bool timed() const { return settings.useClock && !analysis; }
    bool isComputersTurn() const { return !analysis && !paused && end == GameEnd::None && state().sideToMove == computer; }
    // The player can move whenever it isn't the computer's turn. A draw doesn't stop an analysis
    bool canMove() const { return (end == GameEnd::None || analysis) && !isComputersTurn(); }

    void play(const Move& move) {
        GameState next = state();
        const std::string words = moveToNotation(state(), move);
        if (!makeMove(next, move)) return;
        cancelSearch();
        const Side mover = state().sideToMove;
        if (timed() && clockRuns(mover)) timeLeft[mover] += settings.increment * 1000.0;

        // A new move replaces the ones that were taken back
        positions.resize(current + 1);
        moves.resize(current);
        notation.resize(current);
        positions.push_back(next);
        moves.push_back(move);
        notation.push_back(words);
        current++;
        positionChanged();
    }

    // Going back or forward against the computer skips to your turn, or it would just move again
    bool canStep(int direction) const { return stepTarget(direction) != current; }
    void stepMoves(int direction) {
        const int target = stepTarget(direction);
        if (target == current) return;
        cancelSearch();
        current = target;
        positionChanged();
    }

    void togglePause() {
        if (analysis || timed() || end != GameEnd::None) return;
        cancelSearch();
        paused = !paused;
    }

    // Something about the search changed: an analysis starts over, a game uses it from the next move
    void settingsChanged() {
        if (!analysis) return;
        cancelSearch();
        needsAnalysis = true;
    }

    // Call this all the time: runs the clocks, takes over finished searches and starts new ones
    void update(int elapsedMs) {
        const Side side = state().sideToMove;
        if (timed() && end == GameEnd::None && clockRuns(side)) {
            timeLeft[side] -= elapsedMs;
            if (timeLeft[side] <= 0) {
                timeLeft[side] = 0;
                cancelSearch();
                end = outOfTime(state().board, side);
            }
        }

        if (thinking && result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            thinking = false;
            const auto found = result.get();
            if (analysis) showAnalysis(found);
            else if (isComputersTurn() && !found.empty()) play(chooseMove(found, LEVELS[searchedLevel], rng).move);
        }

        if (!thinking && (isComputersTurn() || (analysis && needsAnalysis))) startSearch();
    }

    void cancelSearch() {
        if (!thinking) return;
        stopSearch = true;
        result.wait();
        thinking = false;
        stopSearch = false;
    }

    // Fills in what the renderer needs, except what the mouse selected
    GameView view() const {
        GameView v;
        v.state = &state();
        v.settings = &settings;
        v.analysis = analysis;
        v.flipped = flipped;
        v.paused = paused;
        v.canUndo = canStep(-1);
        v.canRedo = canStep(1);
        v.lastMove = lastMove();
        if (isKingInCheck(state()))
            v.checkedKing = __builtin_ctzll(state().sideToMove == WHITE ? state().board.whiteKing : state().board.blackKing);
        v.moves = notation;
        v.firstMoveIsBlack = blackStarted();
        v.currentMove = current;
        v.end = end;
        v.evaluation = evaluation;
        v.lines = lines;
        for (Side side : {WHITE, BLACK}) {
            PlayerView& p = v.players[side];
            p.isComputer = side == computer;
            p.name = p.isComputer ? std::string("Computer - ") + LEVELS[settings.level].name : "You";
            p.showClock = timed();
            p.timeLeftMs = static_cast<int>(timeLeft[side]);
            p.active = end == GameEnd::None && state().sideToMove == side;
        }
        v.status = status();
        return v;
    }

private:
    std::vector<GameState> positions; // one more than the moves
    std::vector<Move> moves;
    std::vector<std::string> notation;
    Side computer = BLACK;
    double timeLeft[2] = {0, 0}; // White, Black, in ms

    std::future<std::vector<AnalyzedMove>> result;
    bool thinking = false;
    bool needsAnalysis = false;
    int searchedLevel = 0;
    std::mt19937 rng{std::random_device{}()};

    float evaluation = 0;
    std::vector<AnalysisLine> lines;
    int depthReached = 0;

    void positionChanged() {
        end = findGameEnd({positions.begin(), positions.begin() + current + 1});
        needsAnalysis = analysis;
        lines.clear(); // they belong to the previous position
        if (analysis && checkGameOver(state())) { // mate or stalemate: nothing left to search
            needsAnalysis = false;
            evaluation = end == GameEnd::WhiteMates ? 10 : end == GameEnd::BlackMates ? -10 : 0;
        }
    }

    // Like in the web app, your clock only starts after your first move
    bool clockRuns(Side side) const { return side == computer || current >= 2; }

    int stepTarget(int direction) const {
        if (timed()) return current; // no taking back with a clock
        const int last = static_cast<int>(positions.size()) - 1;
        int target = current + direction;
        if (!analysis && !paused)
            while (target >= 0 && target <= last && positions[target].sideToMove == computer) {
                if (direction > 0 && target == last) break; // the game ended there
                target += direction;
            }
        return target < 0 || target > last ? current : target;
    }

    void startSearch() {
        const Level& level = LEVELS[settings.level];
        SearchLimits limits = level.limits;
        const bool full = analysis || level.fullPower;
        if (full && !timed()) limits = {64, settings.moveTimeMs, 0};
        if (timed()) {
            const SearchLimits planned = planClock(static_cast<int>(timeLeft[computer]), settings.increment * 1000);
            if (full) limits = planned;
            else limits.hardMs = std::min(limits.hardMs, planned.hardMs);
        }
        setThreads(full ? settings.threads : 1);

        // Tell the search which positions were already played, so it can avoid (or aim for) repetitions
        gamePly = 0;
        for (int i = std::max(0, current + 1 - MAX_HISTORY / 2); i <= current; i++) gameHistory[gamePly++] = positions[i].hash;

        stopSearch = false;
        thinking = true;
        needsAnalysis = false;
        searchedLevel = settings.level;
        const int exactMoves = analysis ? ANALYSIS_LINES : exactMovesFor(level);
        result = std::async(std::launch::async, [position = state(), limits, exactMoves, memory = settings.memoryMb] {
            setHash(memory); // here, because a big table takes a moment and the window shouldn't freeze
            return think(position, limits, exactMoves);
        });
    }

    void showAnalysis(const std::vector<AnalyzedMove>& found) {
        lines.clear();
        depthReached = searchDepth;
        for (int i = 0; i < std::min(ANALYSIS_LINES, static_cast<int>(found.size())); i++) {
            const int score = state().sideToMove == WHITE ? found[i].score : -found[i].score; // for White
            const bool mate = std::abs(score) > MATE_BOUND;
            if (i == 0) evaluation = mate ? (score > 0 ? 10.0f : -10.0f) : score / 100.0f;
            const std::string sign = score > 0 ? "+" : "";
            // M3: mate in 3 moves, with a minus if it's Black who mates
            AnalysisLine line{mate ? (score > 0 ? "+M" : "-M") + std::to_string((MATE_SCORE - std::abs(score) + 1) / 2) : sign + formatEval(score / 100.0f), {}};
            GameState position = state();
            const std::vector<Move> steps = found[i].line.empty() ? std::vector<Move>{found[i].move} : found[i].line;
            for (size_t k = 0; k < steps.size(); k++) {
                // Numbered like the move list
                const int halfMove = current + static_cast<int>(k) + (positions[0].sideToMove == BLACK);
                const std::string number = std::to_string(halfMove / 2 + 1);
                const std::string prefix = halfMove % 2 == 0 ? number + ". " : k == 0 ? number + "... " : "";
                line.moves.push_back(prefix + moveToNotation(position, steps[k]));
                makeMove(position, steps[k]);
            }
            lines.push_back(line);
        }
    }

    std::string status() const {
        if (analysis) {
            if (end != GameEnd::None) return std::string(endTitle(end)) + " " + endReason(end);
            return thinking || needsAnalysis ? "Thinking..." : "Looked " + std::to_string(depthReached) + " half-moves ahead";
        }
        if (end != GameEnd::None) return std::string(endTitle(end)) + " " + endReason(end);
        if (paused) return "Computer paused, press Space to go on";
        if (state().sideToMove == computer) return "The computer is thinking...";
        return isKingInCheck(state()) ? "Your move: you're in check" : "Your move";
    }
};

enum class Screen { Setup, Game, Promotion, ConfirmLeave };

int main() {
    initZobrist(); 
    initMagics();
    
    sf::RenderWindow window(sf::VideoMode(1200, 800), "My C++ Chess Engine");
    window.setFramerateLimit(60); // without it, drawing would keep a core busy that the engine can use
    Renderer renderer;
    renderer.loadAssets();

    Session session;
    Settings& settings = session.settings;
    settings.maxThreads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, MAX_THREADS);
    settings.threads = std::max(1, settings.maxThreads / 2);

    Screen screen = Screen::Setup;
    std::string message; // shown on the first screen
    int selected = -1;   // square of the picked piece
    std::vector<int> destinations;
    int promotionTo = -1;
    int scroll = 0;
    bool showResult = true;

    auto deselect = [&] { selected = -1; destinations.clear(); };
    auto legalMovesFrom = [&](int square) {
        std::vector<Move> legal;
        for (const auto& m : MoveGen::generateMoves(session.state())) {
            GameState next = session.state();
            if (m.from == square && makeMove(next, m)) legal.push_back(m);
        }
        return legal;
    };
    auto startGame = [&](const GameState& position, bool analyse) {
        session.start(position, analyse);
        deselect();
        message.clear();
        scroll = 0;
        showResult = true;
        screen = Screen::Game;
    };
    auto openMenu = [&] {
        // Only ask if there's something to lose
        const bool running = !session.moveList().empty() && (session.analysis || session.end == GameEnd::None);
        if (!running) session.cancelSearch();
        screen = running ? Screen::ConfirmLeave : Screen::Setup;
        deselect();
    };

    auto clickBoard = [&](int square) {
        if (!session.canMove()) return;
        if (selected >= 0)
            for (const auto& m : legalMovesFrom(selected))
                if (m.to == square) {
                    if (m.promotion != '.') { promotionTo = square; screen = Screen::Promotion; }
                    else { session.play(m); scroll = 0; deselect(); }
                    return;
                }
        const char piece = session.state().board.getPieceAt(static_cast<Square>(square));
        const bool own = piece != '.' && (std::isupper(piece) != 0) == (session.state().sideToMove == WHITE);
        const bool again = square == selected;
        deselect();
        if (own && !again) {
            selected = square;
            for (const auto& m : legalMovesFrom(square)) destinations.push_back(m.to);
        }
    };

    auto run = [&](Click click) {
        const int v = click.value;
        switch (click.action) {
            case Action::None: break;
            case Action::PickColor: settings.color = v; break;
            case Action::PickLevel: settings.level = v; break;
            case Action::StepLevel: settings.level = std::clamp(settings.level + v, 0, LEVEL_COUNT - 1); break;
            case Action::StepMoveTime: settings.moveTimeMs = step(MOVE_TIMES, settings.moveTimeMs, v); session.settingsChanged(); break;
            case Action::StepThreads: settings.threads = std::clamp(settings.threads + v, 1, settings.maxThreads); session.settingsChanged(); break;
            case Action::StepMemory: settings.memoryMb = step(MEMORY_SIZES, settings.memoryMb, v); break; // only on the first screen
            case Action::PickClock:
                settings.useClock = v > 0;
                if (v > 0) { settings.minutes = CLOCKS[v].minutes; settings.increment = CLOCKS[v].increment; }
                break;
            case Action::StepMinutes: settings.minutes = step(MINUTES, settings.minutes, v); break;
            case Action::StepIncrement: settings.increment = step(INCREMENTS, settings.increment, v); break;
            case Action::StartGame: startGame(GameState(), false); break;
            case Action::PlayAgain: startGame(GameState(), false); break;
            case Action::StartAnalysis: startGame(GameState(), true); break;
            case Action::LoadPosition: {
                const std::string fen = sf::Clipboard::getString().toAnsiString();
                if (GameState::isValidFEN(fen)) {
                    GameState position;
                    position.loadFEN(fen);
                    startGame(position, true);
                } else message = "There's no valid chess position (FEN) in the clipboard. Copy one first.";
                break;
            }
            case Action::Undo: session.stepMoves(-1); scroll = 0; showResult = true; deselect(); break;
            case Action::Redo: session.stepMoves(1); scroll = 0; deselect(); break;
            case Action::Flip: session.flipped = !session.flipped; break;
            case Action::TogglePause: session.togglePause(); deselect(); break;
            case Action::OpenMenu: openMenu(); break;
            case Action::HideResult: showResult = false; break;
            case Action::Promote:
                for (const auto& m : legalMovesFrom(selected))
                    if (m.to == promotionTo && m.promotion == v) { session.play(m); scroll = 0; break; }
                [[fallthrough]];
            case Action::CancelPromotion: deselect(); screen = Screen::Game; break;
            case Action::LeaveGame: session.cancelSearch(); screen = Screen::Setup; break;
            case Action::StayInGame: screen = Screen::Game; break;
        }
    };

    auto keyAction = [&](sf::Keyboard::Key key) -> Click {
        if (screen == Screen::Promotion) return {key == sf::Keyboard::Escape ? Action::CancelPromotion : Action::None};
        if (screen == Screen::ConfirmLeave) {
            if (key == sf::Keyboard::Y) return {Action::LeaveGame};
            if (key == sf::Keyboard::N || key == sf::Keyboard::Escape) return {Action::StayInGame};
        }
        if (screen != Screen::Game) return {};
        switch (key) {
            case sf::Keyboard::Left: return {Action::Undo};
            case sf::Keyboard::Right: return {Action::Redo};
            case sf::Keyboard::Up: return {session.analysis ? Action::StepMoveTime : Action::StepLevel, 1};
            case sf::Keyboard::Down: return {session.analysis ? Action::StepMoveTime : Action::StepLevel, -1};
            case sf::Keyboard::Space: return {Action::TogglePause};
            case sf::Keyboard::F: return {Action::Flip};
            case sf::Keyboard::Escape: return {Action::OpenMenu};
            default: return {};
        }
    };

    sf::Clock frameClock;
    while (window.isOpen()) {
        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed) window.close();
            if (event.type == sf::Event::KeyPressed) run(keyAction(event.key.code));
            if (event.type == sf::Event::MouseWheelScrolled && screen == Screen::Game) {
                const int rows = static_cast<int>(session.moveList().size()) / 2;
                scroll = std::clamp(scroll + (event.mouseWheelScroll.delta > 0 ? 1 : -1), -rows, rows);
            }
            if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                // The window can be resized, so turn pixels into the coordinates used for drawing
                const sf::Vector2f point = window.mapPixelToCoords({event.mouseButton.x, event.mouseButton.y});
                const Click click = renderer.clickAt(point);
                if (click.action != Action::None) run(click);
                else if (screen == Screen::Game) {
                    const int square = Renderer::squareAt(point, session.flipped);
                    if (square >= 0) clickBoard(square);
                }
            }
        }
        if (!window.isOpen()) break;

        // The game goes on behind the dialogs, clocks included
        const int elapsed = frameClock.restart().asMilliseconds();
        const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
        if (screen == Screen::Setup) {
            renderer.drawSetup(window, settings, message, mouse);
        } else {
            session.update(elapsed);
            if (session.end != GameEnd::None && !session.analysis) { // it ended on time during a dialog
                deselect();
                screen = Screen::Game;
            }
            GameView view = session.view();
            view.selectedSquare = selected;
            view.destinations = destinations;
            view.scroll = scroll;
            view.showResult = showResult;
            renderer.drawGame(window, view, mouse);
            if (screen == Screen::Promotion) renderer.drawPromotion(window, session.state().sideToMove, mouse);
            if (screen == Screen::ConfirmLeave) renderer.drawConfirmLeave(window, mouse);
        }
        window.display();
    }
    return 0;
}
