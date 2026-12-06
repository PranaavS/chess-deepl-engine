#include "square.hpp"

Square::Square(unsigned int rank, unsigned int file, Piece piece) : rank_(rank), file_(file), piece_(piece) {
    if (rank < 1 || rank > 8 || file < 1 || file > 8) {
        throw std::invalid_argument("Rank and file must be between 1 and 8");
    }
}

Square::Square(unsigned int rank, unsigned int file)
    : Square(rank, file, Piece{Color::None, PieceType::None}) {}

void Square::PlacePiece(Piece piece) {
    piece_ = piece;
}

Piece Square::GetPiece() const {
    return piece_;
}

unsigned int Square::GetRank() const {
    return rank_;
}

unsigned int Square::GetFile() const {
    return file_;
}