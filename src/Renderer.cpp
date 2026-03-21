#include "Renderer.h"
#include <iostream>

Renderer::Renderer() {}

bool Renderer::loadAssets() {
    pieceTextures['P'].loadFromFile("assets/wP.png"); pieceTextures['N'].loadFromFile("assets/wN.png");
    pieceTextures['B'].loadFromFile("assets/wB.png"); pieceTextures['R'].loadFromFile("assets/wR.png");
    pieceTextures['Q'].loadFromFile("assets/wQ.png"); pieceTextures['K'].loadFromFile("assets/wK.png");
    pieceTextures['p'].loadFromFile("assets/bP.png"); pieceTextures['n'].loadFromFile("assets/bN.png");
    pieceTextures['b'].loadFromFile("assets/bB.png"); pieceTextures['r'].loadFromFile("assets/bR.png");
    pieceTextures['q'].loadFromFile("assets/bQ.png"); pieceTextures['k'].loadFromFile("assets/bK.png");
    
    if (!font.loadFromFile("assets/font.ttf")) {
        std::cout << "WARNING: Could not load assets/font.ttf.\n";
        return false;
    }
    return true;
}

void Renderer::drawGame(sf::RenderWindow& window, const GameState& currentState, int selectedSquare,
              bool engineEnabled, int engineDepth, int gameStatus, 
              const std::string& topMovesText, const std::vector<std::string>& moveNotationHistory, 
              int currentTurn, int scrollOffset, bool boardFlipped, float currentEval, 
              const std::vector<int>& validMoves, bool isAnalysisBoard) {
                  
    window.clear(sf::Color(30, 30, 30)); 
    
    sf::Color lightSquare(238, 238, 210);
    sf::Color darkSquare(118, 150, 86);
    sf::Color highlightSquare(186, 202, 68);

    for (int rank = 0; rank < 8; rank++) {
        for (int file = 0; file < 8; file++) {
            int visualFile = boardFlipped ? 7 - file : file;
            int visualRank = boardFlipped ? rank : 7 - rank;

            sf::RectangleShape square(sf::Vector2f(SQUARE_SIZE, SQUARE_SIZE));
            square.setPosition(visualFile * SQUARE_SIZE, visualRank * SQUARE_SIZE);
            bool isLightSquare = (rank + file) % 2 != 0;
            square.setFillColor(isLightSquare ? lightSquare : darkSquare);
            if (rank * 8 + file == selectedSquare) square.setFillColor(highlightSquare); 
            window.draw(square);

            sf::Color textColor = isLightSquare ? darkSquare : lightSquare;
            if (visualRank == 7) { 
                sf::Text fileText;
                fileText.setFont(font);
                fileText.setCharacterSize(18);
                fileText.setFillColor(textColor);
                fileText.setString(std::string(1, 'a' + file));
                fileText.setPosition(visualFile * SQUARE_SIZE + 82, visualRank * SQUARE_SIZE + 75);
                window.draw(fileText);
            }
            if (visualFile == 0) { 
                sf::Text rankText;
                rankText.setFont(font);
                rankText.setCharacterSize(18);
                rankText.setFillColor(textColor);
                rankText.setString(std::string(1, '1' + rank));
                rankText.setPosition(visualFile * SQUARE_SIZE + 5, visualRank * SQUARE_SIZE + 5);
                window.draw(rankText);
            }
        }
    }

    for (int sq : validMoves) {
        int visualFile = boardFlipped ? 7 - (sq % 8) : (sq % 8);
        int visualRank = boardFlipped ? (sq / 8) : 7 - (sq / 8);
        sf::CircleShape dot(15);
        dot.setFillColor(sf::Color(0, 0, 0, 60)); 
        dot.setPosition(visualFile * SQUARE_SIZE + 35, visualRank * SQUARE_SIZE + 35);
        window.draw(dot);
    }

    for (int sq = 0; sq < 64; sq++) {
        char piece = currentState.board.getPieceAt(static_cast<Square>(sq));
        if (piece != '.') {
            sf::Sprite sprite(pieceTextures[piece]);
            float scale = (float)SQUARE_SIZE / sprite.getTexture()->getSize().x;
            sprite.setScale(scale, scale);
            sprite.setPosition((boardFlipped ? 7 - (sq % 8) : (sq % 8)) * SQUARE_SIZE, 
                               (boardFlipped ? (sq / 8) : 7 - (sq / 8)) * SQUARE_SIZE);
            window.draw(sprite);
        }
    }

    int uiOffset = isAnalysisBoard ? 45 : 15; 
    if (isAnalysisBoard) {
        int barH = 760;
        sf::RectangleShape evalBg(sf::Vector2f(20, barH));
        evalBg.setPosition(BOARD_SIZE + 10, 20);
        evalBg.setFillColor(sf::Color(40, 40, 40)); 
        window.draw(evalBg);

        float clampedEval = std::max(-8.0f, std::min(8.0f, currentEval));
        float whiteHeight = barH * (0.5f + (clampedEval / 16.0f));
        sf::RectangleShape evalFg(sf::Vector2f(20, whiteHeight));
        evalFg.setPosition(BOARD_SIZE + 10, 20 + barH - whiteHeight);
        evalFg.setFillColor(sf::Color(220, 220, 220)); 
        window.draw(evalFg);
    }

    // Dynamic UI Text
    sf::Text uiText;
    uiText.setFont(font);
    uiText.setCharacterSize(22);
    uiText.setFillColor(sf::Color::White);
    uiText.setPosition(BOARD_SIZE + uiOffset, 10);
    
    std::string menu = "=== SETTINGS ===\n";
    menu += "Mode:   " + std::string(isAnalysisBoard ? "Analysis" : "Play vs Computer") + "\n";
    menu += "Engine: " + std::string(engineEnabled ? "ON" : "OFF") + "\n";
    menu += "Depth:  " + std::to_string(engineDepth) + "\n";
    menu += "Undo / Redo: Left / Right Arrow\n\n";
    
    if (isAnalysisBoard) menu += "=== TOP 4 MOVES ===\n" + topMovesText + "\n";
    menu += "=== MOVE LIST ===";
    uiText.setString(menu);
    window.draw(uiText);

    // Dynamic Move List Placement to prevent overlapping
    int listStartY = isAnalysisBoard ? 380 : 230; 
    for (size_t i = 0; i < moveNotationHistory.size(); i += 2) {
        int yPos = listStartY + ((i / 2) * 25) - scrollOffset;
        if (yPos > (isAnalysisBoard ? 360 : 210) && yPos < WINDOW_HEIGHT - 10) {
            sf::Text moveText;
            moveText.setFont(font);
            moveText.setCharacterSize(20);
            moveText.setFillColor((int)i == currentTurn - 1 || (int)i + 1 == currentTurn - 1 ? sf::Color::Yellow : sf::Color(200, 200, 200));

            std::string line = std::to_string((i / 2) + 1) + ". " + moveNotationHistory[i];
            if (i + 1 < moveNotationHistory.size()) {
                while (line.length() < 18) line += " ";
                line += moveNotationHistory[i + 1];
            }
            moveText.setString(line);
            moveText.setPosition(BOARD_SIZE + uiOffset + 5, yPos);
            window.draw(moveText);
        }
    }

    if (gameStatus != 0) {
        sf::RectangleShape overlay(sf::Vector2f(BOARD_SIZE, WINDOW_HEIGHT));
        overlay.setFillColor(sf::Color(0, 0, 0, 150)); 
        window.draw(overlay);

        sf::Text overText;
        overText.setFont(font);
        overText.setCharacterSize(60);
        overText.setFillColor(sf::Color::Yellow);
        if (gameStatus == 1) overText.setString("WHITE WINS!");
        else if (gameStatus == 2) overText.setString("BLACK WINS!");
        else if (gameStatus == 3) overText.setString("STALEMATE!");
        overText.setPosition(BOARD_SIZE / 2 - overText.getGlobalBounds().width / 2, WINDOW_HEIGHT / 2 - 50);
        window.draw(overText);
    }
}

