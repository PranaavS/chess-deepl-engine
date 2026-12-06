#ifndef PIECE_HPP
#define PIECE_HPP

enum class Color { White, Black, None };

enum class PieceType { Pawn, Knight, Bishop, Rook, Queen, King, None };

struct Piece {
    Color color = Color::None;
    PieceType type = PieceType::None;

    bool isEmpty() const {
        return type == PieceType::None;
    }
};

#endif // PIECE_HPP