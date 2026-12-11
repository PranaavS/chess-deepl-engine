#include "evolution.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    EvolutionConfig config;
    config.population_size = 30;
    config.generations = 10;
    config.max_plies = 120;
    std::string out_path;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next_val = [&](const char* flag) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << flag << '\n';
                std::exit(1);
            }
            return argv[++i];
        };
        if (arg == "--pop") {
            config.population_size = std::stoul(next_val("--pop"));
        } else if (arg == "--gens") {
            config.generations = std::stoul(next_val("--gens"));
        } else if (arg == "--max-plies") {
            config.max_plies = static_cast<unsigned int>(std::stoul(next_val("--max-plies")));
        } else if (arg == "--threads") {
            config.num_threads = static_cast<unsigned int>(std::stoul(next_val("--threads")));
        } else if (arg == "--seed") {
            config.seed = std::stoull(next_val("--seed"));
        } else if (arg == "--out") {
            out_path = next_val("--out");
        } else {
            std::cerr << "Usage: " << argv[0]
                      << " [--pop N] [--gens N] [--max-plies N] [--threads N] [--seed N] [--out FILE]\n";
            return 1;
        }
    }

    NeuroEvolutionTrainer trainer(config);
    std::cout << "Starting neuroevolution: pop=" << config.population_size
              << ", gens=" << config.generations
              << ", params=" << trainer.GetBestEngine().ParameterCount() << '\n';

    for (std::size_t g = 0; g < config.generations; ++g) {
        auto t0 = std::chrono::steady_clock::now();
        TournamentResult res = trainer.StepGeneration();
        auto t1 = std::chrono::steady_clock::now();
        double secs = std::chrono::duration<double>(t1 - t0).count();

        std::size_t best = res.best_engine_index;
        int total_wins = 0;
        for (std::size_t i = 0; i < res.white_wins.size(); ++i) {
            total_wins += res.white_wins[i] + res.black_wins[i];
        }
        int total_games = static_cast<int>(config.population_size * (config.population_size - 1));
        int total_draws = total_games - total_wins;

        std::cout << "Gen " << g
                  << " | best_idx=" << best
                  << " | best_wins=" << (res.white_wins[best] + res.black_wins[best])
                  << " (W:" << res.white_wins[best] << ", B:" << res.black_wins[best] << ")"
                  << " | best_score=" << res.performance_scores[best]
                  << " | decisive=" << total_wins << "/" << total_games
                  << " | draws=" << total_draws
                  << " | time=" << secs << "s\n";
    }

    if (!out_path.empty()) {
        trainer.GetBestEngine().SaveWeights(out_path);
        std::cout << "Saved best weights to " << out_path << '\n';
    }

    return 0;
}