void Renderer::drawMenu(sf::RenderWindow& window) {
    window.clear(sf::Color(40, 40, 50)); 

    sf::Text title;
    title.setFont(font);
    title.setCharacterSize(80);
    title.setFillColor(sf::Color::White);
    title.setString("C++ CHESS ENGINE");
    title.setPosition(WINDOW_WIDTH / 2 - title.getGlobalBounds().width / 2, 100);
    window.draw(title);

    std::string labels[4] = { "1. Play as White", "2. Play as Black", "3. Analysis Board (Start Position)", "4. Load FEN from Clipboard" };

    for (int i = 0; i < 4; i++) {
        sf::RectangleShape btn(sf::Vector2f(BUTTON_WIDTH, BUTTON_HEIGHT));
        btn.setPosition(BUTTON_X, 300 + (i * 110));
        btn.setFillColor(sf::Color(70, 130, 180)); 
        btn.setOutlineThickness(2);
        btn.setOutlineColor(sf::Color::White);
        window.draw(btn);

        sf::Text btnText;
        btnText.setFont(font);
        btnText.setCharacterSize(24);
        btnText.setFillColor(sf::Color::White);
        btnText.setString(labels[i]);
        btnText.setPosition(BUTTON_X + BUTTON_WIDTH / 2 - btnText.getGlobalBounds().width / 2, 300 + (i * 110) + 25);
        window.draw(btnText);
    }
}

