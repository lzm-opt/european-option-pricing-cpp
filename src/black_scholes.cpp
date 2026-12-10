#include "option/black_scholes.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace option {
namespace {

constexpr double kPi = 3.14159265358979323846;

double normal_cdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }
double normal_pdf(double x) { return std::exp(-0.5 * x * x) / std::sqrt(2.0 * kPi); }

struct Coordinates {
    double d1;
    double d2;
};

Coordinates coordinates(const Contract& contract) {
    const double width = contract.volatility * std::sqrt(contract.maturity);
    const double carry = contract.rate - contract.dividend_yield;
    const double d1 = (std::log(contract.spot / contract.strike) +
                       (carry + 0.5 * contract.volatility * contract.volatility) *
                           contract.maturity) /
                      width;
    return {d1, d1 - width};
}

/// Both zero volatility and zero maturity leave the terminal spot known, so the
/// price collapses to a discounted payoff. The two limits share one formula.
double deterministic_price(const Contract& contract, Kind kind) {
    return discount_factor(contract.rate, contract.maturity) *
           payoff(forward_price(contract), contract.strike, kind);
}

}  // namespace

double black_scholes(const Contract& contract, Kind kind) {
    validate(contract);
    if (contract.volatility == 0.0 || contract.maturity == 0.0) {
        return deterministic_price(contract, kind);
    }
    const auto [d1, d2] = coordinates(contract);
    const double spot_term = contract.spot * std::exp(-contract.dividend_yield * contract.maturity);
    const double strike_term = contract.strike * discount_factor(contract.rate, contract.maturity);
    const double value = kind == Kind::call
        ? spot_term * normal_cdf(d1) - strike_term * normal_cdf(d2)
        : strike_term * normal_cdf(-d2) - spot_term * normal_cdf(-d1);
    if (!std::isfinite(value)) {
        throw std::runtime_error("Black-Scholes price is not finite");
    }
    return std::max(value, 0.0);
}

Greeks black_scholes_greeks(const Contract& contract, Kind kind) {
    validate(contract);
    Greeks result;
    const double dividend = std::exp(-contract.dividend_yield * contract.maturity);
    const double discount = discount_factor(contract.rate, contract.maturity);
    if (contract.maturity == 0.0) {
        const bool in_the_money = kind == Kind::call ? contract.spot > contract.strike
                                                     : contract.spot < contract.strike;
        result.delta = in_the_money ? (kind == Kind::call ? 1.0 : -1.0) : 0.0;
        return result;
    }
    if (contract.volatility == 0.0) {
        // No volatility: the payoff is known once the forward clears the strike.
        const bool in_the_money = kind == Kind::call ? forward_price(contract) > contract.strike
                                                     : forward_price(contract) < contract.strike;
        if (!in_the_money) return result;
        const double sign = kind == Kind::call ? 1.0 : -1.0;
        result.delta = sign * dividend;
        result.theta = sign * (contract.dividend_yield * contract.spot * dividend -
                               contract.rate * contract.strike * discount);
        result.rho = sign * contract.strike * contract.maturity * discount;
        return result;
    }
    const auto [d1, d2] = coordinates(contract);
    const double density = normal_pdf(d1);
    const double root_time = std::sqrt(contract.maturity);
    result.gamma = dividend * density / (contract.spot * contract.volatility * root_time);
    result.vega = contract.spot * dividend * density * root_time;
    const double decay = contract.spot * dividend * density * contract.volatility / (2.0 * root_time);
    if (kind == Kind::call) {
        result.delta = dividend * normal_cdf(d1);
        result.theta = -decay - contract.rate * contract.strike * discount * normal_cdf(d2) +
                       contract.dividend_yield * contract.spot * dividend * normal_cdf(d1);
        result.rho = contract.strike * contract.maturity * discount * normal_cdf(d2);
    } else {
        result.delta = -dividend * normal_cdf(-d1);
        result.theta = -decay + contract.rate * contract.strike * discount * normal_cdf(-d2) -
                       contract.dividend_yield * contract.spot * dividend * normal_cdf(-d1);
        result.rho = -contract.strike * contract.maturity * discount * normal_cdf(-d2);
    }
    return result;
}

ImpliedVolatility implied_volatility(const Contract& contract, Kind kind, double target_price,
                                     double tolerance, std::size_t max_iterations) {
    validate(contract);
    if (!(std::isfinite(target_price) && target_price > 0.0)) {
        throw std::invalid_argument("target price must be finite and positive");
    }
    if (contract.maturity == 0.0) {
        throw std::invalid_argument("implied volatility needs a positive maturity");
    }
    const double spot_term = contract.spot * std::exp(-contract.dividend_yield * contract.maturity);
    const double strike_term = contract.strike * discount_factor(contract.rate, contract.maturity);
    const double lower = payoff(spot_term, strike_term, kind);
    const double upper = kind == Kind::call ? spot_term : strike_term;
    const double slack = 1e-12 * std::max(1.0, upper);
    if (target_price < lower - slack || target_price > upper + slack) {
        throw std::invalid_argument("target price is outside the no-arbitrage bounds");
    }

    ImpliedVolatility result;
    const double scale = std::max(1.0, target_price);
    if (target_price <= lower + tolerance * scale) {
        result.converged = true;
        return result;
    }

    double low = 0.0;
    double high = 5.0;
    double guess = std::sqrt(2.0 * kPi / contract.maturity) * target_price / contract.spot;
    guess = std::clamp(guess, 1e-4, 4.0);
    for (std::size_t iteration = 0; iteration < max_iterations; ++iteration) {
        result.iterations = iteration + 1;
        Contract probe = contract;
        probe.volatility = guess;
        const double difference = black_scholes(probe, kind) - target_price;
        if (std::abs(difference) <= tolerance * scale) {
            result.volatility = guess;
            result.converged = true;
            return result;
        }
        if (difference > 0.0) {
            high = guess;
        } else {
            low = guess;
        }
        const double vega = black_scholes_greeks(probe, kind).vega;
        double next = vega > 1e-10 ? guess - difference / vega : 0.5 * (low + high);
        if (!(next > low && next < high)) {
            next = 0.5 * (low + high);
        }
        if (high - low <= 1e-13) break;
        guess = next;
    }
    return result;
}

}  // namespace option
