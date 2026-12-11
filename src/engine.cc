#include "engine.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

int Engine::PiecePlaneIndex(Piece piece, Color perspective) {
    if (piece.isEmpty() || (piece.color != Color::White && piece.color != Color::Black)) {
        return -1;
    }
    int type_offset = -1;
    switch (piece.type) {
        case PieceType::Pawn: type_offset = 0; break;
        case PieceType::Knight: type_offset = 1; break;
        case PieceType::Bishop: type_offset = 2; break;
        case PieceType::Rook: type_offset = 3; break;
        case PieceType::Queen: type_offset = 4; break;
        case PieceType::King: type_offset = 5; break;
        case PieceType::None: return -1;
    }
    int color_offset = (piece.color == perspective) ? 0 : 6;
    return color_offset + type_offset;
}

void Engine::ValidateTopology(const std::vector<std::size_t>& topology) {
    if (topology.size() < 2) {
        throw std::invalid_argument("Engine topology must have at least input and output layers");
    }
    if (topology.front() != kInputSize) {
        throw std::invalid_argument("Engine input layer must have 768 neurons");
    }
    if (topology.back() != 1) {
        throw std::invalid_argument("Engine output layer must have 1 neuron");
    }
    for (std::size_t size : topology) {
        if (size == 0) {
            throw std::invalid_argument("Engine layer sizes must be positive");
        }
    }
}

std::size_t Engine::ComputeParameterCount(const std::vector<std::size_t>& topology) {
    std::size_t total = 0;
    for (std::size_t l = 0; l + 1 < topology.size(); ++l) {
        total += topology[l] * topology[l + 1] + topology[l + 1];
    }
    return total;
}

Engine::Engine() : topology_{kInputSize, 64, 32, 1} {
    std::mt19937 rng(std::random_device{}());
    InitializeRandom(rng);
}

Engine::Engine(std::mt19937& rng, std::vector<std::size_t> topology)
    : topology_(std::move(topology)) {
    ValidateTopology(topology_);
    InitializeRandom(rng);
}

void Engine::InitializeRandom(std::mt19937& rng) {
    weights_.assign(ComputeParameterCount(topology_), 0.0f);
    std::size_t offset = 0;
    for (std::size_t l = 0; l + 1 < topology_.size(); ++l) {
        std::size_t in_size = topology_[l];
        std::size_t out_size = topology_[l + 1];
        float stddev = std::sqrt(1.0f / static_cast<float>(in_size));
        std::normal_distribution<float> dist(0.0f, stddev);
        std::size_t weight_count = in_size * out_size;
        for (std::size_t i = 0; i < weight_count; ++i) {
            weights_[offset + i] = dist(rng);
        }
        // Biases remain 0.0f
        offset += weight_count + out_size;
    }
}

SparseBoardInput Engine::ExtractActiveIndices(const Board& board) {
    SparseBoardInput input;
    Color perspective = board.GetToMove();
    if (perspective != Color::White && perspective != Color::Black) {
        perspective = Color::White;
    }

    for (unsigned int r = 1; r <= 8; ++r) {
        unsigned int r_idx = (perspective == Color::White) ? (r - 1) : (8 - r);
        for (unsigned int f = 1; f <= 8; ++f) {
            Piece p = board.GetPieceAt(r, f);
            int plane = PiecePlaneIndex(p, perspective);
            if (plane < 0) {
                continue;
            }
            unsigned int sq_idx = r_idx * 8 + (f - 1);
            if (input.count < input.indices.size()) {
                input.indices[input.count++] = static_cast<std::uint16_t>(plane * 64 + static_cast<int>(sq_idx));
            }
        }
    }
    return input;
}

std::array<float, Engine::kInputSize> Engine::EncodeBoard(const Board& board) {
    std::array<float, kInputSize> features{};
    SparseBoardInput active = ExtractActiveIndices(board);
    for (std::uint8_t i = 0; i < active.count; ++i) {
        features[active.indices[i]] = 1.0f;
    }
    return features;
}

float Engine::EvaluateSparse(const SparseBoardInput& input) const {
    std::size_t offset = 0;
    std::size_t in0 = topology_[0];
    std::size_t out0 = topology_[1];
    std::size_t w0_count = in0 * out0;

    // Layer 0 uses [in][out] layout so each active input adds a contiguous slice.
    std::vector<float> curr(out0, 0.0f);
    for (std::size_t j = 0; j < out0; ++j) {
        curr[j] = weights_[offset + w0_count + j];
    }
    for (std::uint8_t k = 0; k < input.count; ++k) {
        std::size_t idx = input.indices[k];
        const float* row = &weights_[offset + idx * out0];
        for (std::size_t j = 0; j < out0; ++j) {
            curr[j] += row[j];
        }
    }
    for (std::size_t j = 0; j < out0; ++j) {
        curr[j] = std::tanh(curr[j]);
    }
    offset += w0_count + out0;

    // Subsequent dense layers use [out][in] row-major layout.
    std::vector<float> next;
    for (std::size_t l = 1; l + 1 < topology_.size(); ++l) {
        std::size_t in_size = topology_[l];
        std::size_t out_size = topology_[l + 1];
        std::size_t w_count = in_size * out_size;
        const float* biases = &weights_[offset + w_count];

        next.assign(out_size, 0.0f);
        for (std::size_t j = 0; j < out_size; ++j) {
            const float* row = &weights_[offset + j * in_size];
            float sum = biases[j];
            for (std::size_t i = 0; i < in_size; ++i) {
                sum += row[i] * curr[i];
            }
            next[j] = std::tanh(sum);
        }
        curr.swap(next);
        offset += w_count + out_size;
    }

    return curr[0];
}

