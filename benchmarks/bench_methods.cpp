#include "option/black_scholes.hpp"
#include "option/lattice.hpp"
#include "option/monte_carlo.hpp"

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>

namespace {

option::Contract scenario(int index) {
    switch (index) {
        case 0: return {100.0, 100.0, 0.05, 0.00, 0.20, 1.0};
        case 1: return {100.0, 95.0, 0.03, 0.02, 0.25, 0.5};
        case 2: return {90.0, 110.0, 0.02, 0.01, 0.30, 2.0};
        default: return {110.0, 100.0, -0.01, 0.01, 0.20, 0.75};
    }
}

option::Kind kind_of(std::int64_t value) {
    return value == 0 ? option::Kind::call : option::Kind::put;
}

void apply_grid(benchmark::internal::Benchmark* experiment) {
    for (int scenario_index = 0; scenario_index < 4; ++scenario_index) {
        for (int kind = 0; kind < 2; ++kind) {
            experiment->Args({scenario_index, kind});
        }
    }
    experiment->ArgNames({"scenario", "kind"});
}

constexpr std::size_t kSteps = 512;
constexpr std::size_t kPaths = 32768;

void black_scholes_price(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    for (auto _ : state) {
        benchmark::DoNotOptimize(option::black_scholes(contract, kind));
    }
}

void black_scholes_greeks(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    for (auto _ : state) {
        benchmark::DoNotOptimize(option::black_scholes_greeks(contract, kind));
    }
}

void crr_european(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    for (auto _ : state) {
        benchmark::DoNotOptimize(option::crr_price(contract, kind, option::Exercise::european, kSteps));
    }
}

void crr_american(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    for (auto _ : state) {
        benchmark::DoNotOptimize(option::crr_price(contract, kind, option::Exercise::american, kSteps));
    }
}

void trinomial_european(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    for (auto _ : state) {
        benchmark::DoNotOptimize(
            option::trinomial_price(contract, kind, option::Exercise::european, kSteps));
    }
}

void trinomial_american(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    for (auto _ : state) {
        benchmark::DoNotOptimize(
            option::trinomial_price(contract, kind, option::Exercise::american, kSteps));
    }
}

void monte_carlo_analytic(benchmark::State& state) {
    const option::Contract contract = scenario(static_cast<int>(state.range(0)));
    const option::Kind kind = kind_of(state.range(1));
    option::MonteCarloConfig config;
    config.paths = kPaths;
    config.threads = 1;
    for (auto _ : state) {
        benchmark::DoNotOptimize(option::monte_carlo(contract, kind, config).price);
    }
}

}  // namespace

BENCHMARK(black_scholes_price)->Apply(apply_grid);
BENCHMARK(black_scholes_greeks)->Apply(apply_grid);
BENCHMARK(crr_european)->Apply(apply_grid);
BENCHMARK(crr_american)->Apply(apply_grid);
BENCHMARK(trinomial_european)->Apply(apply_grid);
BENCHMARK(trinomial_american)->Apply(apply_grid);
BENCHMARK(monte_carlo_analytic)->Apply(apply_grid);

int main(int argc, char** argv) {
    double worst = 0.0;
    for (int index = 0; index < 4; ++index) {
        const option::Contract contract = scenario(index);
        for (auto kind : {option::Kind::call, option::Kind::put}) {
            const double analytic = option::black_scholes(contract, kind);
            const double tree = option::crr_price(contract, kind, option::Exercise::european, kSteps);
            worst = std::max(worst, std::abs(analytic - tree));
        }
    }
    std::cout << "512-step CRR against the analytic price, worst difference: " << worst << '\n';

    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) {
        return 1;
    }
    benchmark::AddCustomContext("lattice_steps", "512");
    benchmark::AddCustomContext("monte_carlo_paths", "32768");
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}
