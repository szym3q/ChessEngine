#include "Renderer.h"
#include "Thinking.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

static const float SQUARE = 100, BOARD = 800, WIDTH = 1200, HEIGHT = 800;

static const sf::Color BACKGROUND(38, 36, 33), PANEL(50, 47, 43), BUTTON(70, 66, 61), HOVER(88, 83, 77);
static const sf::Color GREEN(118, 150, 86), GREEN_HOVER(136, 170, 101), TEXT(240, 240, 236), DIM(165, 160, 152), FAINT(105, 100, 94);
static const sf::Color RED(200, 72, 56), YELLOW(247, 214, 90);
static const sf::Color LIGHT_SQUARE(238, 238, 210), DARK_SQUARE(118, 150, 86);

bool Renderer::loadAssets() {
    for (char piece : std::string("PNBRQKpnbrqk")) {
        const bool white = piece >= 'A' && piece <= 'Z';
        const char letter = white ? piece : piece - 'a' + 'A';
        sf::Texture& texture = pieceTextures[piece];
        texture.loadFromFile(std::string("assets/") + (white ? "w" : "b") + letter + ".png");
        texture.setSmooth(true);
    }
    if (!font.loadFromFile("assets/font.ttf")) {
        std::cout << "WARNING: Could not load assets/font.ttf.\n";
        return false;
    }
    return true;
}

// --- BUILDING BLOCKS ---
void Renderer::text(sf::RenderWindow& window, const std::string& string, float x, float middleY, int size, sf::Color color, Align align) {
    sf::Text t(string, font, size);
    t.setFillColor(color);
    const float width = t.getLocalBounds().width;
    if (align == Align::Center) x -= width / 2;
    if (align == Align::Right) x -= width;
    t.setPosition(std::round(x), std::round(middleY - size * 0.62f));
    window.draw(t);
}

void Renderer::words(sf::RenderWindow& window, const std::vector<std::string>& list, sf::FloatRect area, float rowHeight, int size) {
    const float space = size * 0.35f;
    float x = area.left, y = area.top + rowHeight / 2;
    for (size_t i = 0; i < list.size(); i++) {
        const float width = sf::Text(list[i], font, size).getLocalBounds().width;
        if (x > area.left && x + width > area.left + area.width) { x = area.left; y += rowHeight; }
        if (y > area.top + area.height) return;
        text(window, list[i], x, y, size, i == 0 ? TEXT : DIM);
        x += width + space;
    }
}

void Renderer::box(sf::RenderWindow& window, sf::FloatRect area, sf::Color color) {
    sf::RectangleShape shape({area.width, area.height});
    shape.setPosition(area.left, area.top);
    shape.setFillColor(color);
    window.draw(shape);
}

void Renderer::button(sf::RenderWindow& window, sf::FloatRect area, const std::string& label, Click click, sf::Vector2f mouse,
                      Style style, bool enabled, int size) {
    const bool hover = enabled && area.contains(mouse);
    const sf::Color color = !enabled ? PANEL : style == Style::Normal ? (hover ? HOVER : BUTTON) : (hover ? GREEN_HOVER : GREEN);
    box(window, area, color);
    text(window, label, area.left + area.width / 2, area.top + area.height / 2, size, enabled ? TEXT : FAINT, Align::Center);
    if (enabled) buttons.push_back({area, click});
}

void Renderer::stepper(sf::RenderWindow& window, sf::FloatRect area, const std::string& value, Action action, sf::Vector2f mouse, bool enabled) {
    const float side = area.height;
    box(window, area, PANEL);
    button(window, {area.left, area.top, side, side}, "-", {action, -1}, mouse, Style::Normal, enabled, 24);
    button(window, {area.left + area.width - side, area.top, side, side}, "+", {action, 1}, mouse, Style::Normal, enabled, 24);
    text(window, value, area.left + area.width / 2, area.top + side / 2, 20, enabled ? TEXT : FAINT, Align::Center);
}

Click Renderer::clickAt(sf::Vector2f point) const {
    for (const auto& b : buttons) if (b.area.contains(point)) return b.click;
    return {};
}

int Renderer::squareAt(sf::Vector2f point, bool flipped) {
    if (point.x < 0 || point.y < 0 || point.x >= BOARD || point.y >= BOARD) return -1;
    const int x = static_cast<int>(point.x / SQUARE), y = static_cast<int>(point.y / SQUARE);
    return flipped ? y * 8 + 7 - x : (7 - y) * 8 + x;
}

