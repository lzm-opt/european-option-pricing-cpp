#pragma once

#include "option/contract.hpp"

#include <cstddef>
#include <cstdint>

namespace option {

struct MonteCarloConfig {
    std::size_t paths = 262144;   ///< must be even when antithetic is on
    std::uint64_t seed = 20261028;
    unsigned threads = 0;         ///< 0 -> hardware concurrency
    bool antithetic = true;
    bool control_variate = true;  ///< uses the analytic Black-Scholes price
};

struct MonteCarloResult {
    double price = 0.0;
    double standard_error = 0.0;
    double control_beta = 0.0;
    std::size_t paths = 0;
    unsigned threads = 1;
};

/// Terminal-value Monte Carlo for European options. Paths are split into fixed
/// blocks and summed in index order, so results do not depend on thread count.
MonteCarloResult monte_carlo(const Contract& contract, Kind kind,
                             const MonteCarloConfig& config = {});

}  // namespace option
