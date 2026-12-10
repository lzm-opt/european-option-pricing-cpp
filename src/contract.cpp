#include "option/contract.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace option {
namespace {

bool within(double value, double low, double high) {
    return std::isfinite(value) && value >= low && value <= high;
}

}  // namespace

void validate(const Contract& contract) {
    if (!within(contract.spot, 1e-8, 1e12)) {
        throw std::invalid_argument("spot must be finite and in (1e-8, 1e12]");
    }
    if (!within(contract.strike, 1e-8, 1e12)) {
        throw std::invalid_argument("strike must be finite and in (1e-8, 1e12]");
    }
    if (!within(contract.rate, -1.0, 1.0)) {
        throw std::invalid_argument("rate must be finite and in [-1, 1]");
    }
    if (!within(contract.dividend_yield, 0.0, 1.0)) {
        throw std::invalid_argument("dividend yield must be finite and in [0, 1]");
    }
    if (!within(contract.volatility, 0.0, 5.0)) {
        throw std::invalid_argument("volatility must be finite and in [0, 5]");
    }
    if (!within(contract.maturity, 0.0, 50.0)) {
        throw std::invalid_argument("maturity must be finite and in [0, 50] years");
    }
}

Kind kind_from_string(const std::string& name) {
    if (name == "call") return Kind::call;
    if (name == "put") return Kind::put;
    throw std::invalid_argument("kind must be call or put");
}

const char* kind_name(Kind kind) { return kind == Kind::call ? "call" : "put"; }

Exercise exercise_from_string(const std::string& name) {
    if (name == "european") return Exercise::european;
    if (name == "american") return Exercise::american;
    throw std::invalid_argument("exercise must be european or american");
}

const char* exercise_name(Exercise exercise) {
    return exercise == Exercise::european ? "european" : "american";
}

double discount_factor(double rate, double time) { return std::exp(-rate * time); }

double forward_price(const Contract& contract) {
    return contract.spot * std::exp((contract.rate - contract.dividend_yield) * contract.maturity);
}

double payoff(double spot, double strike, Kind kind) {
    return kind == Kind::call ? std::max(spot - strike, 0.0) : std::max(strike - spot, 0.0);
}

double exercise_value(const Contract& contract, Kind kind, double spot) {
    return payoff(spot, contract.strike, kind);
}

double deterministic_price(const Contract& contract, Kind kind) {
    return discount_factor(contract.rate, contract.maturity) *
           payoff(forward_price(contract), contract.strike, kind);
}

}  // namespace option