// --- FORMATTING ---
static std::string formatSeconds(int ms) {
    char s[24];
    std::snprintf(s, sizeof s, ms % 1000 ? "%.1f s" : "%.0f s", ms / 1000.0);
    return s;
}

static std::string formatClock(int ms) {
    char s[24];
    ms = std::max(0, ms);
    if (ms >= 3600000) std::snprintf(s, sizeof s, "%d:%02d:%02d", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60);
    else if (ms >= 20000) std::snprintf(s, sizeof s, "%d:%02d", ms / 60000, ms / 1000 % 60);
    else std::snprintf(s, sizeof s, "0:%02d.%d", ms / 1000, ms / 100 % 10);
    return s;
}

// How strong the computer is with these settings, in words
static std::string strengthText(const Settings& s, bool analysis) {
    const Level& level = LEVELS[s.level];
    if (!analysis && !level.fullPower) return level.strength;
    // With a clock, count on a game of 40 moves
    const bool clock = s.useClock && !analysis;
    return "~" + std::to_string(fullPowerElo(clock ? s.minutes * 60000 / 40 + s.increment * 750 : s.moveTimeMs, s.threads)) + " Elo";
}

// --- NEW GAME SCREEN ---
void Renderer::drawSetup(sf::RenderWindow& window, const Settings& s, const std::string& message, sf::Vector2f mouse) {
    buttons.clear();
    window.clear(BACKGROUND);
    text(window, "C++ CHESS ENGINE", WIDTH / 2, 62, 52, TEXT, Align::Center);

    const Level& level = LEVELS[s.level];
    const float LEFT = 110, X = 330, H = 50, GAP = 10;
    auto label = [&](const std::string& name, float y) { text(window, name, LEFT, y + H / 2, 22, TEXT); };
    auto hint = [&](const std::string& words, float x, float middleY) { text(window, words, x, middleY, 17, DIM); };
    // A row of buttons of which one is chosen
    auto choices = [&](const std::vector<std::string>& names, float y, float width, Action action, int chosen) {
        for (size_t i = 0; i < names.size(); i++)
            button(window, {X + i * (width + GAP), y, width, H}, names[i], {action, static_cast<int>(i)}, mouse,
                   static_cast<int>(i) == chosen ? Style::Chosen : Style::Normal);
    };

    label("You play", 125);
    choices({"White", "Black", "Random"}, 125, 144, Action::PickColor, s.color);

    label("Computer", 205);
    std::vector<std::string> names;
    for (const auto& l : LEVELS) names.push_back(l.name);
    choices(names, 205, 118.5f, Action::PickLevel, s.level);
    hint(level.description, X, 272);
    text(window, strengthText(s, false), X + 760, 272, 18, YELLOW, Align::Right);

    label("Clock", 305);
    std::vector<std::string> clocks;
    int preset = s.useClock ? -1 : 0;
    for (const auto& c : CLOCKS) {
        if (s.useClock && c.minutes == s.minutes && c.increment == s.increment) preset = clocks.size();
        clocks.push_back(c.name);
    }
    choices(clocks, 305, 118.5f, Action::PickClock, preset);
    if (s.useClock) {
        stepper(window, {X, 367, 200, H}, std::to_string(s.minutes) + " min", Action::StepMinutes, mouse);
        hint("each", X + 212, 392);
        stepper(window, {X + 290, 367, 200, H}, std::to_string(s.increment) + " s", Action::StepIncrement, mouse);
        hint("added after every move", X + 502, 392);
    } else {
        hint("Minutes for each player + seconds added after every move", X, 392);
    }

    label("Thinking time", 440);
    const bool usesTime = level.fullPower && !s.useClock;
    stepper(window, {X, 440, 240, H}, formatSeconds(s.moveTimeMs), Action::StepMoveTime, mouse);
    hint(usesTime ? "for each move of the computer" : s.useClock && level.fullPower ? "for analysis only: in the game the clock decides"
                                                                                  : "for analysis only: this level answers at once", X + 256, 465);

    label("CPU threads", 502);
    stepper(window, {X, 502, 240, H}, std::to_string(s.threads) + " of " + std::to_string(s.maxThreads), Action::StepThreads, mouse);
    hint(level.fullPower ? "more is stronger, but warmer and louder" : "for analysis only: this level needs just one", X + 256, 527);

    label("Memory", 564);
    stepper(window, {X, 564, 240, H}, s.memoryMb < 1024 ? std::to_string(s.memoryMb) + " MB" : std::to_string(s.memoryMb / 1024) + " GB", Action::StepMemory, mouse);
    hint(level.fullPower ? "to remember positions: more helps when it thinks for long" : "for analysis only: this level needs very little", X + 256, 589);

    button(window, {X, 640, 298, 70}, "Start game", {Action::StartGame}, mouse, Style::Main, true, 28);
    button(window, {X + 308, 640, 221, 70}, "Analysis board", {Action::StartAnalysis}, mouse);
    button(window, {X + 539, 640, 221, 70}, "Paste position", {Action::LoadPosition}, mouse);
    if (message.empty()) hint("Paste position analyses a position (FEN) you copied from another program", X, 738);
    else text(window, message, X, 738, 18, YELLOW);
}

