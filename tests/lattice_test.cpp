#include "option/black_scholes.hpp"
#include "option/lattice.hpp"

#include <doctest/doctest.h>
#include <cmath>
#include <stdexcept>

using option::Contract;
using option::Exercise;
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

}  // namespace

TEST_CASE("crr converges to black-scholes") {
    const Contract contract = standard();
    for (Kind kind : {Kind::call, Kind::put}) {
        const double analytic = option::black_scholes(contract, kind);
        const double tree = option::crr_price(contract, kind, Exercise::european, 4096);
        CHECK(std::abs(tree - analytic) < 2e-3);
    }
}

TEST_CASE("trinomial converges to black-scholes") {
    const Contract contract = standard();
    for (Kind kind : {Kind::call, Kind::put}) {
        const double analytic = option::black_scholes(contract, kind);
        const double tree = option::trinomial_price(contract, kind, Exercise::european, 1024);
        CHECK(std::abs(tree - analytic) < 2e-3);
    }
}

TEST_CASE("european lattices satisfy put-call parity") {
    Contract contract = standard();
    contract.dividend_yield = 0.02;
    for (std::size_t steps : {128u, 512u}) {
        const double call = option::crr_price(contract, Kind::call, Exercise::european, steps);
        const double put = option::crr_price(contract, Kind::put, Exercise::european, steps);
        const double parity = contract.spot * std::exp(-contract.dividend_yield * contract.maturity) -
                              contract.strike * std::exp(-contract.rate * contract.maturity);
        CHECK(call - put == doctest::Approx(parity).epsilon(1e-9));
    }
}

TEST_CASE("american put is worth more than european put") {
    const Contract contract = standard();
    const double european = option::crr_price(contract, Kind::put, Exercise::european, 1024);
    const double american = option::crr_price(contract, Kind::put, Exercise::american, 1024);
    CHECK(american > european);
    CHECK(american - european > 0.1);

    const double tri_european = option::trinomial_price(contract, Kind::put, Exercise::european, 1024);
    const double tri_american = option::trinomial_price(contract, Kind::put, Exercise::american, 1024);
    CHECK(tri_american > tri_european);
}

TEST_CASE("american call without dividends matches european call") {
    const Contract contract = standard();
    const double european = option::crr_price(contract, Kind::call, Exercise::european, 512);
    const double american = option::crr_price(contract, Kind::call, Exercise::american, 512);
    CHECK(american == doctest::Approx(european).epsilon(1e-9));
}

TEST_CASE("american call with dividends can be exercised early") {
    Contract contract = standard();
    contract.dividend_yield = 0.08;
    const double european = option::crr_price(contract, Kind::call, Exercise::european, 1024);
    const double american = option::crr_price(contract, Kind::call, Exercise::american, 1024);
    CHECK(american >= european);
    CHECK(american - european > 1e-3);
}

TEST_CASE("deep in-the-money american put is close to intrinsic") {
    Contract contract = standard();
    contract.spot = 50.0;
    contract.strike = 100.0;
    contract.rate = 0.10;
    const double american = option::crr_price(contract, Kind::put, Exercise::american, 512);
    CHECK(american > 49.9);
    CHECK(american <= 50.0 + 1e-9);
}

TEST_CASE("lattice rejects invalid step counts") {
    const Contract contract = standard();
    CHECK_THROWS_AS(option::crr_price(contract, Kind::call, Exercise::european, 0),
                    std::invalid_argument);
    CHECK_THROWS_AS(
        option::crr_price(contract, Kind::call, Exercise::european, option::kMaxLatticeSteps + 1),
        std::invalid_argument);
    CHECK_THROWS_AS(
        option::trinomial_price(contract, Kind::call, Exercise::european, 0),
        std::invalid_argument);
}

TEST_CASE("a risk-neutral probability outside the unit interval throws") {
    Contract contract = standard();
    contract.rate = 1.0;
    contract.volatility = 0.10;
    CHECK_THROWS_AS(option::crr_price(contract, Kind::call, Exercise::european, 1),
                    std::invalid_argument);
}
