#ifndef SQUARE_HPP
#define SQUARE_HPP

#include <stdexcept>
#include "piece.hpp"

class Square {
  private:
  unsigned int rank_;
  unsigned int file_;
  Piece piece_;

public:
  Square(unsigned int rank, unsigned int file, Piece piece);
  Square(unsigned int rank, unsigned int file);
  void PlacePiece(Piece piece);
  Piece GetPiece() const;
  unsigned int GetRank() const;
  unsigned int GetFile() const;
};

#endif // SQUARE_HPP