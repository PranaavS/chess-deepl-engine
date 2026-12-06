#include "board.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

struct ZobristKeys {
    std::array<std::array<std::array<std::uint64_t, 64>, 6>, 2> piece{};
    std::array<std::uint64_t, 16> castling{};
    std::array<std::uint64_t, 8> ep_file{};
    std::uint64_t side_to_move = 0;

    static constexpr std::uint64_t SplitMix64(std::uint64_t& state) {
        state += 0x9E3779B97F4A7C15ULL;
        std::uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    constexpr ZobristKeys() {
        std::uint64_t seed = 0x123456789ABCDEF0ULL;
        for (auto& color_arr : piece) {
            for (auto& type_arr : color_arr) {
                for (auto& sq : type_arr) {
                    sq = SplitMix64(seed);
                }
            }
        }
        for (auto& k : castling) {
            k = SplitMix64(seed);
        }
        for (auto& k : ep_file) {
            k = SplitMix64(seed);
        }
        side_to_move = SplitMix64(seed);
    }
};

constexpr ZobristKeys kZobrist{};

int PieceTypeIndex(PieceType type) {
    switch (type) {
        case PieceType::Pawn: return 0;
        case PieceType::Knight: return 1;
        case PieceType::Bishop: return 2;
        case PieceType::Rook: return 3;
        case PieceType::Queen: return 4;
        case PieceType::King: return 5;
        case PieceType::None: return -1;
    }
    return -1;
}

}  // namespace


Piece Board::CharToPiece(char c) {
    Color color = std::isupper(static_cast<unsigned char>(c)) ? Color::White : Color::Black;
    switch (std::tolower(static_cast<unsigned char>(c))) {
        case 'p':
            return Piece{color, PieceType::Pawn};
        case 'n':
            return Piece{color, PieceType::Knight};
        case 'b':
            return Piece{color, PieceType::Bishop};
        case 'r':
            return Piece{color, PieceType::Rook};
        case 'q':
            return Piece{color, PieceType::Queen};
        case 'k':
            return Piece{color, PieceType::King};
        default:
            throw std::invalid_argument(std::string("Invalid FEN: unexpected piece character '") + c + "'");
    }
}

char Board::PieceToChar(const Piece& piece) {
    if (piece.isEmpty()) {
        return '.';
    }
    char c = '.';
    switch (piece.type) {
        case PieceType::Pawn:
            c = 'p';
            break;
        case PieceType::Knight:
            c = 'n';
            break;
        case PieceType::Bishop:
            c = 'b';
            break;
        case PieceType::Rook:
            c = 'r';
            break;
        case PieceType::Queen:
            c = 'q';
            break;
        case PieceType::King:
            c = 'k';
            break;
        case PieceType::None:
            return '.';
    }
    if (piece.color == Color::White) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return c;
}

std::optional<PieceType> Board::ParsePromotionPiece(char c) {
    switch (c) {
        case 'q':
            return PieceType::Queen;
        case 'r':
            return PieceType::Rook;
        case 'b':
            return PieceType::Bishop;
        case 'n':
            return PieceType::Knight;
        default:
            return std::nullopt;
    }
}

std::vector<std::string> Board::SplitRanks(const std::string& placement) {
    std::vector<std::string> ranks;
    std::size_t start = 0;
    while (true) {
        std::size_t slash = placement.find('/', start);
        if (slash == std::string::npos) {
            ranks.push_back(placement.substr(start));
            break;
        }
        ranks.push_back(placement.substr(start, slash - start));
        start = slash + 1;
    }
    if (ranks.size() != 8) {
        throw std::invalid_argument("Invalid FEN: piece placement must have 8 ranks");
    }
    return ranks;
}

std::array<bool, 4> Board::ParseCastling(const std::string& castling) {
    std::array<bool, 4> rights{false, false, false, false};
    if (castling == "-") {
        return rights;
    }
    if (castling.empty() || castling.size() > 4) {
        throw std::invalid_argument("Invalid FEN: invalid castling availability");
    }
    for (char c : castling) {
        int idx = -1;
        switch (c) {
            case 'K': idx = 0; break;
            case 'Q': idx = 1; break;
            case 'k': idx = 2; break;
            case 'q': idx = 3; break;
            default:
                throw std::invalid_argument("Invalid FEN: invalid castling character");
        }
        if (rights[idx]) {
            throw std::invalid_argument("Invalid FEN: duplicate castling character");
        }
        rights[idx] = true;
    }
    return rights;
}

std::optional<std::pair<unsigned int, unsigned int>> Board::ParseEnPassant(const std::string& en_passant) {
    if (en_passant == "-") {
        return std::nullopt;
    }
    if (en_passant.size() != 2 ||
        en_passant[0] < 'a' || en_passant[0] > 'h' ||
        (en_passant[1] != '3' && en_passant[1] != '6')) {
        throw std::invalid_argument("Invalid FEN: invalid en passant square");
    }
    unsigned int rank = static_cast<unsigned int>(en_passant[1] - '0');
    unsigned int file = static_cast<unsigned int>(en_passant[0] - 'a' + 1);
    return std::make_pair(rank, file);
}

