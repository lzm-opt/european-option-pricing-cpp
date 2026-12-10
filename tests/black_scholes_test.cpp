#include "option/black_scholes.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

using option::Contract;
using option::Greeks;
using option::ImpliedVolatility;
using option::Kind;

namespace {

Contract standard() {
    Contract contract;
    contract.spot = 100.0;
    contract.strike = 100.0;
    contract.rate = 0.05;
    contract.dividend_yield = 0.0;
    contract.volatility = 0.2;
    contract.maturity = 1.0;
    return contract;
}

Contract bumped(Contract contract, double delta_spot, double delta_vol, double delta_time,
                double delta_rate) {
    contract.spot += delta_spot;
    contract.volatility += delta_vol;
    contract.maturity += delta_time;
    contract.rate += delta_rate;
    return contract;
}

}  // namespace

TEST_CASE("call and put match the standard reference") {
    const Contract contract = standard();
    CHECK(option::black_scholes(contract, Kind::call) == doctest::Approx(10.450583572185565));
    CHECK(option::black_scholes(contract, Kind::put) == doctest::Approx(5.573526022256971));
}

TEST_CASE("put-call parity holds") {
    Contract contract = standard();
    contract.dividend_yield = 0.03;
    const double call = option::black_scholes(contract, Kind::call);
    const double put = option::black_scholes(contract, Kind::put);
    const double forward_difference =
        contract.spot * std::exp(-contract.dividend_yield * contract.maturity) -
        contract.strike * std::exp(-contract.rate * contract.maturity);
    CHECK(call - put == doctest::Approx(forward_difference).epsilon(1e-12));
}

TEST_CASE("zero volatility collapses to the discounted payoff") {
    Contract contract = standard();
    contract.volatility = 0.0;
    const double discounted_spot = contract.spot * std::exp(-contract.dividend_yield * contract.maturity);
    const double discounted_strike = contract.strike * std::exp(-contract.rate * contract.maturity);
    CHECK(option::black_scholes(contract, Kind::call) ==
          doctest::Approx(std::max(discounted_spot - discounted_strike, 0.0)));
    CHECK(option::black_scholes(contract, Kind::put) ==
          doctest::Approx(std::max(discounted_strike - discounted_spot, 0.0)));
}

TEST_CASE("zero maturity returns intrinsic value") {
    Contract contract = standard();
    contract.maturity = 0.0;
    contract.spot = 120.0;
    CHECK(option::black_scholes(contract, Kind::call) == doctest::Approx(20.0));
    CHECK(option::black_scholes(contract, Kind::put) == doctest::Approx(0.0));
}

TEST_CASE("price stays inside its no-arbitrage bounds") {
    Contract contract = standard();
    for (double strike : {60.0, 90.0, 100.0, 130.0, 180.0}) {
        contract.strike = strike;
        const double upper = contract.spot * std::exp(-contract.dividend_yield * contract.maturity);
        CHECK(option::black_scholes(contract, Kind::call) >= 0.0);
        CHECK(option::black_scholes(contract, Kind::call) <= upper);
        CHECK(option::black_scholes(contract, Kind::put) >= 0.0);
        CHECK(option::black_scholes(contract, Kind::put) <=
              contract.strike * std::exp(-contract.rate * contract.maturity));
    }
}

TEST_CASE("prices grow with volatility") {
    Contract contract = standard();
    double previous = 0.0;
    for (double volatility : {0.02, 0.1, 0.2, 0.4, 0.8}) {
        contract.volatility = volatility;
        const double current = option::black_scholes(contract, Kind::call);
        CHECK(current > previous);
        previous = current;
    }
}

