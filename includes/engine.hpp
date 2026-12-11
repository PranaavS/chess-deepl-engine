#ifndef ENGINE_HPP
#define ENGINE_HPP

#include "board.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

struct SparseBoardInput {
    std::array<std::uint16_t, 32> indices{};
    std::uint8_t count = 0;
};

class Engine {
  public:
    static constexpr std::size_t kInputSize = 768;

    Engine();
    explicit Engine(std::mt19937& rng, std::vector<std::size_t> topology = {kInputSize, 64, 32, 1});
    ~Engine() = default;

    static SparseBoardInput ExtractActiveIndices(const Board& board);
    static std::array<float, kInputSize> EncodeBoard(const Board& board);

    float evaluate(const Board& board) const;
    float EvaluateSparse(const SparseBoardInput& input) const;

    std::string ChooseMove(const Board& board) const;
    std::string ChooseMove(const Board& board, std::mt19937* tie_break_rng) const;

    void InitializeRandom(std::mt19937& rng);
    void Mutate(float mutation_rate, float sigma, std::mt19937& rng);

    const std::vector<std::size_t>& GetTopology() const;
    const std::vector<float>& GetWeights() const;
    void SetWeights(const std::vector<float>& weights);
    std::size_t ParameterCount() const;

    void SaveWeights(const std::string& filepath) const;
    void LoadWeights(const std::string& filepath);

  private:
    std::vector<std::size_t> topology_;
    std::vector<float> weights_;

    static int PiecePlaneIndex(Piece piece, Color perspective);
    static std::size_t ComputeParameterCount(const std::vector<std::size_t>& topology);
    static void ValidateTopology(const std::vector<std::size_t>& topology);
};

#endif  // ENGINE_HPP
