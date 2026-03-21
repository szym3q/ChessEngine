#pragma once
#include <SFML/Graphics.hpp>
#include "GameState.h"
#include <map>
#include <vector>
#include <string>

class Renderer {
public:
    Renderer();
    bool loadAssets();
    
    // The Menu & Overlays
    void drawMenu(sf::RenderWindow& window);
    int getMenuSelection(int x, int y);
    void drawConfirmExit(sf::RenderWindow& window);
    
    // NEW: Promotion UI
    void drawPromotionDialog(sf::RenderWindow& window, int sideToMove);
    char getPromotionSelection(int x, int y, int sideToMove);

    // The Game 
    void drawGame(sf::RenderWindow& window, const GameState& currentState, int selectedSquare,
                  bool engineEnabled, int engineDepth, int gameStatus, 
                  const std::string& topMovesText, 
                  const std::vector<std::string>& moveNotationHistory, 
                  int currentTurn, int scrollOffset, bool boardFlipped, float currentEval,
                  const std::vector<int>& validMoves, bool isAnalysisBoard); 

private:
    std::map<char, sf::Texture> pieceTextures;
    sf::Font font;
    
    const int SQUARE_SIZE = 100;
    const int BOARD_SIZE = 800;
    const int WINDOW_WIDTH = 1200;
    const int WINDOW_HEIGHT = 800;
    
    const int BUTTON_WIDTH = 400;
    const int BUTTON_HEIGHT = 80;
    const int BUTTON_X = 400; 
};