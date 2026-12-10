# Requirements

This document states what the tool must do and how each requirement is verified.
It was written after the first working version, which is backwards; the
retrospective in [retrospective.md](retrospective.md) says so.

## 1. Scope

A library plus a command line front end that prices a **single option contract**
under the constant-parameter Black-Scholes model. Four pricing methods must be
interchangeable: the closed form, a binomial tree, a trinomial lattice and Monte
Carlo.

The tool is intended for coursework, numerical experiments and as a reference
implementation. It is not a trading system: no market data, no portfolio, no
order handling.

## 2. Users and use cases

| User | Use case |
|---|---|
| Student or researcher | Price a contract, read the Greeks, invert a quoted price into implied volatility |
| Reviewer | Reproduce published numbers with one command and compare methods against each other |
| CI | Build, test, benchmark and publish documentation on every push |

## 3. Functional requirements

| ID | Requirement | Acceptance criterion |
|---|---|---|
| FR-01 | Price European calls and puts with the closed-form formula, including a continuous dividend yield and zero or negative rates | Matches the textbook value 10.45058357 on the reference contract; put-call parity holds to 1e-12; negative rate case passes |
| FR-02 | Return the intrinsic value at zero maturity and the discounted forward payoff at zero volatility instead of evaluating a formula limit | Both limits equal `e^{-rT} max(F-K,0)`, checked directly |
| FR-03 | Provide analytic delta, gamma, vega, theta and rho for the European price | Each agrees with a central difference of the price to 1e-6 relative |
| FR-04 | Solve for implied volatility given a market price | Round trip recovers the input volatility to 2e-4 across moneyness, maturity and volatility; targets outside the no-arbitrage bounds are rejected |
| FR-05 | Price European and American options with a recombining binomial tree | European value converges to the closed form; American put exceeds its European counterpart; American call without dividends equals the European call |
| FR-06 | Price European and American options with a trinomial lattice | Same acceptance as FR-05, on the second lattice implementation |
| FR-07 | Reject lattice configurations whose risk-neutral probability leaves `[0,1]` and step counts outside `[1, 4096]` | `std::invalid_argument` for a deliberately infeasible configuration and for step counts 0 and 4097 |
| FR-08 | Price European options with Monte Carlo, using antithetic variates and a control variate, reproducible from a seed and independent of thread count | Estimate within five standard errors of the closed form; same seed and path count give bit-identical output for 1 and 4 threads; the two variance reductions each reduce the standard error |
| FR-09 | Expose four subcommands: `price`, `greeks`, `iv`, `compare` | The Python check drives all four and inspects their output |
| FR-10 | Support machine-readable output through `--json` for every subcommand | `--json` output parses as JSON and carries the documented fields |
| FR-11 | Report usage errors and rejected input with distinct exit codes | Invalid input exits 1, an unknown command exits 2, and both write to standard error |
| FR-12 | Reject contracts outside the supported domain before pricing | Spot, strike, rate, dividend, volatility and maturity are checked; violations raise `std::invalid_argument` naming the parameter |

## 4. Non-functional requirements

| ID | Requirement | How it is met |
|---|---|---|
| NFR-01 | Accuracy: European lattices within 2e-3 of the closed form at 4096 (binomial) and 1024 (trinomial) steps; Monte Carlo within five standard errors | `crr converges to black-scholes`, `trinomial converges to black-scholes`, `monte carlo lands within a few standard errors` |
| NFR-02 | Performance on a current x64 laptop: analytic price under 1 µs, 512-step lattice under 5 ms, 32k-path Monte Carlo under 20 ms, single thread | Measured 27 ns, 44-333 µs and 0.94 ms; the `run_benchmarks` target reports the numbers, there is no automated gate |
| NFR-03 | Reproducible build without network access: C++17, CMake 3.20 or newer, dependencies pinned by SHA-256 | `FetchContent` reads `third_party/archives`; the CI build has no network step for dependencies |
| NFR-04 | Portability: Linux and Windows x64 in CI; macOS supported by the scripts but not gated | CI matrix `ubuntu-latest` and `windows-latest`, GCC and MSVC |
| NFR-05 | Determinism: identical output for the same seed regardless of thread count or scheduling | `results do not depend on thread count`, plus the fixed block summation order described in [methods.md](methods.md) |
| NFR-06 | Warning hygiene: clean under `-Wall -Wextra -Wpedantic` and `/W4 /permissive-` | CI builds with those flags; warnings are reviewed, not gated with `-Werror` |
| NFR-07 | Documentation: public API documented for Doxygen, site rebuilt on every push to the default branch | `docs` target and the `publish` job |
| NFR-08 | Bounded resources: no configuration may allocate without limit | Lattice storage is O(steps) with a hard cap, Monte Carlo block size is fixed, no dynamic growth in pricing loops |

## 5. Out of scope

- American exercise in Monte Carlo. It needs a regression on the exercise
  boundary (Longstaff-Schwartz) and is a different piece of mathematics.
- Local, stochastic or implied volatility surfaces. One flat volatility is the
  model.
- Term structure of rates, discrete dividends, credit or funding adjustments.
- Calibration to market quotes, portfolio aggregation, P&L attribution.
- Multi-asset options.

## 6. Traceability

| Requirement | Verified by |
|---|---|
| FR-01 | `call and put match the standard reference`, `put-call parity holds`, `negative rates and dividend yields are accepted` |
| FR-02 | `zero volatility collapses to the discounted payoff`, `zero maturity returns intrinsic value` |
| FR-03 | `greeks agree with central differences`, `greeks have the expected signs` |
| FR-04 | `implied volatility round-trips the price`, `implied volatility rejects prices outside the bounds`, `implied volatility accepts a wide range` |
| FR-05 | `crr converges to black-scholes`, `american put is worth more than european put`, `american call without dividends matches european call`, `american call with dividends can be exercised early` |
| FR-06 | `trinomial converges to black-scholes`, `american put is worth more than european put` |
| FR-07 | `lattice rejects invalid step counts`, `a risk-neutral probability outside the unit interval throws` |
| FR-08 | `monte carlo lands within a few standard errors`, `results do not depend on thread count`, `control variate shrinks the standard error`, `antithetic variates shrink the standard error` |
| FR-09, FR-10, FR-11 | `cli_contract` (Python, runs the built binary) |
| FR-12 | `price stays inside its no-arbitrage bounds`, `implied volatility rejects prices outside the bounds`, and the `CHECK_THROWS_AS` cases above |
| NFR-01 | the convergence and Monte Carlo tests listed above |
| NFR-02 | `run_benchmarks`, numbers recorded in the README |
| NFR-03 | the `build` job on a clean runner |
| NFR-04 | `build` matrix |
| NFR-05 | `results do not depend on thread count` |
| NFR-06 | `build` job output |
| NFR-07 | `publish` job |

## 7. Definition of done for this iteration

1. All functional requirements have a passing test that fails when the
   behaviour is removed.
2. Both CI jobs, the `build` matrix on two runners and `publish`, are green on
   the default branch.
3. The published site builds from the committed sources, with no local files
   required.
4. README numbers come from a run of `run_benchmarks`, and the machine is named.
