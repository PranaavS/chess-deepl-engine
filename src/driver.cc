#include <iostream>
#include "board.hpp"

int main() {
    Board b("q7/8/3n4/2rbk1B1/7R/5K2/8/8 w - - 0 1");
    b.PrintBoard();
    std::cout << b.IsValidPosition() << std::endl;
    for (auto move : b.GenerateLegalMoves()) {
        std::cout << move << std::endl;
    }
    return 0;
}