int Renderer::getMenuSelection(int x, int y) {
    if (x >= BUTTON_X && x <= BUTTON_X + BUTTON_WIDTH) {
        if (y >= 300 && y <= 380) return 1;
        if (y >= 410 && y <= 490) return 2;
        if (y >= 520 && y <= 600) return 3;
        if (y >= 630 && y <= 710) return 4;
    }
    return 0;
}

void Renderer::drawConfirmExit(sf::RenderWindow& window) {
    sf::RectangleShape overlay(sf::Vector2f(WINDOW_WIDTH, WINDOW_HEIGHT));
    overlay.setFillColor(sf::Color(0, 0, 0, 200)); 
    window.draw(overlay);

    sf::RectangleShape box(sf::Vector2f(400, 200));
    box.setPosition(WINDOW_WIDTH / 2 - 200, WINDOW_HEIGHT / 2 - 100);
    box.setFillColor(sf::Color(50, 50, 60));
    box.setOutlineThickness(2);
    box.setOutlineColor(sf::Color::White);
    window.draw(box);

    sf::Text text;
    text.setFont(font);
    text.setCharacterSize(24);
    text.setFillColor(sf::Color::White);
    text.setString("Exit to Menu?\n\nPress (Y) for Yes\nPress (N) for No");
    text.setPosition(WINDOW_WIDTH / 2 - 80, WINDOW_HEIGHT / 2 - 50);
    window.draw(text);
}

// NEW: Draw the Promotion Box
void Renderer::drawPromotionDialog(sf::RenderWindow& window, int sideToMove) {
    sf::RectangleShape overlay(sf::Vector2f(WINDOW_WIDTH, WINDOW_HEIGHT));
    overlay.setFillColor(sf::Color(0, 0, 0, 180)); 
    window.draw(overlay);

    sf::RectangleShape box(sf::Vector2f(400, 150));
    box.setPosition(BOARD_SIZE / 2 - 200, WINDOW_HEIGHT / 2 - 75);
    box.setFillColor(sf::Color(50, 50, 60));
    box.setOutlineThickness(2);
    box.setOutlineColor(sf::Color::White);
    window.draw(box);

    sf::Text text;
    text.setFont(font);
    text.setCharacterSize(24);
    text.setFillColor(sf::Color::White);
    text.setString("Choose Promotion:");
    text.setPosition(BOARD_SIZE / 2 - 100, WINDOW_HEIGHT / 2 - 60);
    window.draw(text);

    char pieces[4] = {'Q', 'R', 'B', 'N'};
    if (sideToMove == 1) { // BLACK side
        pieces[0] = 'q'; pieces[1] = 'r'; pieces[2] = 'b'; pieces[3] = 'n';
    }

    for (int i = 0; i < 4; i++) {
        sf::Sprite s(pieceTextures[pieces[i]]);
        float scale = 80.0f / s.getTexture()->getSize().x;
        s.setScale(scale, scale);
        s.setPosition(BOARD_SIZE / 2 - 180 + i * 90, WINDOW_HEIGHT / 2 - 20);
        window.draw(s);
    }
}

char Renderer::getPromotionSelection(int x, int y, int sideToMove) {
    if (y >= (WINDOW_HEIGHT / 2 - 20) && y <= (WINDOW_HEIGHT / 2 + 60)) {
        for (int i = 0; i < 4; i++) {
            int startX = BOARD_SIZE / 2 - 180 + i * 90;
            if (x >= startX && x <= startX + 80) {
                char pieces[4] = {'Q', 'R', 'B', 'N'};
                return (sideToMove == 1) ? std::tolower(pieces[i]) : pieces[i];
            }
        }
    }
    return '.';
}