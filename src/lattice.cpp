#include "option/lattice.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace option {
namespace {

void check_steps(std::size_t steps) {
    if (steps == 0 || steps > kMaxLatticeSteps) {
        throw std::invalid_argument("lattice steps must be between 1 and 4096");
    }
}

double deterministic_price(const Contract& contract, Kind kind) {
    return discount_factor(contract.rate, contract.maturity) *
           payoff(forward_price(contract), contract.strike, kind);
}

}  // namespace

double crr_price(const Contract& contract, Kind kind, Exercise exercise, std::size_t steps) {
    validate(contract);
    check_steps(steps);
    if (contract.volatility == 0.0 || contract.maturity == 0.0) {
        return deterministic_price(contract, kind);
    }
    const double dt = contract.maturity / static_cast<double>(steps);
    const double log_step = contract.volatility * std::sqrt(dt);
    const double up = std::exp(log_step);
    const double down = std::exp(-log_step);
    const double up_probability =
        (std::exp((contract.rate - contract.dividend_yield) * dt) - down) / (up - down);
    if (!(up_probability >= 0.0 && up_probability <= 1.0)) {
        throw std::invalid_argument("CRR probability fell outside [0,1]; use fewer steps");
    }
    const double discount = discount_factor(contract.rate, dt);

    std::vector<double> values(steps + 1);
    const double ratio = std::exp(2.0 * log_step);
    double spot = contract.spot * std::exp(-static_cast<double>(steps) * log_step);
    for (std::size_t node = 0; node <= steps; ++node) {
        values[node] = payoff(spot, contract.strike, kind);
        spot *= ratio;
    }
    for (std::size_t level = steps; level-- > 0;) {
        spot = contract.spot * std::exp(-static_cast<double>(level) * log_step);
        for (std::size_t node = 0; node <= level; ++node) {
            double value = discount * (up_probability * values[node + 1] +
                                       (1.0 - up_probability) * values[node]);
            if (exercise == Exercise::american) {
                value = std::max(value, exercise_value(contract, kind, spot));
            }
            values[node] = value;
            spot *= ratio;
        }
    }
    return values[0];
}

double trinomial_price(const Contract& contract, Kind kind, Exercise exercise, std::size_t steps) {
    validate(contract);
    check_steps(steps);
    if (contract.volatility == 0.0 || contract.maturity == 0.0) {
        return deterministic_price(contract, kind);
    }
    const double dt = contract.maturity / static_cast<double>(steps);
    const double log_step = contract.volatility * std::sqrt(2.0 * dt);
    const double half = std::exp(0.5 * log_step);
    const double drift = std::exp((contract.rate - contract.dividend_yield) * dt / 2.0);
    const double span = half - 1.0 / half;
    const double up_probability = std::pow((drift - 1.0 / half) / span, 2.0);
    const double down_probability = std::pow((half - drift) / span, 2.0);
    const double middle_probability = 1.0 - up_probability - down_probability;
    if (!(up_probability >= 0.0 && middle_probability >= 0.0 && down_probability >= 0.0)) {
        throw std::invalid_argument("trinomial probabilities fell outside [0,1]; use fewer steps");
    }
    const double discount = discount_factor(contract.rate, dt);

    const std::size_t width = 2 * steps + 1;
    std::vector<double> next(width);
    std::vector<double> current(width);
    const double ratio = std::exp(log_step);
    double spot = contract.spot * std::exp(-static_cast<double>(steps) * log_step);
    for (std::size_t index = 0; index < width; ++index) {
        next[index] = payoff(spot, contract.strike, kind);
        spot *= ratio;
    }
    for (std::size_t level = steps; level-- > 0;) {
        spot = contract.spot * std::exp(-static_cast<double>(level) * log_step);
        for (std::size_t index = 0; index <= 2 * level; ++index) {
            double value = discount * (up_probability * next[index + 2] +
                                       middle_probability * next[index + 1] +
                                       down_probability * next[index]);
            if (exercise == Exercise::american) {
                value = std::max(value, exercise_value(contract, kind, spot));
            }
            current[index] = value;
            spot *= ratio;
        }
        std::swap(current, next);
    }
    return next[0];
}

}  // namespace option
