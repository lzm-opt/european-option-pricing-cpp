#pragma once

#include "option/contract.hpp"

#include <cstddef>

namespace option {

/// Sensitivity bundle. Vega and rho are per unit of volatility and rate, so a
/// one percentage point move is vega / 100.
struct Greeks {
    double delta = 0.0;
    double gamma = 0.0;
    double vega = 0.0;
    double theta = 0.0;  ///< per year
    double rho = 0.0;
};

/// European Black-Scholes price. Zero volatility or zero maturity returns the
/// discounted deterministic payoff instead of a formula limit.
double black_scholes(const Contract& contract, Kind kind);

/// Analytic sensitivities of the European price.
Greeks black_scholes_greeks(const Contract& contract, Kind kind);

struct ImpliedVolatility {
    double volatility = 0.0;
    std::size_t iterations = 0;
    bool converged = false;
};

/// Invert the Black-Scholes price. Newton steps on vega with a bisection bracket
/// as a fallback, so low-vega contracts still converge. Throws when the target
/// lies outside the no-arbitrage bounds.
ImpliedVolatility implied_volatility(const Contract& contract, Kind kind,
                                     double target_price, double tolerance = 1e-9,
                                     std::size_t max_iterations = 100);

}  // namespace option
