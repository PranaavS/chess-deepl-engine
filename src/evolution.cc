#include "evolution.hpp"

#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <utility>

unsigned int NeuroEvolutionTrainer::ResolveThreadCount(unsigned int requested) {
    if (requested > 0) {
        return requested;
    }
    unsigned int hw = std::thread::hardware_concurrency();
    return hw > 0 ? hw : 1;
}

void NeuroEvolutionTrainer::ParallelForRange(std::size_t total, unsigned int num_threads,
                                             const std::function<void(std::size_t, std::size_t)>& fn) {
    if (total == 0) {
        return;
    }
    unsigned int workers = std::min<unsigned int>(num_threads, static_cast<unsigned int>(total));
    if (workers <= 1) {
        fn(0, total);
        return;
    }
    std::vector<std::thread> threads;
    threads.reserve(workers);
    std::size_t chunk = total / workers;
    std::size_t remainder = total % workers;
    std::size_t begin = 0;
    for (unsigned int t = 0; t < workers; ++t) {
        std::size_t len = chunk + (t < remainder ? 1 : 0);
        std::size_t end = begin + len;
        threads.emplace_back([begin, end, &fn]() { fn(begin, end); });
        begin = end;
    }
    for (std::thread& th : threads) {
        th.join();
    }
}

std::vector<std::string> NeuroEvolutionTrainer::DefaultOpenings() {
    return {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2",
        "rnbqkbnr/ppp1pppp/8/3p4/3P4/8/PPP1PPPP/RNBQKBNR w KQkq - 0 2",
        "rnbqkbnr/pp1ppppp/8/2p5/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2",
        "rnbqkbnr/pppp1ppp/8/4p3/2P5/8/PP1PPPPP/RNBQKBNR w KQkq - 0 2",
        "rnbqkbnr/ppp1pppp/8/3p4/8/5N2/PPPPPPPP/RNBQKB1R w KQkq - 0 2"
    };
}

std::vector<float> NeuroEvolutionTrainer::EvaluateBatchCpu(const std::vector<Engine>& population,
                                                           const std::vector<BatchEvalItem>& items,
                                                           unsigned int num_threads) {
    std::vector<float> scores(items.size(), 0.0f);
    ParallelForRange(items.size(), ResolveThreadCount(num_threads), [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            scores[i] = population[items[i].engine_index].EvaluateSparse(items[i].input);
        }
    });
    return scores;
}

NeuroEvolutionTrainer::NeuroEvolutionTrainer(EvolutionConfig config, BatchEvalFn batch_eval_fn)
    : config_(std::move(config)),
      batch_eval_fn_(std::move(batch_eval_fn)),
      rng_(static_cast<std::mt19937::result_type>(config_.seed)) {
    if (config_.population_size < 2) {
        throw std::invalid_argument("Population size must be at least 2");
    }
    if (config_.elite_count > config_.population_size) {
        config_.elite_count = config_.population_size;
    }
    if (config_.smoothing_floor < 0.0) {
        throw std::invalid_argument("Smoothing floor must be non-negative");
    }
    if (config_.opening_fens.empty()) {
        config_.opening_fens = DefaultOpenings();
    }
    if (!batch_eval_fn_) {
        unsigned int threads = ResolveThreadCount(config_.num_threads);
        batch_eval_fn_ = [threads](const std::vector<Engine>& pop,
                                   const std::vector<BatchEvalItem>& items) {
            return EvaluateBatchCpu(pop, items, threads);
        };
    }

    population_.reserve(config_.population_size);
    for (std::size_t i = 0; i < config_.population_size; ++i) {
        population_.emplace_back(rng_, config_.topology);
    }
}

