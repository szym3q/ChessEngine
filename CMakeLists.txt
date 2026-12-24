cmake_minimum_required(VERSION 3.20)
project(ChessEngine)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -march=native -Wall -Wextra")

include_directories(include)

set(CORE_SOURCES 
    src/Board.cpp
    src/MoveGen.cpp
    src/utils.cpp
    src/Evaluation.cpp
    src/Game.cpp
    src/GameState.cpp
    src/uci.cpp
    src/Search.cpp
    src/Thinking.cpp
    src/GameEnd.cpp
    src/Magics.cpp
)

# Testing Executable
add_executable(ChessEngine src/main.cpp ${CORE_SOURCES})

# Analysis Executable
add_executable(AnalyzePosition src/analyze_main.cpp ${CORE_SOURCES})

#GUI
find_package(SFML 2 COMPONENTS graphics window system REQUIRED)

add_executable(ChessGUI src/gui_main.cpp src/Renderer.cpp ${CORE_SOURCES})
target_link_libraries(ChessGUI sfml-graphics sfml-window sfml-system)
file(COPY assets DESTINATION ${CMAKE_CURRENT_BINARY_DIR})