unsigned int Board::ParseNonNegativeInt(const std::string& s, const char* field_name) {
    if (s.empty()) {
        throw std::invalid_argument(std::string("Invalid FEN: empty ") + field_name);
    }
    for (char c : s) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            throw std::invalid_argument(std::string("Invalid FEN: invalid ") + field_name);
        }
    }
    try {
        std::size_t pos = 0;
        unsigned long val = std::stoul(s, &pos);
        if (pos != s.size() || val > std::numeric_limits<unsigned int>::max()) {
            throw std::invalid_argument(std::string("Invalid FEN: out-of-range ") + field_name);
        }
        return static_cast<unsigned int>(val);
    } catch (const std::invalid_argument&) {
        throw;
    } catch (const std::exception&) {
        throw std::invalid_argument(std::string("Invalid FEN: out-of-range ") + field_name);
    }
}

bool Board::IsPathClear(const std::vector<std::vector<Square>>& board,
                        unsigned int from_rank, unsigned int from_file,
                        unsigned int to_rank, unsigned int to_file) {
    int step_r = (to_rank > from_rank) ? 1 : (to_rank < from_rank ? -1 : 0);
    int step_f = (to_file > from_file) ? 1 : (to_file < from_file ? -1 : 0);

    int r = static_cast<int>(from_rank) + step_r;
    int f = static_cast<int>(from_file) + step_f;
    while (r != static_cast<int>(to_rank) || f != static_cast<int>(to_file)) {
        if (!board[r - 1][f - 1].GetPiece().isEmpty()) {
            return false;
        }
        r += step_r;
        f += step_f;
    }
    return true;
}

