#pragma once

#include <string>

namespace option {

enum class Kind { call, put };
enum class Exercise { european, american };

/// Constant-parameter Black-Scholes world: lognormal spot, continuous rate and
/// dividend yield, flat volatility.
struct Contract {
    double spot = 100.0;
    double strike = 100.0;
    double rate = 0.05;
    double dividend_yield = 0.0;
    double volatility = 0.20;
    double maturity = 1.0;
};

/// Reject contracts outside the supported domain: positive spot and strike,
/// |rate| <= 1, dividend in [0,1], volatility in [0,5], maturity in [0,50].
void validate(const Contract& contract);

Kind kind_from_string(const std::string& name);
const char* kind_name(Kind kind);
Exercise exercise_from_string(const std::string& name);
const char* exercise_name(Exercise exercise);

double discount_factor(double rate, double time);

/// S * exp((r - q) * T)
double forward_price(const Contract& contract);

double payoff(double spot, double strike, Kind kind);

/// Exercise value at an arbitrary spot, for early-exercise checks.
double exercise_value(const Contract& contract, Kind kind, double spot);

/// Price when the terminal spot is known: both the zero-volatility and the
/// zero-maturity limit collapse to the discounted payoff of the forward.
double deterministic_price(const Contract& contract, Kind kind);

}  // namespace option