TEST_CASE("greeks agree with central differences") {
    const Contract contract = standard();
    const double spot_step = 0.01;
    const double vol_step = 1e-4;
    const double time_step = 1e-4;
    const double rate_step = 1e-4;
    for (Kind kind : {Kind::call, Kind::put}) {
        const Greeks analytic = option::black_scholes_greeks(contract, kind);

        const double up_spot = option::black_scholes(bumped(contract, spot_step, 0, 0, 0), kind);
        const double down_spot = option::black_scholes(bumped(contract, -spot_step, 0, 0, 0), kind);
        CHECK(analytic.delta == doctest::Approx((up_spot - down_spot) / (2 * spot_step)).epsilon(1e-6));
        CHECK(analytic.gamma ==
              doctest::Approx((up_spot - 2 * option::black_scholes(contract, kind) + down_spot) /
                              (spot_step * spot_step)).epsilon(1e-4));

        const double up_vol = option::black_scholes(bumped(contract, 0, vol_step, 0, 0), kind);
        const double down_vol = option::black_scholes(bumped(contract, 0, -vol_step, 0, 0), kind);
        CHECK(analytic.vega == doctest::Approx((up_vol - down_vol) / (2 * vol_step)).epsilon(1e-6));

        const double longer = option::black_scholes(bumped(contract, 0, 0, time_step, 0), kind);
        const double shorter = option::black_scholes(bumped(contract, 0, 0, -time_step, 0), kind);
        CHECK(analytic.theta == doctest::Approx(-(longer - shorter) / (2 * time_step)).epsilon(1e-5));

        const double up_rate = option::black_scholes(bumped(contract, 0, 0, 0, rate_step), kind);
        const double down_rate = option::black_scholes(bumped(contract, 0, 0, 0, -rate_step), kind);
        CHECK(analytic.rho == doctest::Approx((up_rate - down_rate) / (2 * rate_step)).epsilon(1e-6));
    }
}

TEST_CASE("greeks have the expected signs") {
    const Contract contract = standard();
    const Greeks call = option::black_scholes_greeks(contract, Kind::call);
    const Greeks put = option::black_scholes_greeks(contract, Kind::put);
    CHECK(call.delta > 0.0);
    CHECK(call.delta < 1.0);
    CHECK(put.delta < 0.0);
    CHECK(put.delta > -1.0);
    CHECK(call.gamma > 0.0);
    CHECK(call.vega > 0.0);
    CHECK(call.rho > 0.0);
    CHECK(put.rho < 0.0);
    CHECK(call.vega == doctest::Approx(put.vega));
}

TEST_CASE("implied volatility round-trips the price") {
    const double maturities[] = {0.25, 1.0, 3.0};
    const double strikes[] = {85.0, 100.0, 115.0};
    const double volatilities[] = {0.10, 0.2, 0.45};
    for (double maturity : maturities) {
        for (double strike : strikes) {
            for (double volatility : volatilities) {
                Contract contract = standard();
                contract.maturity = maturity;
                contract.strike = strike;
                contract.volatility = volatility;
                for (Kind kind : {Kind::call, Kind::put}) {
                    const double price = option::black_scholes(contract, kind);
                    const double intrinsic = option::payoff(
                        contract.spot * std::exp(-contract.dividend_yield * maturity),
                        strike * std::exp(-contract.rate * maturity), kind);
                    // Deep in the money with low volatility the time value
                    // underflows, and the inverted volatility is not identifiable.
                    if (price - intrinsic < 1e-6) continue;
                    const ImpliedVolatility solved =
                        option::implied_volatility(contract, kind, price);
                    CHECK(solved.converged);
                    CHECK(solved.volatility == doctest::Approx(volatility).epsilon(2e-4));
                }
            }
        }
    }
}

TEST_CASE("implied volatility rejects prices outside the bounds") {
    const Contract contract = standard();
    CHECK_THROWS_AS(option::implied_volatility(contract, Kind::call, 0.0),
                    std::invalid_argument);
    CHECK_THROWS_AS(option::implied_volatility(contract, Kind::call, 150.0),
                    std::invalid_argument);
    CHECK_THROWS_AS(option::implied_volatility(contract, Kind::put, -1.0),
                    std::invalid_argument);
}

TEST_CASE("implied volatility accepts a wide range") {
    Contract contract = standard();
    contract.volatility = 1.5;
    const double price = option::black_scholes(contract, Kind::call);
    const ImpliedVolatility solved = option::implied_volatility(contract, Kind::call, price);
    CHECK(solved.converged);
    CHECK(solved.volatility == doctest::Approx(1.5).epsilon(1e-5));
}

TEST_CASE("negative rates and dividend yields are accepted") {
    Contract contract = standard();
    contract.rate = -0.01;
    contract.dividend_yield = 0.04;
    const double call = option::black_scholes(contract, Kind::call);
    const double put = option::black_scholes(contract, Kind::put);
    const double parity = contract.spot * std::exp(-contract.dividend_yield * contract.maturity) -
                          contract.strike * std::exp(-contract.rate * contract.maturity);
    CHECK(call - put == doctest::Approx(parity).epsilon(1e-12));
    CHECK(call > 0.0);
    CHECK(put > 0.0);
}
