#pragma once

#include "option/contract.hpp"

#include <cstddef>

namespace option {

/// Upper bound on lattice intervals, set by memory: a 4096-step trinomial tree
/// still fits comfortably in cache-friendly O(steps) storage.
constexpr std::size_t kMaxLatticeSteps = 4096;

/// Cox-Ross-Rubinstein recombining binomial tree.
double crr_price(const Contract& contract, Kind kind, Exercise exercise,
                 std::size_t steps);

/// Boyle trinomial lattice. Third branch smooths the terminal payoff, which
/// removes most of the odd/even oscillation of the binomial convergence.
double trinomial_price(const Contract& contract, Kind kind, Exercise exercise,
                       std::size_t steps);

}  // namespace option