// --- GAME SCREEN ---
void Renderer::drawBoard(sf::RenderWindow& window, const GameView& view) {
    auto place = [&](int sq) {
        const int file = sq % 8, rank = sq / 8;
        return sf::Vector2f((view.flipped ? 7 - file : file) * SQUARE, (view.flipped ? rank : 7 - rank) * SQUARE);
    };
    auto cover = [&](int sq, sf::Color color) { box(window, {place(sq), {SQUARE, SQUARE}}, color); };

    for (int sq = 0; sq < 64; sq++) {
        const bool light = (sq / 8 + sq % 8) % 2 != 0;
        cover(sq, light ? LIGHT_SQUARE : DARK_SQUARE);
    }
    if (view.lastMove) for (int sq : {view.lastMove->from, view.lastMove->to}) cover(sq, sf::Color(255, 230, 60, 110));
    if (view.checkedKing >= 0) cover(view.checkedKing, sf::Color(225, 50, 40, 150));
    if (view.selectedSquare >= 0) cover(view.selectedSquare, sf::Color(255, 235, 60, 170));

    for (int i = 0; i < 8; i++) { // coordinates along the left and bottom edge
        const int file = view.flipped ? 7 - i : i, rank = view.flipped ? i : 7 - i;
        text(window, std::string(1, 'a' + file), i * SQUARE + 92, 788, 16, i % 2 ? DARK_SQUARE : LIGHT_SQUARE, Align::Right);
        text(window, std::string(1, '1' + rank), 5, i * SQUARE + 13, 16, i % 2 ? LIGHT_SQUARE : DARK_SQUARE);
    }

    for (int sq = 0; sq < 64; sq++) {
        const char piece = view.state->board.getPieceAt(static_cast<Square>(sq));
        if (piece == '.') continue;
        sf::Sprite sprite(pieceTextures[piece]);
        const float scale = SQUARE / std::max(1u, sprite.getTexture()->getSize().x);
        sprite.setScale(scale, scale);
        sprite.setPosition(place(sq));
        window.draw(sprite);
    }
    for (int sq : view.destinations) {
        const float radius = 15;
        sf::CircleShape dot(radius);
        dot.setFillColor(sf::Color(20, 20, 20, 95));
        dot.setPosition(place(sq) + sf::Vector2f(SQUARE / 2 - radius, SQUARE / 2 - radius));
        window.draw(dot);
    }
}

void Renderer::drawPlayer(sf::RenderWindow& window, const PlayerView& player, const std::string& strength, float y) {
    const sf::FloatRect area(BOARD + 14, y, WIDTH - BOARD - 28, 56);
    box(window, area, PANEL);
    if (player.active) box(window, {area.left, y, 5, area.height}, GREEN);
    text(window, player.name, area.left + 18, strength.empty() ? y + 28 : y + 20, 20, player.active ? TEXT : DIM);
    if (!strength.empty()) text(window, strength, area.left + 18, y + 42, 15, DIM);
    if (!player.showClock) return;
    const bool low = player.timeLeftMs < 20000;
    const sf::FloatRect clock(area.left + area.width - 128, y + 6, 122, 44);
    if (player.active) box(window, clock, low ? RED : GREEN);
    text(window, formatClock(player.timeLeftMs), clock.left + 112, y + 28, 25, player.active ? TEXT : low ? RED : DIM, Align::Right);
}