float Engine::evaluate(const Board& board) const {
    return EvaluateSparse(ExtractActiveIndices(board));
}

std::string Engine::ChooseMove(const Board& board) const {
    return ChooseMove(board, nullptr);
}

std::string Engine::ChooseMove(const Board& board, std::mt19937* tie_break_rng) const {
    std::set<std::string> legal_moves = board.GenerateLegalMoves();
    if (legal_moves.empty()) {
        return "";
    }

    float best_score = -std::numeric_limits<float>::infinity();
    std::vector<std::string> best_moves;

    for (const std::string& move : legal_moves) {
        Board next = board;
        if (!next.MakeMove(move)) {
            continue;
        }
        // Negate because evaluate(next) is from the opponent's perspective.
        float score = -1.0f * evaluate(next);
        if (score > best_score) {
            best_score = score;
            best_moves.clear();
            best_moves.push_back(move);
        } else if (score == best_score) {
            best_moves.push_back(move);
        }
    }

    if (best_moves.empty()) {
        return "";
    }
    if (tie_break_rng == nullptr || best_moves.size() == 1) {
        return best_moves.front();
    }
    std::uniform_int_distribution<std::size_t> dist(0, best_moves.size() - 1);
    return best_moves[dist(*tie_break_rng)];
}

void Engine::Mutate(float mutation_rate, float sigma, std::mt19937& rng) {
    if (mutation_rate <= 0.0f || sigma <= 0.0f) {
        return;
    }
    std::normal_distribution<float> noise_dist(0.0f, sigma);
    if (mutation_rate >= 1.0f) {
        for (float& w : weights_) {
            w += noise_dist(rng);
        }
        return;
    }
    std::uniform_real_distribution<float> prob_dist(0.0f, 1.0f);
    for (float& w : weights_) {
        if (prob_dist(rng) < mutation_rate) {
            w += noise_dist(rng);
        }
    }
}

const std::vector<std::size_t>& Engine::GetTopology() const {
    return topology_;
}

const std::vector<float>& Engine::GetWeights() const {
    return weights_;
}

void Engine::SetWeights(const std::vector<float>& weights) {
    if (weights.size() != weights_.size()) {
        throw std::invalid_argument("Weight vector size does not match Engine topology");
    }
    weights_ = weights;
}

std::size_t Engine::ParameterCount() const {
    return weights_.size();
}

void Engine::SaveWeights(const std::string& filepath) const {
    std::ofstream out(filepath);
    if (!out) {
        throw std::runtime_error("Failed to open file for saving weights: " + filepath);
    }
    out << "CHESS_NN_V1\n";
    out << topology_.size();
    for (std::size_t s : topology_) {
        out << ' ' << s;
    }
    out << '\n' << std::setprecision(9);
    for (std::size_t i = 0; i < weights_.size(); ++i) {
        if (i > 0) {
            out << ' ';
        }
        out << weights_[i];
    }
    out << '\n';
}

void Engine::LoadWeights(const std::string& filepath) {
    std::ifstream in(filepath);
    if (!in) {
        throw std::runtime_error("Failed to open file for loading weights: " + filepath);
    }
    std::string header;
    if (!(in >> header) || header != "CHESS_NN_V1") {
        throw std::invalid_argument("Invalid weight file header");
    }
    std::size_t num_layers = 0;
    if (!(in >> num_layers)) {
        throw std::invalid_argument("Invalid weight file: missing layer count");
    }
    std::vector<std::size_t> new_topology(num_layers);
    for (std::size_t i = 0; i < num_layers; ++i) {
        if (!(in >> new_topology[i])) {
            throw std::invalid_argument("Invalid weight file: truncated topology");
        }
    }
    ValidateTopology(new_topology);
    std::size_t expected = ComputeParameterCount(new_topology);
    std::vector<float> new_weights(expected);
    for (std::size_t i = 0; i < expected; ++i) {
        if (!(in >> new_weights[i])) {
            throw std::invalid_argument("Invalid weight file: truncated weights");
        }
    }
    topology_ = std::move(new_topology);
    weights_ = std::move(new_weights);
}