bool Board::IsSquareAttacked(const std::vector<std::vector<Square>>& board,
                             unsigned int rank, unsigned int file,
                             Color attacker) {
    if (attacker != Color::White && attacker != Color::Black) {
        return false;
    }
    int r = static_cast<int>(rank);
    int f = static_cast<int>(file);

    int pawn_src_rank = (attacker == Color::White) ? (r - 1) : (r + 1);
    if (pawn_src_rank >= 1 && pawn_src_rank <= 8) {
        for (int df : {-1, 1}) {
            int pf = f + df;
            if (pf >= 1 && pf <= 8) {
                Piece p = board[pawn_src_rank - 1][pf - 1].GetPiece();
                if (p.color == attacker && p.type == PieceType::Pawn) {
                    return true;
                }
            }
        }
    }

    static constexpr int kKnightOffsets[8][2] = {
        {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2},
        {1, -2},  {1, 2},  {2, -1},  {2, 1}
    };
    for (const auto& off : kKnightOffsets) {
        int nr = r + off[0];
        int nf = f + off[1];
        if (nr >= 1 && nr <= 8 && nf >= 1 && nf <= 8) {
            Piece p = board[nr - 1][nf - 1].GetPiece();
            if (p.color == attacker && p.type == PieceType::Knight) {
                return true;
            }
        }
    }

    for (int dr = -1; dr <= 1; ++dr) {
        for (int df = -1; df <= 1; ++df) {
            if (dr == 0 && df == 0) {
                continue;
            }
            int kr = r + dr;
            int kf = f + df;
            if (kr >= 1 && kr <= 8 && kf >= 1 && kf <= 8) {
                Piece p = board[kr - 1][kf - 1].GetPiece();
                if (p.color == attacker && p.type == PieceType::King) {
                    return true;
                }
            }
        }
    }

    auto has_slider_attack = [&](const int dirs[4][2], PieceType slider_type) {
        for (int i = 0; i < 4; ++i) {
            int cr = r + dirs[i][0];
            int cf = f + dirs[i][1];
            while (cr >= 1 && cr <= 8 && cf >= 1 && cf <= 8) {
                Piece p = board[cr - 1][cf - 1].GetPiece();
                if (!p.isEmpty()) {
                    if (p.color == attacker && (p.type == slider_type || p.type == PieceType::Queen)) {
                        return true;
                    }
                    break;
                }
                cr += dirs[i][0];
                cf += dirs[i][1];
            }
        }
        return false;
    };

    static constexpr int kOrthoDirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static constexpr int kDiagDirs[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
    return has_slider_attack(kOrthoDirs, PieceType::Rook) ||
           has_slider_attack(kDiagDirs, PieceType::Bishop);
}

bool Board::IsInCheck(const std::vector<std::vector<Square>>& board, Color color) {
    Color opponent = (color == Color::White) ? Color::Black : Color::White;
    for (unsigned int r = 1; r <= 8; ++r) {
        for (unsigned int f = 1; f <= 8; ++f) {
            Piece p = board[r - 1][f - 1].GetPiece();
            if (p.color == color && p.type == PieceType::King) {
                return IsSquareAttacked(board, r, f, opponent);
            }
        }
    }
    return false;
}

bool Board::IsValidPosition(const std::vector<std::vector<Square>>& board, Color moved_color) {
    if (board.size() != 8) {
        return false;
    }
    for (const auto& row : board) {
        if (row.size() != 8) {
            return false;
        }
    }
    for (unsigned int f = 0; f < 8; ++f) {
        if (board[0][f].GetPiece().type == PieceType::Pawn ||
            board[7][f].GetPiece().type == PieceType::Pawn) {
            return false;
        }
    }
    return !IsInCheck(board, moved_color);
}

void Board::UpdateCastlingRights(unsigned int from_rank, unsigned int from_file,
                                 unsigned int to_rank, unsigned int to_file,
                                 PieceType moved_type) {
    if (moved_type == PieceType::King) {
        if (to_move_ == Color::White) {
            castling_rights_[0] = false;
            castling_rights_[1] = false;
        } else {
            castling_rights_[2] = false;
            castling_rights_[3] = false;
        }
    }
    if (from_rank == 1 && from_file == 8) castling_rights_[0] = false;
    if (from_rank == 1 && from_file == 1) castling_rights_[1] = false;
    if (from_rank == 8 && from_file == 8) castling_rights_[2] = false;
    if (from_rank == 8 && from_file == 1) castling_rights_[3] = false;

    if (to_rank == 1 && to_file == 8) castling_rights_[0] = false;
    if (to_rank == 1 && to_file == 1) castling_rights_[1] = false;
    if (to_rank == 8 && to_file == 8) castling_rights_[2] = false;
    if (to_rank == 8 && to_file == 1) castling_rights_[3] = false;
}

std::string Board::CoordsToUci(unsigned int from_rank, unsigned int from_file,
                               unsigned int to_rank, unsigned int to_file,
                               std::optional<PieceType> promo_type) {
    std::string uci;
    uci.reserve(5);
    uci.push_back(static_cast<char>('a' + from_file - 1));
    uci.push_back(static_cast<char>('0' + from_rank));
    uci.push_back(static_cast<char>('a' + to_file - 1));
    uci.push_back(static_cast<char>('0' + to_rank));
    if (promo_type.has_value()) {
        switch (*promo_type) {
            case PieceType::Queen: uci.push_back('q'); break;
            case PieceType::Rook: uci.push_back('r'); break;
            case PieceType::Bishop: uci.push_back('b'); break;
            case PieceType::Knight: uci.push_back('n'); break;
            default: break;
        }
    }
    return uci;
}

bool Board::HasValidBoardState() const {
    if (squares_.size() != 8 || (to_move_ != Color::White && to_move_ != Color::Black)) {
        return false;
    }
    for (const auto& row : squares_) {
        if (row.size() != 8) {
            return false;
        }
    }
    return true;
}

std::uint64_t Board::ComputeHash() const {
    if (!HasValidBoardState()) {
        return 0;
    }
    std::uint64_t hash = 0;
    for (unsigned int r = 1; r <= 8; ++r) {
        for (unsigned int f = 1; f <= 8; ++f) {
            Piece p = squares_[r - 1][f - 1].GetPiece();
            if (p.isEmpty() || (p.color != Color::White && p.color != Color::Black)) {
                continue;
            }
            int color_idx = (p.color == Color::White) ? 0 : 1;
            int type_idx = PieceTypeIndex(p.type);
            if (type_idx >= 0) {
                unsigned int sq_idx = (r - 1) * 8 + (f - 1);
                hash ^= kZobrist.piece[color_idx][type_idx][sq_idx];
            }
        }
    }

    if (to_move_ == Color::Black) {
        hash ^= kZobrist.side_to_move;
    }

    unsigned int castling_mask = 0;
    if (castling_rights_[0]) castling_mask |= 1U;
    if (castling_rights_[1]) castling_mask |= 2U;
    if (castling_rights_[2]) castling_mask |= 4U;
    if (castling_rights_[3]) castling_mask |= 8U;
    hash ^= kZobrist.castling[castling_mask];

    if (en_passant_target_.has_value()) {
        unsigned int ep_rank = en_passant_target_->first;
        unsigned int ep_file = en_passant_target_->second;
        int src_rank = (to_move_ == Color::White)
                           ? static_cast<int>(ep_rank) - 1
                           : static_cast<int>(ep_rank) + 1;
        if (src_rank >= 1 && src_rank <= 8) {
            for (int df : {-1, 1}) {
                int src_file = static_cast<int>(ep_file) + df;
                if (src_file >= 1 && src_file <= 8) {
                    Piece p = squares_[src_rank - 1][src_file - 1].GetPiece();
                    if (p.color == to_move_ && p.type == PieceType::Pawn &&
                        IsValidEnPassantCapture(static_cast<unsigned int>(src_rank), ep_rank, ep_file) &&
                        TryBuildNextBoard(static_cast<unsigned int>(src_rank),
                                          static_cast<unsigned int>(src_file),
                                          ep_rank, ep_file, std::nullopt, true, false).has_value()) {
                        hash ^= kZobrist.ep_file[ep_file - 1];
                        break;
                    }
                }
            }
        }
    }

    return hash;
}

bool Board::CanCastle(bool kingside) const {
    unsigned int home_rank = (to_move_ == Color::White) ? 1 : 8;
    unsigned int to_file = kingside ? 7 : 3;
    int right_idx = (to_move_ == Color::White ? 0 : 2) + (kingside ? 0 : 1);
    if (!castling_rights_[right_idx]) {
        return false;
    }
    Piece king = squares_[home_rank - 1][4].GetPiece();
    if (king.color != to_move_ || king.type != PieceType::King) {
        return false;
    }
    unsigned int rook_file = kingside ? 8 : 1;
    Piece rook = squares_[home_rank - 1][rook_file - 1].GetPiece();
    if (rook.color != to_move_ || rook.type != PieceType::Rook) {
        return false;
    }
    if (!IsPathClear(squares_, home_rank, 5, home_rank, rook_file)) {
        return false;
    }
    Color opponent = (to_move_ == Color::White) ? Color::Black : Color::White;
    unsigned int step_file = kingside ? 6 : 4;
    return !IsSquareAttacked(squares_, home_rank, 5, opponent) &&
           !IsSquareAttacked(squares_, home_rank, step_file, opponent) &&
           !IsSquareAttacked(squares_, home_rank, to_file, opponent);
}

bool Board::IsValidEnPassantCapture(unsigned int from_rank, unsigned int to_rank, unsigned int to_file) const {
    if (!en_passant_target_.has_value() ||
        en_passant_target_->first != to_rank ||
        en_passant_target_->second != to_file) {
        return false;
    }
    if (!squares_[to_rank - 1][to_file - 1].GetPiece().isEmpty()) {
        return false;
    }
    Piece ep_pawn = squares_[from_rank - 1][to_file - 1].GetPiece();
    return !ep_pawn.isEmpty() && ep_pawn.color != to_move_ && ep_pawn.type == PieceType::Pawn;
}

std::optional<std::vector<std::vector<Square>>> Board::TryBuildNextBoard(
    unsigned int from_rank, unsigned int from_file,
    unsigned int to_rank, unsigned int to_file,
    std::optional<PieceType> promo_type,
    bool is_en_passant, bool is_castling) const {
    std::vector<std::vector<Square>> next_squares = squares_;
    Piece placed = next_squares[from_rank - 1][from_file - 1].GetPiece();
    if (promo_type.has_value()) {
        placed.type = *promo_type;
    }
    next_squares[from_rank - 1][from_file - 1].PlacePiece(Piece{});
    next_squares[to_rank - 1][to_file - 1].PlacePiece(placed);

    if (is_en_passant) {
        next_squares[from_rank - 1][to_file - 1].PlacePiece(Piece{});
    }
    if (is_castling) {
        unsigned int rook_from_file = (to_file == 7) ? 8 : 1;
        unsigned int rook_to_file = (to_file == 7) ? 6 : 4;
        Piece rook = next_squares[from_rank - 1][rook_from_file - 1].GetPiece();
        next_squares[from_rank - 1][rook_from_file - 1].PlacePiece(Piece{});
        next_squares[from_rank - 1][rook_to_file - 1].PlacePiece(rook);
    }

    if (!IsValidPosition(next_squares, to_move_)) {
        return std::nullopt;
    }
    return next_squares;
}

Board::Board() {
    SetBoard("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

Board::Board(const std::string& fen) {
    SetBoard(fen);
}

bool Board::MakeMove(const std::string& move_string) {
    if (!HasValidBoardState()) {
        return false;
    }
    if (move_string.size() != 4 && move_string.size() != 5) {
        return false;
    }
    if (move_string[0] < 'a' || move_string[0] > 'h' ||
        move_string[1] < '1' || move_string[1] > '8' ||
        move_string[2] < 'a' || move_string[2] > 'h' ||
        move_string[3] < '1' || move_string[3] > '8') {
        return false;
    }

    unsigned int from_file = static_cast<unsigned int>(move_string[0] - 'a' + 1);
    unsigned int from_rank = static_cast<unsigned int>(move_string[1] - '0');
    unsigned int to_file = static_cast<unsigned int>(move_string[2] - 'a' + 1);
    unsigned int to_rank = static_cast<unsigned int>(move_string[3] - '0');

    if (from_rank == to_rank && from_file == to_file) {
        return false;
    }

    std::optional<PieceType> promo_type;
    if (move_string.size() == 5) {
        promo_type = ParsePromotionPiece(move_string[4]);
        if (!promo_type.has_value()) {
            return false;
        }
    }

    Piece moving = squares_[from_rank - 1][from_file - 1].GetPiece();
    Piece target = squares_[to_rank - 1][to_file - 1].GetPiece();
    if (moving.isEmpty() || moving.color != to_move_) {
        return false;
    }
    if (!target.isEmpty() && target.color == to_move_) {
        return false;
    }
    if (promo_type.has_value() && moving.type != PieceType::Pawn) {
        return false;
    }

    int dr = static_cast<int>(to_rank) - static_cast<int>(from_rank);
    int df = static_cast<int>(to_file) - static_cast<int>(from_file);
    int abs_dr = std::abs(dr);
    int abs_df = std::abs(df);

    bool is_en_passant = false;
    bool is_castling = false;
    bool is_double_pawn_push = false;
    bool is_capture = !target.isEmpty();

    switch (moving.type) {
        case PieceType::Pawn: {
            int dir = (to_move_ == Color::White) ? 1 : -1;
            unsigned int start_rank = (to_move_ == Color::White) ? 2 : 7;
            unsigned int promo_rank = (to_move_ == Color::White) ? 8 : 1;

            if (to_rank == promo_rank && !promo_type.has_value()) {
                return false;
            }
            if (to_rank != promo_rank && promo_type.has_value()) {
                return false;
            }

            if (df == 0 && dr == dir) {
                if (!target.isEmpty()) {
                    return false;
                }
            } else if (df == 0 && dr == 2 * dir) {
                if (from_rank != start_rank || !target.isEmpty()) {
                    return false;
                }
                if (!squares_[from_rank + dir - 1][from_file - 1].GetPiece().isEmpty()) {
                    return false;
                }
                is_double_pawn_push = true;
            } else if (abs_df == 1 && dr == dir) {
                if (target.isEmpty()) {
                    if (!IsValidEnPassantCapture(from_rank, to_rank, to_file)) {
                        return false;
                    }
                    is_en_passant = true;
                    is_capture = true;
                }
            } else {
                return false;
            }
            break;
        }
        case PieceType::Knight:
            if (!((abs_dr == 2 && abs_df == 1) || (abs_dr == 1 && abs_df == 2))) {
                return false;
            }
            break;
        case PieceType::Bishop:
            if (abs_dr != abs_df || !IsPathClear(squares_, from_rank, from_file, to_rank, to_file)) {
                return false;
            }
            break;
        case PieceType::Rook:
            if ((dr != 0 && df != 0) || !IsPathClear(squares_, from_rank, from_file, to_rank, to_file)) {
                return false;
            }
            break;
        case PieceType::Queen:
            if ((abs_dr != abs_df && dr != 0 && df != 0) ||
                !IsPathClear(squares_, from_rank, from_file, to_rank, to_file)) {
                return false;
            }
            break;
        case PieceType::King: {
            if (abs_dr <= 1 && abs_df <= 1) {
                break;
            }
            if (dr == 0 && abs_df == 2) {
                unsigned int home_rank = (to_move_ == Color::White) ? 1 : 8;
                bool kingside = (to_file == 7);
                if (from_rank != home_rank || from_file != 5 || !CanCastle(kingside)) {
                    return false;
                }
                is_castling = true;
                break;
            }
            return false;
        }
        case PieceType::None:
            return false;
    }

    auto next_squares = TryBuildNextBoard(from_rank, from_file, to_rank, to_file,
                                          promo_type, is_en_passant, is_castling);
    if (!next_squares.has_value()) {
        return false;
    }

    squares_ = std::move(*next_squares);
    std::array<bool, 4> prev_castling = castling_rights_;
    UpdateCastlingRights(from_rank, from_file, to_rank, to_file, moving.type);

    if (is_double_pawn_push) {
        int dir = (to_move_ == Color::White) ? 1 : -1;
        en_passant_target_ = std::make_pair(static_cast<unsigned int>(static_cast<int>(from_rank) + dir), from_file);
    } else {
        en_passant_target_ = std::nullopt;
    }

    if (moving.type == PieceType::Pawn || is_capture) {
        halfmove_clock_ = 0;
    } else {
        ++halfmove_clock_;
    }

    if (to_move_ == Color::Black) {
        ++fullmove_number_;
    }

    to_move_ = (to_move_ == Color::White) ? Color::Black : Color::White;

    if (moving.type == PieceType::Pawn || is_capture || castling_rights_ != prev_castling) {
        position_history_.clear();
    }
    position_history_.push_back(ComputeHash());
    return true;
}

void Board::SetBoard(const std::string& fen) {
    std::istringstream iss(fen);
    std::string placement;
    std::string active_color;
    if (!(iss >> placement >> active_color)) {
        throw std::invalid_argument("Invalid FEN: missing piece placement or active color");
    }

    std::vector<std::string> extra_fields;
    std::string token;
    while (iss >> token) {
        extra_fields.push_back(token);
    }
    if (extra_fields.size() > 4) {
        throw std::invalid_argument("Invalid FEN: too many fields");
    }

    std::array<bool, 4> new_castling{false, false, false, false};
    std::optional<std::pair<unsigned int, unsigned int>> new_en_passant;
    unsigned int new_halfmove = 0;
    unsigned int new_fullmove = 1;

    if (extra_fields.size() >= 1) {
        new_castling = ParseCastling(extra_fields[0]);
    }
    if (extra_fields.size() >= 2) {
        new_en_passant = ParseEnPassant(extra_fields[1]);
    }
    if (extra_fields.size() >= 3) {
        new_halfmove = ParseNonNegativeInt(extra_fields[2], "halfmove clock");
    }
    if (extra_fields.size() == 4) {
        new_fullmove = ParseNonNegativeInt(extra_fields[3], "fullmove number");
        if (new_fullmove == 0) {
            throw std::invalid_argument("Invalid FEN: fullmove number must be at least 1");
        }
    }

    Color new_to_move = Color::None;
    if (active_color == "w") {
        new_to_move = Color::White;
    } else if (active_color == "b") {
        new_to_move = Color::Black;
    } else {
        throw std::invalid_argument("Invalid FEN: active color must be 'w' or 'b'");
    }

    std::vector<std::vector<Square>> new_squares;
    new_squares.reserve(8);
    for (unsigned int r = 1; r <= 8; ++r) {
        std::vector<Square> row;
        row.reserve(8);
        for (unsigned int f = 1; f <= 8; ++f) {
            row.emplace_back(r, f);
        }
        new_squares.push_back(std::move(row));
    }

    std::vector<std::string> rank_strings = SplitRanks(placement);
    for (std::size_t r_idx = 0; r_idx < 8; ++r_idx) {
        unsigned int rank = 8 - static_cast<unsigned int>(r_idx);
        unsigned int file = 1;
        for (char c : rank_strings[r_idx]) {
            if (c >= '1' && c <= '8') {
                unsigned int empty_count = static_cast<unsigned int>(c - '0');
                if (file + empty_count - 1 > 8) {
                    throw std::invalid_argument("Invalid FEN: rank exceeds 8 files");
                }
                file += empty_count;
            } else {
                if (file > 8) {
                    throw std::invalid_argument("Invalid FEN: rank exceeds 8 files");
                }
                new_squares[rank - 1][file - 1].PlacePiece(CharToPiece(c));
                ++file;
            }
        }
        if (file != 9) {
            throw std::invalid_argument("Invalid FEN: rank does not contain 8 files");
        }
    }

    squares_ = std::move(new_squares);
    to_move_ = new_to_move;
    castling_rights_ = new_castling;
    en_passant_target_ = new_en_passant;
    halfmove_clock_ = new_halfmove;
    fullmove_number_ = new_fullmove;
    position_history_.clear();
    position_history_.push_back(ComputeHash());
}

void Board::PrintBoard() const {
    for (int r = static_cast<int>(squares_.size()) - 1; r >= 0; --r) {
        std::cout << (r + 1);
        for (const Square& sq : squares_[r]) {
            std::cout << ' ' << PieceToChar(sq.GetPiece());
        }
        std::cout << '\n';
    }
    std::cout << "  a b c d e f g h\n";
    std::cout << "Turn: " << (to_move_ == Color::White ? "White" : (to_move_ == Color::Black ? "Black" : "None")) << '\n';
}

std::string Board::ToFen() const {
    std::ostringstream oss;

    for (int r = static_cast<int>(squares_.size()) - 1; r >= 0; --r) {
        int empty_count = 0;
        for (const Square& sq : squares_[r]) {
            Piece p = sq.GetPiece();
            if (p.isEmpty()) {
                ++empty_count;
            } else {
                if (empty_count > 0) {
                    oss << empty_count;
                    empty_count = 0;
                }
                oss << PieceToChar(p);
            }
        }
        if (empty_count > 0) {
            oss << empty_count;
        }
        if (r > 0) {
            oss << '/';
        }
    }

    oss << ' ' << (to_move_ == Color::Black ? 'b' : 'w') << ' ';

    std::string castling;
    if (castling_rights_[0]) castling += 'K';
    if (castling_rights_[1]) castling += 'Q';
    if (castling_rights_[2]) castling += 'k';
    if (castling_rights_[3]) castling += 'q';
    oss << (castling.empty() ? "-" : castling) << ' ';

    if (en_passant_target_.has_value()) {
        oss << static_cast<char>('a' + en_passant_target_->second - 1)
            << static_cast<char>('0' + en_passant_target_->first);
    } else {
        oss << '-';
    }

    oss << ' ' << halfmove_clock_ << ' ' << fullmove_number_;
    return oss.str();
}

std::set<std::string> Board::GenerateLegalMoves() const {
    std::set<std::string> moves;
    if (!HasValidBoardState()) {
        return moves;
    }

    auto try_add = [&](unsigned int from_rank, unsigned int from_file,
                       unsigned int to_rank, unsigned int to_file,
                       std::optional<PieceType> promo_type,
                       bool is_en_passant, bool is_castling) {
        if (TryBuildNextBoard(from_rank, from_file, to_rank, to_file,
                              promo_type, is_en_passant, is_castling).has_value()) {
            moves.insert(CoordsToUci(from_rank, from_file, to_rank, to_file, promo_type));
        }
    };

    static constexpr PieceType kPromotions[4] = {
        PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight
    };
    static constexpr int kKnightOffsets[8][2] = {
        {-2, -1}, {-2, 1}, {-1, -2}, {-1, 2},
        {1, -2},  {1, 2},  {2, -1},  {2, 1}
    };
    static constexpr int kBishopDirs[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
    static constexpr int kRookDirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static constexpr int kQueenDirs[8][2] = {
        {-1, -1}, {-1, 1}, {1, -1}, {1, 1},
        {-1, 0},  {1, 0},  {0, -1}, {0, 1}
    };

    auto try_step = [&](unsigned int from_rank, unsigned int from_file, int nr, int nf) {
        if (nr >= 1 && nr <= 8 && nf >= 1 && nf <= 8) {
            unsigned int tr = static_cast<unsigned int>(nr);
            unsigned int tf = static_cast<unsigned int>(nf);
            Piece target = squares_[tr - 1][tf - 1].GetPiece();
            if (target.isEmpty() || target.color != to_move_) {
                try_add(from_rank, from_file, tr, tf, std::nullopt, false, false);
            }
        }
    };

    auto generate_rays = [&](unsigned int from_rank, unsigned int from_file,
                             const int dirs[][2], std::size_t num_dirs) {
        for (std::size_t i = 0; i < num_dirs; ++i) {
            int cr = static_cast<int>(from_rank) + dirs[i][0];
            int cf = static_cast<int>(from_file) + dirs[i][1];
            while (cr >= 1 && cr <= 8 && cf >= 1 && cf <= 8) {
                unsigned int tr = static_cast<unsigned int>(cr);
                unsigned int tf = static_cast<unsigned int>(cf);
                Piece target = squares_[tr - 1][tf - 1].GetPiece();
                if (target.isEmpty()) {
                    try_add(from_rank, from_file, tr, tf, std::nullopt, false, false);
                } else {
                    if (target.color != to_move_) {
                        try_add(from_rank, from_file, tr, tf, std::nullopt, false, false);
                    }
                    break;
                }
                cr += dirs[i][0];
                cf += dirs[i][1];
            }
        }
    };

    for (unsigned int r = 1; r <= 8; ++r) {
        for (unsigned int f = 1; f <= 8; ++f) {
            Piece p = squares_[r - 1][f - 1].GetPiece();
            if (p.isEmpty() || p.color != to_move_) {
                continue;
            }

            switch (p.type) {
                case PieceType::Pawn: {
                    int dir = (to_move_ == Color::White) ? 1 : -1;
                    unsigned int start_rank = (to_move_ == Color::White) ? 2 : 7;
                    unsigned int promo_rank = (to_move_ == Color::White) ? 8 : 1;
                    int next_r = static_cast<int>(r) + dir;
                    if (next_r >= 1 && next_r <= 8) {
                        unsigned int tr = static_cast<unsigned int>(next_r);
                        // Forward single push (and double push)
                        if (squares_[tr - 1][f - 1].GetPiece().isEmpty()) {
                            if (tr == promo_rank) {
                                for (PieceType promo : kPromotions) {
                                    try_add(r, f, tr, f, promo, false, false);
                                }
                            } else {
                                try_add(r, f, tr, f, std::nullopt, false, false);
                                if (r == start_rank) {
                                    unsigned int tr2 = static_cast<unsigned int>(static_cast<int>(r) + 2 * dir);
                                    if (squares_[tr2 - 1][f - 1].GetPiece().isEmpty()) {
                                        try_add(r, f, tr2, f, std::nullopt, false, false);
                                    }
                                }
                            }
                        }
                        // Diagonal captures and en passant
                        for (int df : {-1, 1}) {
                            int nf = static_cast<int>(f) + df;
                            if (nf < 1 || nf > 8) {
                                continue;
                            }
                            unsigned int tf = static_cast<unsigned int>(nf);
                            Piece target = squares_[tr - 1][tf - 1].GetPiece();
                            if (!target.isEmpty() && target.color != to_move_) {
                                if (tr == promo_rank) {
                                    for (PieceType promo : kPromotions) {
                                        try_add(r, f, tr, tf, promo, false, false);
                                    }
                                } else {
                                    try_add(r, f, tr, tf, std::nullopt, false, false);
                                }
                            } else if (IsValidEnPassantCapture(r, tr, tf)) {
                                try_add(r, f, tr, tf, std::nullopt, true, false);
                            }
                        }
                    }
                    break;
                }
                case PieceType::Knight:
                    for (const auto& off : kKnightOffsets) {
                        try_step(r, f, static_cast<int>(r) + off[0], static_cast<int>(f) + off[1]);
                    }
                    break;
                case PieceType::Bishop:
                    generate_rays(r, f, kBishopDirs, 4);
                    break;
                case PieceType::Rook:
                    generate_rays(r, f, kRookDirs, 4);
                    break;
                case PieceType::Queen:
                    generate_rays(r, f, kQueenDirs, 8);
                    break;
                case PieceType::King: {
                    for (int dr = -1; dr <= 1; ++dr) {
                        for (int df = -1; df <= 1; ++df) {
                            if (dr == 0 && df == 0) {
                                continue;
                            }
                            try_step(r, f, static_cast<int>(r) + dr, static_cast<int>(f) + df);
                        }
                    }
                    unsigned int home_rank = (to_move_ == Color::White) ? 1 : 8;
                    if (r == home_rank && f == 5) {
                        if (CanCastle(true)) {
                            try_add(r, f, home_rank, 7, std::nullopt, false, true);
                        }
                        if (CanCastle(false)) {
                            try_add(r, f, home_rank, 3, std::nullopt, false, true);
                        }
                    }
                    break;
                }
                case PieceType::None:
                    break;
            }
        }
    }

    return moves;
}

bool Board::IsValidPosition() const {
    if (!HasValidBoardState()) {
        return false;
    }

    int white_kings = 0;
    int black_kings = 0;
    int white_pawns = 0;
    int black_pawns = 0;
    int white_pieces = 0;
    int black_pieces = 0;

    for (unsigned int r = 1; r <= 8; ++r) {
        for (unsigned int f = 1; f <= 8; ++f) {
            Piece p = squares_[r - 1][f - 1].GetPiece();
            if (p.isEmpty()) {
                continue;
            }
            if (p.color == Color::White) {
                ++white_pieces;
            } else if (p.color == Color::Black) {
                ++black_pieces;
            } else {
                return false;
            }

            if (p.type == PieceType::King) {
                if (p.color == Color::White) {
                    ++white_kings;
                } else {
                    ++black_kings;
                }
            } else if (p.type == PieceType::Pawn) {
                if (r == 1 || r == 8) {
                    return false;
                }
                if (p.color == Color::White) {
                    ++white_pawns;
                } else {
                    ++black_pawns;
                }
            }
        }
    }

    if (white_kings != 1 || black_kings != 1 ||
        white_pawns > 8 || black_pawns > 8 ||
        white_pieces > 16 || black_pieces > 16) {
        return false;
    }

    Color opponent = (to_move_ == Color::White) ? Color::Black : Color::White;
    if (IsInCheck(squares_, opponent)) {
        return false;
    }

    auto has_piece = [&](unsigned int r, unsigned int f, Color c, PieceType t) {
        Piece p = squares_[r - 1][f - 1].GetPiece();
        return p.color == c && p.type == t;
    };
    auto is_empty = [&](unsigned int r, unsigned int f) {
        return squares_[r - 1][f - 1].GetPiece().isEmpty();
    };

    // Verify castling rights match king and rook home squares
    if ((castling_rights_[0] && (!has_piece(1, 5, Color::White, PieceType::King) ||
                                 !has_piece(1, 8, Color::White, PieceType::Rook))) ||
        (castling_rights_[1] && (!has_piece(1, 5, Color::White, PieceType::King) ||
                                 !has_piece(1, 1, Color::White, PieceType::Rook))) ||
        (castling_rights_[2] && (!has_piece(8, 5, Color::Black, PieceType::King) ||
                                 !has_piece(8, 8, Color::Black, PieceType::Rook))) ||
        (castling_rights_[3] && (!has_piece(8, 5, Color::Black, PieceType::King) ||
                                 !has_piece(8, 1, Color::Black, PieceType::Rook)))) {
        return false;
    }

    // Verify en passant target square matches a valid double-pawn-push state
    if (en_passant_target_.has_value()) {
        unsigned int ep_rank = en_passant_target_->first;
        unsigned int ep_file = en_passant_target_->second;
        if (ep_file < 1 || ep_file > 8) {
            return false;
        }
        if (to_move_ == Color::White) {
            if (ep_rank != 6 || !is_empty(6, ep_file) || !is_empty(7, ep_file) ||
                !has_piece(5, ep_file, Color::Black, PieceType::Pawn)) {
                return false;
            }
        } else {
            if (ep_rank != 3 || !is_empty(3, ep_file) || !is_empty(2, ep_file) ||
                !has_piece(4, ep_file, Color::White, PieceType::Pawn)) {
                return false;
            }
        }
    }

    return true;
}

bool Board::IsInCheck() const {
    if (!HasValidBoardState()) {
        return false;
    }
    return IsInCheck(squares_, to_move_);
}

bool Board::IsCheckmate() const {
    if (!HasValidBoardState()) {
        return false;
    }
    return IsInCheck() && GenerateLegalMoves().empty();
}

bool Board::IsStalemate() const {
    if (!HasValidBoardState()) {
        return false;
    }
    return !IsInCheck() && GenerateLegalMoves().empty();
}

bool Board::IsFiftyMoveDraw() const {
    return halfmove_clock_ >= 100;
}

bool Board::IsThreefoldRepetition() const {
    if (position_history_.empty()) {
        return false;
    }
    std::uint64_t current_hash = position_history_.back();
    return std::count(position_history_.begin(), position_history_.end(), current_hash) >= 3;
}

bool Board::IsInsufficientMaterial() const {
    if (!HasValidBoardState()) {
        return false;
    }
    int white_bishops = 0;
    int black_bishops = 0;
    int white_knights = 0;
    int black_knights = 0;
    int white_bishop_color = -1;
    int black_bishop_color = -1;

    for (unsigned int r = 1; r <= 8; ++r) {
        for (unsigned int f = 1; f <= 8; ++f) {
            Piece p = squares_[r - 1][f - 1].GetPiece();
            if (p.isEmpty() || p.type == PieceType::King) {
                continue;
            }
            if (p.type == PieceType::Pawn || p.type == PieceType::Rook || p.type == PieceType::Queen) {
                return false;
            }
            if (p.type == PieceType::Knight) {
                if (p.color == Color::White) {
                    ++white_knights;
                } else {
                    ++black_knights;
                }
            } else if (p.type == PieceType::Bishop) {
                int sq_color = static_cast<int>((r + f) % 2);
                if (p.color == Color::White) {
                    ++white_bishops;
                    white_bishop_color = sq_color;
                } else {
                    ++black_bishops;
                    black_bishop_color = sq_color;
                }
            }
        }
    }

    int total_minors = white_bishops + black_bishops + white_knights + black_knights;
    if (total_minors <= 1) {
        return true;
    }
    if (total_minors == 2 && white_bishops == 1 && black_bishops == 1 &&
        white_bishop_color == black_bishop_color) {
        return true;
    }
    return false;
}

bool Board::IsDraw() const {
    return IsStalemate() || IsFiftyMoveDraw() || IsThreefoldRepetition() || IsInsufficientMaterial();
}

bool Board::IsGameOver() const {
    return IsCheckmate() || IsDraw();
}

GameResult Board::GetGameResult() const {
    if (IsCheckmate()) {
        return (to_move_ == Color::White) ? GameResult::BlackWin : GameResult::WhiteWin;
    }
    if (IsDraw()) {
        return GameResult::Draw;
    }
    return GameResult::Ongoing;
}

Color Board::GetToMove() const {
    return to_move_;
}

Piece Board::GetPieceAt(unsigned int rank, unsigned int file) const {
    if (rank < 1 || rank > 8 || file < 1 || file > 8) {
        throw std::invalid_argument("Rank and file must be between 1 and 8");
    }
    return squares_[rank - 1][file - 1].GetPiece();
}

unsigned int Board::GetHalfmoveClock() const {
    return halfmove_clock_;
}

unsigned int Board::GetFullmoveNumber() const {
    return fullmove_number_;
}

std::uint64_t Board::GetHash() const {
    return position_history_.empty() ? ComputeHash() : position_history_.back();
}