TournamentResult NeuroEvolutionTrainer::RunTournament() {
    const std::size_t n = population_.size();
    const unsigned int threads = ResolveThreadCount(config_.num_threads);

    const std::string& opening_fen =
        config_.opening_fens[generation_ % config_.opening_fens.size()];
    Board opening_board(opening_fen);

    std::vector<ActiveGame> games;
    games.reserve(n * (n - 1));
    for (std::size_t w = 0; w < n; ++w) {
        for (std::size_t b = 0; b < n; ++b) {
            if (w == b) {
                continue;
            }
            ActiveGame g;
            g.white_id = w;
            g.black_id = b;
            g.board = opening_board;
            g.tie_rng.seed(static_cast<std::mt19937::result_type>(
                config_.seed + generation_ * 1000003ULL + w * n + b));
            games.push_back(std::move(g));
        }
    }

    std::vector<BatchEvalItem> batch_items;
    while (true) {
        // 1. Expand all ongoing games into per-game candidate boards in parallel.
        ParallelForRange(games.size(), threads, [&](std::size_t begin, std::size_t end) {
            for (std::size_t gi = begin; gi < end; ++gi) {
                ActiveGame& g = games[gi];
                g.local_items.clear();
                g.candidate_moves.clear();
                g.batch_count = 0;

                if (g.result != GameResult::Ongoing) {
                    continue;
                }
                if (g.board.IsGameOver()) {
                    g.result = g.board.GetGameResult();
                    continue;
                }
                if (g.plies >= config_.max_plies) {
                    g.result = GameResult::Draw;
                    continue;
                }

                std::set<std::string> legal = g.board.GenerateLegalMoves();
                if (legal.empty()) {
                    g.result = g.board.GetGameResult();
                    continue;
                }

                std::size_t active_engine =
                    (g.board.GetToMove() == Color::White) ? g.white_id : g.black_id;
                g.candidate_moves.reserve(legal.size());
                g.local_items.reserve(legal.size());
                for (const std::string& move : legal) {
                    Board next = g.board;
                    if (!next.MakeMove(move)) {
                        continue;
                    }
                    g.candidate_moves.push_back(move);
                    g.local_items.push_back(BatchEvalItem{
                        Engine::ExtractActiveIndices(next), active_engine});
                }
            }
        });

        // 2. Pack all candidate boards for this ply into one contiguous batch.
        batch_items.clear();
        for (ActiveGame& g : games) {
            g.batch_offset = batch_items.size();
            g.batch_count = g.local_items.size();
            if (!g.local_items.empty()) {
                batch_items.insert(batch_items.end(), g.local_items.begin(), g.local_items.end());
            }
        }
        if (batch_items.empty()) {
            break;
        }

        // 3. Evaluate the entire ply batch (CPU threads today, CUDA kernel later).
        std::vector<float> scores = batch_eval_fn_(population_, batch_items);
        if (scores.size() != batch_items.size()) {
            throw std::runtime_error("BatchEvalFn returned wrong number of scores");
        }

        // 4. Commit the best 1-ply move (-opponent_score) for each active game.
        ParallelForRange(games.size(), threads, [&](std::size_t begin, std::size_t end) {
            for (std::size_t gi = begin; gi < end; ++gi) {
                ActiveGame& g = games[gi];
                if (g.batch_count == 0) {
                    continue;
                }
                float best_score = -std::numeric_limits<float>::infinity();
                std::vector<std::size_t> best_indices;
                for (std::size_t k = 0; k < g.batch_count; ++k) {
                    float score = -scores[g.batch_offset + k];
                    if (score > best_score) {
                        best_score = score;
                        best_indices.clear();
                        best_indices.push_back(k);
                    } else if (score == best_score) {
                        best_indices.push_back(k);
                    }
                }
                std::size_t chosen = best_indices.front();
                if (best_indices.size() > 1) {
                    std::uniform_int_distribution<std::size_t> dist(0, best_indices.size() - 1);
                    chosen = best_indices[dist(g.tie_rng)];
                }
                g.board.MakeMove(g.candidate_moves[chosen]);
                ++g.plies;
            }
        });
    }

    TournamentResult result;
    result.matrix.assign(n, std::vector<GameResult>(n, GameResult::Ongoing));
    result.white_wins.assign(n, 0);
    result.black_wins.assign(n, 0);
    result.draws.assign(n, 0);
    result.performance_scores.assign(n, config_.smoothing_floor);

    for (const ActiveGame& g : games) {
        result.matrix[g.white_id][g.black_id] = g.result;
        if (g.result == GameResult::WhiteWin) {
            ++result.white_wins[g.white_id];
        } else if (g.result == GameResult::BlackWin) {
            ++result.black_wins[g.black_id];
        } else if (g.result == GameResult::Draw) {
            ++result.draws[g.white_id];
            ++result.draws[g.black_id];
        }
    }

    double total_score = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        result.performance_scores[i] =
            static_cast<double>(result.white_wins[i] + result.black_wins[i]) + config_.smoothing_floor;
        total_score += result.performance_scores[i];
    }

    result.selection_probabilities.assign(n, 1.0 / static_cast<double>(n));
    if (total_score > 0.0) {
        for (std::size_t i = 0; i < n; ++i) {
            result.selection_probabilities[i] = result.performance_scores[i] / total_score;
        }
    }

    best_engine_index_ = 0;
    for (std::size_t i = 1; i < n; ++i) {
        if (result.performance_scores[i] > result.performance_scores[best_engine_index_]) {
            best_engine_index_ = i;
        }
    }
    result.best_engine_index = best_engine_index_;
    return result;
}

TournamentResult NeuroEvolutionTrainer::StepGeneration() {
    TournamentResult res = RunTournament();
    const std::size_t n = population_.size();

    std::vector<std::size_t> ranked(n);
    std::iota(ranked.begin(), ranked.end(), 0);
    std::stable_sort(ranked.begin(), ranked.end(), [&](std::size_t a, std::size_t b) {
        return res.performance_scores[a] > res.performance_scores[b];
    });

    std::vector<Engine> next_population;
    next_population.reserve(n);

    // Preserve top elites unchanged.
    for (std::size_t e = 0; e < config_.elite_count; ++e) {
        next_population.push_back(population_[ranked[e]]);
    }

    // Sample whole parents using performance distribution + multi-scale mutation.
    std::discrete_distribution<std::size_t> parent_dist(
        res.selection_probabilities.begin(), res.selection_probabilities.end());
    std::size_t child_count = n - config_.elite_count;
    std::size_t explore_count = static_cast<std::size_t>(
        static_cast<double>(child_count) * config_.explore_fraction);

    for (std::size_t c = 0; c < child_count; ++c) {
        std::size_t parent_idx = parent_dist(rng_);
        Engine child = population_[parent_idx];
        float sigma = (c < explore_count) ? config_.explore_sigma : config_.base_sigma;
        child.Mutate(config_.mutation_rate, sigma, rng_);
        next_population.push_back(std::move(child));
    }

    population_ = std::move(next_population);
    best_engine_index_ = 0;  // Ranked #1 elite is now at index 0.
    ++generation_;
    return res;
}

std::vector<TournamentResult> NeuroEvolutionTrainer::Run() {
    std::vector<TournamentResult> history;
    history.reserve(config_.generations);
    for (std::size_t g = 0; g < config_.generations; ++g) {
        history.push_back(StepGeneration());
    }
    return history;
}

const std::vector<Engine>& NeuroEvolutionTrainer::GetPopulation() const {
    return population_;
}

const Engine& NeuroEvolutionTrainer::GetBestEngine() const {
    return population_[best_engine_index_];
}

std::size_t NeuroEvolutionTrainer::GetGeneration() const {
    return generation_;
}

