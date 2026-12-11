#ifndef BOARD_HPP
#define BOARD_HPP

#include "square.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

enum class GameResult { Ongoing, WhiteWin, BlackWin, Draw };

class Board {
  public:
    Board();
    Board(const std::string& fen);
    bool MakeMove(const std::string& move_string);
    void PrintBoard() const;
    void SetBoard(const std::string& fen);
    std::string ToFen() const;
    std::set<std::string> GenerateLegalMoves() const;
    bool IsValidPosition() const;

    bool IsInCheck() const;
    bool IsCheckmate() const;
    bool IsStalemate() const;
    bool IsFiftyMoveDraw() const;
    bool IsThreefoldRepetition() const;
    bool IsInsufficientMaterial() const;
    bool IsDraw() const;
    bool IsGameOver() const;
    GameResult GetGameResult() const;

    Color GetToMove() const;
    Piece GetPieceAt(unsigned int rank, unsigned int file) const;
    unsigned int GetHalfmoveClock() const;
    unsigned int GetFullmoveNumber() const;
    std::uint64_t GetHash() const;

  private:
    std::vector<std::vector<Square>> squares_;
    Color to_move_;
    std::array<bool, 4> castling_rights_{false, false, false, false};  // K, Q, k, q
    std::optional<std::pair<unsigned int, unsigned int>> en_passant_target_;
    unsigned int halfmove_clock_ = 0;
    unsigned int fullmove_number_ = 1;
    std::vector<std::uint64_t> position_history_;

    static std::uint64_t SplitMix64(std::uint64_t& state);

    struct ZobristKeys {
        std::array<std::array<std::array<std::uint64_t, 64>, 6>, 2> piece{};
        std::array<std::uint64_t, 16> castling{};
        std::array<std::uint64_t, 8> ep_file{};
        std::uint64_t side_to_move = 0;

        ZobristKeys();
    };

    static const ZobristKeys& GetZobristKeys();

    static int PieceTypeIndex(PieceType type);
    static Piece CharToPiece(char c);
    static char PieceToChar(const Piece& piece);
    static std::optional<PieceType> ParsePromotionPiece(char c);
    static std::vector<std::string> SplitRanks(const std::string& placement);
    static std::array<bool, 4> ParseCastling(const std::string& castling);
    static std::optional<std::pair<unsigned int, unsigned int>> ParseEnPassant(const std::string& en_passant);
    static unsigned int ParseNonNegativeInt(const std::string& s, const char* field_name);

    static bool IsPathClear(const std::vector<std::vector<Square>>& board,
                            unsigned int from_rank, unsigned int from_file,
                            unsigned int to_rank, unsigned int to_file);
    static bool IsSquareAttacked(const std::vector<std::vector<Square>>& board,
                                 unsigned int rank, unsigned int file,
                                 Color attacker);
    static bool IsInCheck(const std::vector<std::vector<Square>>& board, Color color);
    static bool IsValidPosition(const std::vector<std::vector<Square>>& board, Color moved_color);
    static std::string CoordsToUci(unsigned int from_rank, unsigned int from_file,
                                   unsigned int to_rank, unsigned int to_file,
                                   std::optional<PieceType> promo_type = std::nullopt);
    bool HasValidBoardState() const;
    std::uint64_t ComputeHash() const;
    bool CanCastle(bool kingside) const;
    bool IsValidEnPassantCapture(unsigned int from_rank, unsigned int to_rank, unsigned int to_file) const;
    std::optional<std::vector<std::vector<Square>>> TryBuildNextBoard(
        unsigned int from_rank, unsigned int from_file,
        unsigned int to_rank, unsigned int to_file,
        std::optional<PieceType> promo_type,
        bool is_en_passant, bool is_castling) const;
    void UpdateCastlingRights(unsigned int from_rank, unsigned int from_file,
                              unsigned int to_rank, unsigned int to_file,
                              PieceType moved_type);
};

#endif