void Renderer::drawMoveList(sf::RenderWindow& window, const GameView& view, sf::FloatRect area) {
    box(window, area, PANEL);
    const float rowHeight = 26;
    const int visible = static_cast<int>((area.height - 12) / rowHeight);
    const int first = view.firstMoveIsBlack; // Black's first move goes in the right column
    const int rows = (static_cast<int>(view.moves.size()) + first + 1) / 2;
    const int currentRow = std::max(0, view.currentMove - 1 + first) / 2;
    // Keep the current move in view, unless the mouse wheel moved the list
    const int top = std::clamp(currentRow - visible + 1 - view.scroll, 0, std::max(0, rows - visible));

    for (int row = top; row < std::min(rows, top + visible); row++) {
        const float y = area.top + 6 + (row - top) * rowHeight + rowHeight / 2;
        text(window, std::to_string(row + 1) + ".", area.left + 46, y, 17, FAINT, Align::Right);
        for (int column = 0; column < 2; column++) {
            const int i = row * 2 + column - first;
            if (i < 0 || i >= static_cast<int>(view.moves.size())) continue;
            const float x = area.left + 62 + column * 150;
            const bool current = i == view.currentMove - 1;
            if (current) box(window, {x - 8, y - rowHeight / 2 + 1, 140, rowHeight - 2}, HOVER);
            text(window, view.moves[i], x, y, 18, current ? TEXT : i < view.currentMove ? DIM : FAINT);
        }
    }
    if (view.moves.empty()) text(window, "No moves yet", area.left + area.width / 2, area.top + area.height / 2, 18, FAINT, Align::Center);
}

void Renderer::drawPanel(sf::RenderWindow& window, const GameView& view, sf::Vector2f mouse) {
    const Settings& s = *view.settings;
    const float X = BOARD + 14, W = WIDTH - BOARD - 28;
    float listTop = 80;

    if (view.analysis) {
        // Evaluation bar, with White's share at White's side of the board
        const sf::FloatRect bar(X, 14, 18, 310);
        const float white = bar.height * (0.5f + std::clamp(view.evaluation, -8.0f, 8.0f) / 16);
        box(window, bar, sf::Color(20, 20, 20));
        box(window, {bar.left, view.flipped ? bar.top : bar.top + bar.height - white, bar.width, white}, sf::Color(230, 230, 230));
        box(window, {X + 28, 14, W - 28, 310}, PANEL);
        text(window, "Best moves", X + 44, 36, 20, TEXT);
        for (size_t i = 0; i < view.lines.size(); i++) {
            const float y = 58 + i * 58;
            text(window, view.lines[i].score, X + 44, y + 11, 18, i == 0 ? TEXT : DIM);
            words(window, view.lines[i].moves, {X + 108, y, W - 120, 44}, 22, 16);
        }
        text(window, view.status, X + 44, 306, 16, DIM);
        text(window, strengthText(s, true), X + W - 14, 306, 16, YELLOW, Align::Right);
        listTop = 334;
    } else {
        const int top = view.flipped ? 0 : 1; // whose pieces are at the top
        for (int side : {top, top ^ 1}) {
            const PlayerView& player = view.players[side];
            drawPlayer(window, player, player.isComputer ? strengthText(s, false) : "", side == top ? 14 : 730);
        }
        text(window, view.status, X + 4, 474, 18, view.end == GameEnd::None ? DIM : YELLOW);
    }
    const float listBottom = view.analysis ? 540 : 454;
    drawMoveList(window, view, {X, listTop, W, listBottom - listTop});

    // Settings that can change during the game
    float y = view.analysis ? 552 : 496;
    auto setting = [&](const std::string& name, const std::string& value, Action action, bool enabled) {
        text(window, name, X + 4, y + 20, 18, enabled ? TEXT : FAINT);
        stepper(window, {X + 140, y, W - 140, 40}, value, action, mouse, enabled);
        y += 48;
    };
    const Level& level = LEVELS[s.level];
    if (!view.analysis) setting("Level", level.name, Action::StepLevel, true);
    const bool usesTime = view.analysis || (level.fullPower && !s.useClock);
    setting("Thinking time", usesTime ? formatSeconds(s.moveTimeMs) : level.fullPower ? "by the clock" : "not needed", Action::StepMoveTime, usesTime);
    const bool usesThreads = view.analysis || level.fullPower;
    setting("CPU threads", usesThreads ? std::to_string(s.threads) + " of " + std::to_string(s.maxThreads) : "1", Action::StepThreads, usesThreads);

    const float rowY = view.analysis ? 668 : 648, quarter = (W - 24) / 4;
    button(window, {X, rowY, quarter, 44}, "Undo", {Action::Undo}, mouse, Style::Normal, view.canUndo, 18);
    button(window, {X + quarter + 8, rowY, quarter, 44}, "Redo", {Action::Redo}, mouse, Style::Normal, view.canRedo, 18);
    button(window, {X + 2 * (quarter + 8), rowY, quarter, 44}, "Flip", {Action::Flip}, mouse, Style::Normal, true, 18);
    button(window, {X + 3 * (quarter + 8), rowY, quarter, 44}, "Menu", {Action::OpenMenu}, mouse, Style::Normal, true, 18);
    text(window, view.analysis ? "Left/Right: moves    Up/Down: time    F: flip    Esc: menu"
               : s.useClock ? "Up/Down: level    F: flip    Esc: menu"
                            : "Left/Right: undo, redo    Up/Down: level    Space: pause    F: flip", X + 4, view.analysis ? 732 : 711, 13, DIM);
}

