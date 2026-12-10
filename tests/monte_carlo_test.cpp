#include "option/black_scholes.hpp"
#include "option/monte_carlo.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

using option::Contract;
using option::Kind;
using option::MonteCarloConfig;
using option::MonteCarloResult;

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

MonteCarloConfig base_config(std::size_t paths = 131072) {
    MonteCarloConfig config;
    config.paths = paths;
    config.seed = 7;
    config.threads = 1;
    return config;
}

}  // namespace

TEST_CASE("monte carlo lands within a few standard errors") {
    const Contract contract = standard();
    for (Kind kind : {Kind::call, Kind::put}) {
        const double analytic = option::black_scholes(contract, kind);
        const MonteCarloResult result = option::monte_carlo(contract, kind, base_config(262144));
        CHECK(std::abs(result.price - analytic) < 5.0 * result.standard_error + 1e-6);
        CHECK(result.paths == 262144);
    }
}

TEST_CASE("results do not depend on thread count") {
    const Contract contract = standard();
    MonteCarloConfig single = base_config(65536);
    single.threads = 1;
    MonteCarloConfig parallel = single;
    parallel.threads = 4;
    const MonteCarloResult one = option::monte_carlo(contract, Kind::call, single);
    const MonteCarloResult four = option::monte_carlo(contract, Kind::call, parallel);
    CHECK(one.price == four.price);
    CHECK(one.standard_error == four.standard_error);
}

TEST_CASE("control variate shrinks the standard error") {
    const Contract contract = standard();
    MonteCarloConfig plain = base_config();
    plain.control_variate = false;
    MonteCarloConfig controlled = base_config();
    controlled.control_variate = true;
    const MonteCarloResult without = option::monte_carlo(contract, Kind::call, plain);
    const MonteCarloResult with = option::monte_carlo(contract, Kind::call, controlled);
    CHECK(without.control_beta == 0.0);
    CHECK(with.control_beta > 0.0);
    CHECK(with.standard_error < without.standard_error * 0.5);
}

TEST_CASE("antithetic variates shrink the standard error") {
    const Contract contract = standard();
    MonteCarloConfig plain = base_config(65536);
    plain.antithetic = false;
    plain.control_variate = false;
    MonteCarloConfig paired = plain;
    paired.antithetic = true;
    const MonteCarloResult independent = option::monte_carlo(contract, Kind::call, plain);
    const MonteCarloResult antithetic = option::monte_carlo(contract, Kind::call, paired);
    CHECK(antithetic.standard_error < independent.standard_error);
    CHECK(antithetic.paths == independent.paths);
}

TEST_CASE("zero volatility gives the deterministic price") {
    Contract contract = standard();
    contract.volatility = 0.0;
    const MonteCarloResult result = option::monte_carlo(contract, Kind::call, base_config(8192));
    const double expected = std::max(contract.spot - contract.strike * std::exp(-contract.rate * contract.maturity), 0.0);
    CHECK(result.price == doctest::Approx(expected).epsilon(1e-12));
    CHECK(result.standard_error == doctest::Approx(0.0).epsilon(1e-12));
}

TEST_CASE("invalid configuration is rejected") {
    const Contract contract = standard();
    MonteCarloConfig odd = base_config(10001);
    CHECK_THROWS_AS(option::monte_carlo(contract, Kind::call, odd), std::invalid_argument);

    MonteCarloConfig single = base_config(2);
    single.paths = 1;
    CHECK_THROWS_AS(option::monte_carlo(contract, Kind::call, single), std::invalid_argument);
}
