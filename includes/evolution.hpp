#ifndef EVOLUTION_HPP
#define EVOLUTION_HPP

#include "board.hpp"
#include "engine.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <string>
#include <vector>

struct BatchEvalItem {
    SparseBoardInput input;
    std::size_t engine_index = 0;
};

using BatchEvalFn = std::function<std::vector<float>(
    const std::vector<Engine>& population,
    const std::vector<BatchEvalItem>& items)>;

struct EvolutionConfig {
    std::size_t population_size = 16;
    std::size_t generations = 10;
    std::vector<std::size_t> topology = {Engine::kInputSize, 64, 32, 1};
    std::size_t elite_count = 2;
    float mutation_rate = 0.05f;
    float base_sigma = 0.03f;
    float explore_sigma = 0.10f;
    double explore_fraction = 0.25;
    double smoothing_floor = 0.1;
    unsigned int max_plies = 160;
    unsigned int num_threads = 0;
    std::uint64_t seed = 42;
    std::vector<std::string> opening_fens{};
};

struct TournamentResult {
    std::vector<std::vector<GameResult>> matrix;
    std::vector<int> white_wins;
    std::vector<int> black_wins;
    std::vector<int> draws;
    std::vector<double> performance_scores;
    std::vector<double> selection_probabilities;
    std::size_t best_engine_index = 0;
};

class NeuroEvolutionTrainer {
  public:
    explicit NeuroEvolutionTrainer(EvolutionConfig config = EvolutionConfig{},
                                   BatchEvalFn batch_eval_fn = nullptr);

    TournamentResult RunTournament();
    TournamentResult StepGeneration();
    std::vector<TournamentResult> Run();

    const std::vector<Engine>& GetPopulation() const;
    const Engine& GetBestEngine() const;
    std::size_t GetGeneration() const;

    static std::vector<float> EvaluateBatchCpu(const std::vector<Engine>& population,
                                               const std::vector<BatchEvalItem>& items,
                                               unsigned int num_threads);

  private:
    struct ActiveGame {
        std::size_t white_id = 0;
        std::size_t black_id = 0;
        Board board;
        unsigned int plies = 0;
        GameResult result = GameResult::Ongoing;
        std::vector<std::string> candidate_moves;
        std::vector<BatchEvalItem> local_items;
        std::size_t batch_offset = 0;
        std::size_t batch_count = 0;
        std::mt19937 tie_rng;
    };

    EvolutionConfig config_;
    BatchEvalFn batch_eval_fn_;
    std::vector<Engine> population_;
    std::mt19937 rng_;
    std::size_t generation_ = 0;
    std::size_t best_engine_index_ = 0;

    static unsigned int ResolveThreadCount(unsigned int requested);
    static void ParallelForRange(std::size_t total, unsigned int num_threads,
                                 const std::function<void(std::size_t, std::size_t)>& fn);
    static std::vector<std::string> DefaultOpenings();
};

#endif  // EVOLUTION_HPP