void Renderer::drawEnd(sf::RenderWindow& window, const GameView& view, sf::Vector2f mouse) {
    // A band across the middle, so the final position stays visible above and below it
    box(window, {0, 300, BOARD, 200}, sf::Color(25, 24, 22, 225));
    text(window, endTitle(view.end), BOARD / 2, 345, 48, YELLOW, Align::Center);
    text(window, endReason(view.end), BOARD / 2, 394, 20, TEXT, Align::Center);
    button(window, {BOARD / 2 - 255, 430, 160, 46}, "Play again", {Action::PlayAgain}, mouse, Style::Main);
    button(window, {BOARD / 2 - 80, 430, 160, 46}, "Show board", {Action::HideResult}, mouse);
    button(window, {BOARD / 2 + 95, 430, 160, 46}, "Menu", {Action::OpenMenu}, mouse);
}

void Renderer::drawGame(sf::RenderWindow& window, const GameView& view, sf::Vector2f mouse) {
    buttons.clear();
    window.clear(BACKGROUND);
    drawBoard(window, view);
    drawPanel(window, view, mouse);
    if (view.end != GameEnd::None && !view.analysis && view.showResult) drawEnd(window, view, mouse);
}

// --- DIALOGS ---
void Renderer::drawPromotion(sf::RenderWindow& window, Side side, sf::Vector2f mouse) {
    buttons.clear();
    box(window, {0, 0, WIDTH, HEIGHT}, sf::Color(0, 0, 0, 150));
    const sf::FloatRect area(BOARD / 2 - 210, HEIGHT / 2 - 85, 420, 170);
    box(window, area, BACKGROUND);
    text(window, "Promote to", BOARD / 2, area.top + 30, 22, TEXT, Align::Center);
    const std::string pieces = side == WHITE ? "QRBN" : "qrbn";
    for (int i = 0; i < 4; i++) {
        const sf::FloatRect cell(area.left + 14 + i * 99, area.top + 60, 95, 95);
        button(window, cell, "", {Action::Promote, pieces[i]}, mouse);
        sf::Sprite sprite(pieceTextures[pieces[i]]);
        const float scale = cell.width / std::max(1u, sprite.getTexture()->getSize().x);
        sprite.setScale(scale, scale);
        sprite.setPosition(cell.left, cell.top);
        window.draw(sprite);
    }
    buttons.push_back({{0, 0, WIDTH, HEIGHT}, {Action::CancelPromotion}}); // anywhere else
}

void Renderer::drawConfirmLeave(sf::RenderWindow& window, sf::Vector2f mouse) {
    buttons.clear();
    box(window, {0, 0, WIDTH, HEIGHT}, sf::Color(0, 0, 0, 150));
    const sf::FloatRect area(WIDTH / 2 - 210, HEIGHT / 2 - 85, 420, 170);
    box(window, area, BACKGROUND);
    text(window, "Leave this game?", WIDTH / 2, area.top + 48, 26, TEXT, Align::Center);
    button(window, {area.left + 20, area.top + 95, 185, 52}, "Leave (Y)", {Action::LeaveGame}, mouse);
    button(window, {area.left + 215, area.top + 95, 185, 52}, "Keep playing (N)", {Action::StayInGame}, mouse, Style::Main);
}
