#include <SFML/Graphics.hpp>
#include "GameState.h"
#include "MoveGen.h"
#include "Game.h"
#include "Search.h"
#include "utils.h"
#include "Renderer.h"
#include <vector>
#include <iostream>
#include <future>
#include <thread>
#include <Magics.h>

const int SQUARE_SIZE = 100;
const int BOARD_SIZE = 800;
const int UI_WIDTH = 400;

enum AppState { MENU, GAME, CONFIRM_EXIT, PROMOTION };

int main() {
    initZobrist(); 
    initMagics();
    
    sf::RenderWindow window(sf::VideoMode(BOARD_SIZE + UI_WIDTH, 800), "My C++ Chess Engine");
    Renderer renderer;
    renderer.loadAssets();

    AppState appState = MENU;
    
    std::vector<GameState> history;
    std::vector<std::string> moveNotationHistory;
    int currentTurn = 0; 
    float currentEval = 0.0f;
    MoveGen moveGen;
    
    int selectedSquare = -1;
    std::vector<int> validDestinations;
    int pendingFromSq = -1;
    int pendingToSq = -1;
    
    bool engineEnabled = false;
    bool enginePlaysWhite = false;
    bool boardFlipped = false;    
    bool isAnalysisBoard = false; 
    bool needsAnalysis = false;   
    
    int engineDepth = 4;
    int gameStatus = 0; 
    std::string topMovesText = "Press Space to evaluate...";
    int scrollOffset = 0; 

    std::future<std::vector<AnalyzedMove>> futureMoves;
    bool isThinking = false;

    auto cancelSearch = [&]() {
        if (isThinking) {
            stopSearch = true; 
            futureMoves.wait(); 
            isThinking = false;
            stopSearch = false; 
        }
    };

    while (window.isOpen()) {
        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed) {
                cancelSearch();
                window.close();
            }

            // --- MENU STATE ---
            if (appState == MENU) {
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    
                    // FIX: Map hardware pixels to logical window coordinates!
                    sf::Vector2f mappedMouse = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
                    
                    int choice = renderer.getMenuSelection(mappedMouse.x, mappedMouse.y);
                    if (choice != 0) {
                        history.clear(); moveNotationHistory.clear();
                        currentTurn = 0; gameStatus = 0; scrollOffset = 0;
                        selectedSquare = -1; validDestinations.clear();
                        GameState startingState;

                        if (choice == 1) { engineEnabled = true; enginePlaysWhite = false; boardFlipped = false; isAnalysisBoard = false; needsAnalysis = false; } 
                        else if (choice == 2) { engineEnabled = true; enginePlaysWhite = true; boardFlipped = true; isAnalysisBoard = false; needsAnalysis = false; } 
                        else if (choice == 3) { engineEnabled = false; enginePlaysWhite = false; boardFlipped = false; isAnalysisBoard = true; needsAnalysis = true; } 
                        else if (choice == 4) { 
                            engineEnabled = false; enginePlaysWhite = false; boardFlipped = false; isAnalysisBoard = true; needsAnalysis = true;
                            std::string fen = sf::Clipboard::getString().toAnsiString();
                            if (!fen.empty()) startingState.loadFEN(fen);
                        }
                        
                        if (needsAnalysis) topMovesText = "Thinking...";
                        history.push_back(startingState);
                        appState = GAME;
                    }
                }
            } 
            // --- CONFIRM EXIT STATE ---
            else if (appState == CONFIRM_EXIT) {
                if (event.type == sf::Event::KeyPressed) {
                    if (event.key.code == sf::Keyboard::Y) {
                        cancelSearch();
                        appState = MENU;
                    }
                    else if (event.key.code == sf::Keyboard::N || event.key.code == sf::Keyboard::Escape) appState = GAME;
                }
            }
            // --- PROMOTION STATE ---
            else if (appState == PROMOTION) {
                if (event.type == sf::Event::MouseButtonPressed && event.mouseButton.button == sf::Mouse::Left) {
                    
                    sf::Vector2f mappedMouse = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
                    
                    char promoPiece = renderer.getPromotionSelection(mappedMouse.x, mappedMouse.y, history[currentTurn].sideToMove);
                    if (promoPiece != '.') {
                        auto moves = moveGen.generateMoves(history[currentTurn]);
                        for (const auto& move : moves) {
                            if (move.from == pendingFromSq && move.to == pendingToSq && move.promotion == promoPiece) {
                                GameState nextState = history[currentTurn];
                                if (makeMove(nextState, move)) {
                                    std::string notation = toAlgebraic(move, history[currentTurn].board.getPieceAt(move.from));
                                    history.resize(currentTurn + 1); moveNotationHistory.resize(currentTurn);
                                    history.push_back(nextState); moveNotationHistory.push_back(notation);
                                    currentTurn++;
                                    gameStatus = checkGameOver(nextState);
                                    if (isAnalysisBoard) { needsAnalysis = true; topMovesText = "Thinking..."; }
                                    if (currentTurn > 20) scrollOffset = (currentTurn - 20) * 15; 
                                }
                                break;
                            }
                        }
                        appState = GAME;
                    }
                }
            }
            // --- GAME STATE ---
            else if (appState == GAME) {
                if (event.type == sf::Event::MouseWheelScrolled) {
                    scrollOffset = std::max(0, scrollOffset - (int)event.mouseWheelScroll.delta * 20);
                }

                if (event.type == sf::Event::KeyPressed) {
                    if (event.key.code == sf::Keyboard::Escape) appState = CONFIRM_EXIT;
                    
                    if (event.key.code == sf::Keyboard::Space) {
                        engineEnabled = !engineEnabled;
                        if (engineEnabled && isAnalysisBoard) { cancelSearch(); needsAnalysis = true; topMovesText = "Thinking..."; }
                    }
                    if (event.key.code == sf::Keyboard::Up && engineDepth < 12) {
                        engineDepth++;
                        if (isAnalysisBoard) { cancelSearch(); needsAnalysis = true; topMovesText = "Thinking..."; }
                    }
                    if (event.key.code == sf::Keyboard::Down && engineDepth > 1) {
                        engineDepth--;
                        if (isAnalysisBoard) { cancelSearch(); needsAnalysis = true; topMovesText = "Thinking..."; }
                    }
                    
                    if (event.key.code == sf::Keyboard::Left && currentTurn > 0) {
                        cancelSearch();
                        currentTurn--;
                        gameStatus = checkGameOver(history[currentTurn]);
                        selectedSquare = -1; validDestinations.clear();
                        if (isAnalysisBoard) { needsAnalysis = true; topMovesText = "Thinking..."; }
                    }
                    if (event.key.code == sf::Keyboard::Right && currentTurn < (int)history.size() - 1) {
                        cancelSearch();
                        currentTurn++;
                        gameStatus = checkGameOver(history[currentTurn]);
                        selectedSquare = -1; validDestinations.clear();
                        if (isAnalysisBoard) { needsAnalysis = true; topMovesText = "Thinking..."; }
                    }
                }

                if (!isThinking && gameStatus == 0 && event.type == sf::Event::MouseButtonPressed) {
                    GameState& state = history[currentTurn];
                    bool isEngineTurn = engineEnabled && !isAnalysisBoard && (state.sideToMove == (enginePlaysWhite ? WHITE : BLACK));

                    if (!isEngineTurn && event.mouseButton.button == sf::Mouse::Left) {
                        
                        // FIX: Map hardware pixels to logical window coordinates!
                        sf::Vector2f mappedMouse = window.mapPixelToCoords(sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
                        
                        if (mappedMouse.x < BOARD_SIZE) {
                            int x = mappedMouse.x / SQUARE_SIZE;
                            int y = mappedMouse.y / SQUARE_SIZE;
                            int file = boardFlipped ? 7 - x : x;
                            int rank = boardFlipped ? y : 7 - y;
                            int clickedSq = rank * 8 + file;

                            if (selectedSquare == -1) {
                                char p = state.board.getPieceAt(static_cast<Square>(clickedSq));
                                bool canSelect = (p != '.') && (isAnalysisBoard || (state.sideToMove == WHITE && std::isupper(p)) || (state.sideToMove == BLACK && std::islower(p)));
                                
                                if (canSelect) {
                                    selectedSquare = clickedSq;
                                    validDestinations.clear();
                                    auto moves = moveGen.generateMoves(state);
                                    for (const auto& m : moves) {
                                        if (m.from == selectedSquare) {
                                            GameState temp = state;
                                            if (makeMove(temp, m)) validDestinations.push_back(m.to);
                                        }
                                    }
                                }
                            } else {
                                auto moves = moveGen.generateMoves(state);
                                bool moveMade = false;
                                
                                for (const auto& move : moves) {
                                    if (move.from == selectedSquare && move.to == clickedSq) {
                                        if (move.promotion != '.') {
                                            pendingFromSq = selectedSquare; pendingToSq = clickedSq;
                                            appState = PROMOTION; moveMade = true; break; 
                                        }
                                        
                                        GameState nextState = state;
                                        if (makeMove(nextState, move)) {
                                            std::string notation = toAlgebraic(move, state.board.getPieceAt(move.from));
                                            history.resize(currentTurn + 1); moveNotationHistory.resize(currentTurn);
                                            history.push_back(nextState); moveNotationHistory.push_back(notation);
                                            currentTurn++;
                                            
                                            gameStatus = checkGameOver(nextState);
                                            if (isAnalysisBoard) { needsAnalysis = true; topMovesText = "Thinking..."; }
                                            if (currentTurn > 20) scrollOffset = (currentTurn - 20) * 15; 
                                            
                                            moveMade = true;
                                            break;
                                        }
                                    }
                                }
                                
                                if (moveMade) { selectedSquare = -1; validDestinations.clear(); } 
                                else {
                                    char p = state.board.getPieceAt(static_cast<Square>(clickedSq));
                                    bool canSelect = (p != '.') && (isAnalysisBoard || (state.sideToMove == WHITE && std::isupper(p)) || (state.sideToMove == BLACK && std::islower(p)));
                                    if (canSelect) {
                                        selectedSquare = clickedSq; validDestinations.clear();
                                        for (const auto& m : moves) {
                                            if (m.from == selectedSquare) {
                                                GameState temp = state;
                                                if (makeMove(temp, m)) validDestinations.push_back(m.to);
                                            }
                                        }
                                    } else { selectedSquare = -1; validDestinations.clear(); }
                                }
                            }
                        }
                    }
                }
            }
        }

        if (isThinking && futureMoves.valid()) {
            if (futureMoves.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                auto topMoves = futureMoves.get();
                isThinking = false;

                if (!stopSearch) { 
                    GameState& currentState = history[currentTurn];
                    // Scores are from this side's view. Remember it, because the engine's move below switches sides
                    const Side searchedSide = currentState.sideToMove;
                    bool isEngineTurn = engineEnabled && !isAnalysisBoard && (searchedSide == (enginePlaysWhite ? WHITE : BLACK));

                    if (isEngineTurn && !topMoves.empty()) {
                        GameState nextState = currentState;
                        makeMove(nextState, topMoves[0].move);
                        history.push_back(nextState);
                        moveNotationHistory.push_back(topMoves[0].notation);
                        currentTurn++;
                        gameStatus = checkGameOver(nextState);
                        if (currentTurn > 20) scrollOffset = (currentTurn - 20) * 15; 
                    } 
                    
                    if (!topMoves.empty()) {
                        int standardScore = (searchedSide == WHITE) ? topMoves[0].score : -topMoves[0].score;
                        currentEval = (std::abs(standardScore) > 90000) ? ((standardScore > 0) ? 10.0f : -10.0f) : (standardScore / 100.0f);
                        
                        topMovesText = "";
                        for (int i = 0; i < std::min(4, (int)topMoves.size()); i++) {
                            int sScore = (searchedSide == WHITE) ? topMoves[i].score : -topMoves[i].score;
                            topMovesText += std::to_string(i+1) + ": " + topMoves[i].notation + "  (";
                            if (std::abs(sScore) > 90000) topMovesText += (sScore > 0 ? "+M" : "-M");
                            else topMovesText += (sScore > 0 ? "+" : "") + formatEval(sScore / 100.0f);
                            topMovesText += ")\n";
                        }
                    } else {
                        topMovesText = "No moves available.";
                    }
                }
            }
        }

        if (appState == GAME && gameStatus == 0 && !isThinking) {
            GameState& currentState = history[currentTurn];
            bool isEngineTurn = engineEnabled && !isAnalysisBoard && (currentState.sideToMove == (enginePlaysWhite ? WHITE : BLACK));

            if (isEngineTurn || (needsAnalysis && isAnalysisBoard)) {
                stopSearch = false; 
                clearTT();          

                // Tell the search which positions were already played, so it can avoid (or aim for) repetitions
                gamePly = 0;
                for (int i = std::max(0, currentTurn + 1 - MAX_HISTORY / 2); i <= currentTurn; i++)
                    gameHistory[gamePly++] = history[i].hash;

                futureMoves = std::async(std::launch::async, getTopMoves, currentState, engineDepth, 4); // the top 4 are shown
                isThinking = true;
                needsAnalysis = false;
                topMovesText = "Thinking... (Depth " + std::to_string(engineDepth) + ")";
            }
        }

        if (appState == MENU) {
            renderer.drawMenu(window);
            window.display();
        } 
        else if (appState != MENU) {
            GameState& currentState = history[currentTurn];
            renderer.drawGame(window, currentState, selectedSquare, engineEnabled, engineDepth, 
                              gameStatus, topMovesText, moveNotationHistory, currentTurn, scrollOffset, boardFlipped, currentEval, validDestinations, isAnalysisBoard);
            
            if (appState == PROMOTION) renderer.drawPromotionDialog(window, currentState.sideToMove);
            if (appState == CONFIRM_EXIT) renderer.drawConfirmExit(window);
            
            window.display(); 
        }
    }
    return 0;
}