#include "option/monte_carlo.hpp"

#include "option/black_scholes.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace option {
namespace {

constexpr std::size_t kBlockSamples = 2048;

struct Block {
    std::size_t count = 0;
    long double sum_x = 0.0L;
    long double sum_xx = 0.0L;
    long double sum_y = 0.0L;
    long double sum_yy = 0.0L;
    long double sum_xy = 0.0L;
};

std::uint64_t splitmix(std::uint64_t state) {
    state += 0x9E3779B97F4A7C15ULL;
    std::uint64_t value = state;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31);
}

void run_block(const Contract& contract, Kind kind, std::uint64_t seed, std::size_t samples,
               bool antithetic, Block& block) {
    std::mt19937_64 engine(seed);
    std::normal_distribution<double> normal;
    const double drift = (contract.rate - contract.dividend_yield -
                          0.5 * contract.volatility * contract.volatility) * contract.maturity;
    const double diffusion = contract.volatility * std::sqrt(contract.maturity);
    const double discount = discount_factor(contract.rate, contract.maturity);
    const int draws = antithetic ? 2 : 1;
    const long double weight = 1.0L / static_cast<long double>(draws);

    for (std::size_t sample = 0; sample < samples; ++sample) {
        const double shock = normal(engine);
        double payoff_sum = 0.0;
        double spot_sum = 0.0;
        for (int draw = 0; draw < draws; ++draw) {
            const double signed_shock = draw == 0 ? shock : -shock;
            const double terminal = contract.spot * std::exp(drift + diffusion * signed_shock);
            payoff_sum += payoff(terminal, contract.strike, kind);
            spot_sum += terminal;
        }
        const long double x =
            static_cast<long double>(discount) * static_cast<long double>(payoff_sum) * weight;
        const long double y = static_cast<long double>(spot_sum) * weight;
        block.count += 1;
        block.sum_x += x;
        block.sum_xx += x * x;
        block.sum_y += y;
        block.sum_yy += y * y;
        block.sum_xy += x * y;
    }
}

}  // namespace

MonteCarloResult monte_carlo(const Contract& contract, Kind kind,
                             const MonteCarloConfig& config) {
    validate(contract);
    if (config.paths < 2) {
        throw std::invalid_argument("monte carlo needs at least two paths");
    }
    if (config.antithetic && config.paths % 2 != 0) {
        throw std::invalid_argument("antithetic sampling needs an even path count");
    }

    const std::size_t samples = config.antithetic ? config.paths / 2 : config.paths;
    const std::size_t block_count = (samples + kBlockSamples - 1) / kBlockSamples;
    std::vector<Block> blocks(block_count);

    unsigned threads = config.threads;
    if (threads == 0) {
        threads = std::max(1u, std::thread::hardware_concurrency());
    }
    threads = static_cast<unsigned>(std::min<std::size_t>(threads, block_count));

    std::vector<std::thread> workers;
    workers.reserve(threads);
    for (unsigned worker = 0; worker < threads; ++worker) {
        workers.emplace_back([&, worker] {
            for (std::size_t index = worker; index < block_count; index += threads) {
                const std::size_t offset = index * kBlockSamples;
                const std::size_t count = std::min(kBlockSamples, samples - offset);
                run_block(contract, kind,
                          splitmix(config.seed + static_cast<std::uint64_t>(index) *
                                                   0x9E3779B97F4A7C15ULL),
                          count, config.antithetic, blocks[index]);
            }
        });
    }
    for (auto& worker : workers) {
        worker.join();
    }

    long double total = 0.0L;
    long double sum_x = 0.0L;
    long double sum_xx = 0.0L;
    long double sum_y = 0.0L;
    long double sum_yy = 0.0L;
    long double sum_xy = 0.0L;
    for (const auto& block : blocks) {
        total += static_cast<long double>(block.count);
        sum_x += block.sum_x;
        sum_xx += block.sum_xx;
        sum_y += block.sum_y;
        sum_yy += block.sum_yy;
        sum_xy += block.sum_xy;
    }

    const long double mean_x = sum_x / total;
    const long double mean_y = sum_y / total;
    long double beta = 0.0L;
    if (config.control_variate && total > 1.0L) {
        const long double variance_y = sum_yy / total - mean_y * mean_y;
        const long double covariance = sum_xy / total - mean_x * mean_y;
        if (variance_y > 0.0L) {
            beta = covariance / variance_y;
        }
    }

    const long double adjusted =
        mean_x - beta * (mean_y - static_cast<long double>(forward_price(contract)));
    long double residual = (sum_xx - 2.0L * beta * sum_xy + beta * beta * sum_yy) / total;
    const long double centred = mean_x - beta * mean_y;
    residual -= centred * centred;
    if (residual < 0.0L) {
        residual = 0.0L;
    }

    MonteCarloResult result;
    result.price = static_cast<double>(adjusted);
    result.standard_error = static_cast<double>(std::sqrt(residual / total));
    result.control_beta = static_cast<double>(beta);
    result.paths = samples * static_cast<std::size_t>(config.antithetic ? 2 : 1);
    result.threads = threads;
    return result;
}

}  // namespace option
