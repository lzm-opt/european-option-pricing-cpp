# Architecture

## 1. Artifacts

One source tree produces four targets:

| Target | Kind | Purpose |
|---|---|---|
| `option_core` | static library | All pricing code; no I/O |
| `option_pricer` | executable | Command line front end |
| `option_tests` | executable | doctest suite, links the library |
| `option_benchmark` | executable | Google Benchmark workloads |

The library never writes to a stream and never exits a process. That boundary is
what makes the CLI testable from Python and the library testable from doctest.

## 2. Module map

```
                    contract.hpp
        Contract, Kind, Exercise, validate(),
        payoff(), forward_price(), deterministic_price()
                            |
              implemented in src/contract.cpp
                            |
        +-------------------+-------------------+
        |                   |                   |
 black_scholes.hpp    lattice.hpp        monte_carlo.hpp
        |                   |                   |
        +-------------------+-------------------+
                            |
                       src/main.cpp
                        (CLI only)
```

The dependency rule is one-directional: the method modules include
`contract.hpp` and nothing else from the project; `main.cpp` is the only
translation unit that includes more than one method module. A change to the
lattice cannot break Monte Carlo.

| Module | Responsibility | Forbidden knowledge |
|---|---|---|
| `contract` | Input domain, closed-form limits, payoff definitions | Any pricing method |
| `black_scholes` | Closed form, Greeks, implied volatility | Trees, sampling |
| `lattice` | Binomial and trinomial backward induction, early exercise | Monte Carlo |
| `monte_carlo` | Terminal sampling, variance reduction, threading | Trees |
| `main` | Argument parsing, formatting, exit codes | Numerical details |

## 3. Data flow for `compare`

1. `Options` parses `argv` into a string map and rejects unknown or duplicate keys.
2. `contract_from` builds a `Contract` and calls `option::validate`.
3. Each requested method is dispatched with the same contract, so the four
   numbers differ only by method.
4. `command_compare` formats a table, or a JSON object when `--json` is set.

Each method re-validates its input even though the CLI already did. That is
deliberate: the library is a public interface, the tests call it directly, and
the cost is a handful of comparisons, measured in the low tens of nanoseconds
against 27 ns for a full analytic price.

## 4. Decisions

| # | Decision | Alternative | Why | Cost accepted |
|---|---|---|---|---|
| D-01 | One translation unit per method | One `pricing.cpp` | Compile-time isolation, explicit dependency direction, tests can target a module | Four small headers instead of one |
| D-02 | Validation at every public entry point | Validate once in the CLI | The library is usable directly and is used that way by the tests | A few dozen comparisons per call |
| D-03 | `double` for prices, `long double` for Monte Carlo accumulators | All `double` | Summing 262k terms in `double` loses precision in the variance term; the conversion happens once at the boundary | Slightly slower inner loop, still under 1 ms for 32k paths |
| D-04 | Monte Carlo uses fixed 2048-path blocks and aggregates in block order | Per-thread accumulation | Results must not depend on thread count; fixed order makes the estimator bit-reproducible | Less flexible load balancing |
| D-05 | `std::thread`, one per block group, joined per call | Thread pool | One pricing call owns its threads; a pool would need a lifetime and a dependency | Thread creation cost, negligible against 0.94 ms of work |
| D-06 | Exceptions for invalid input and non-finite results | Error codes / optional | A price that cannot be computed is not representable as a number | Callers must catch at the boundary; the CLI does exactly once |
| D-07 | Doxygen and Google Benchmark are optional CMake targets | Required | A developer without Doxygen can still build and test | Two targets that silently disappear |
| D-08 | Dependencies are local archives with SHA-256 | `FetchContent` from the network | CI cannot fail because a URL moved, and the build works offline | The repository carries 2.5 MB of archives |
| D-09 | Hand-written argument parser | A library such as CLI11 | No runtime or build dependency, and the surface is small | About 150 lines to maintain |
| D-10 | One `deterministic_price` in `contract` | Local copies per module | It was duplicated in two modules; a single definition cannot drift | Every method now depends on `contract` for one more function |

## 5. Error handling

| Situation | Mechanism | Observable behaviour |
|---|---|---|
| Parameter outside its domain | `std::invalid_argument` naming the parameter | CLI: message on stderr, exit 1 |
| Lattice probability outside `[0,1]` | `std::invalid_argument` suggesting a step change | Same |
| Non-finite analytic result | `std::runtime_error` | Same |
| Unknown option, missing value, duplicate key | `std::invalid_argument` | Same |
| Unknown subcommand or no arguments | Usage text on stderr | Exit 2 |
| Implied volatility did not converge | Returned flag, not an exception | Exit 1 with `converged: no` |

Nothing is clipped, saturated or silently corrected except a price that comes
out a few ulps below zero, which is clamped to zero.

## 6. Concurrency model

Monte Carlo is the only concurrent component.

- The path count is split into blocks of 2048 samples (a sample is a single
  draw, or an antithetic pair).
- `threads = min(requested or hardware_concurrency, number of blocks)`.
- Thread `t` processes blocks `t, t + T, t + 2T, ...`. Each block is written by
  exactly one thread, so there are no locks and no shared mutable state.
- After the join, the main thread accumulates block statistics in block order.
- Each block seeds `mt19937_64` with a SplitMix64 mix of the user seed and the
  block index, so the draw sequence is a function of the seed alone.

Consequence: the floating-point summation order does not depend on the number of
threads, and the test asserting equality between one and four threads is a real
guarantee, not a tolerance.

## 7. Memory and bounds

| Component | Allocation | Bound |
|---|---|---|
| Binomial tree | one vector of `n + 1` doubles | 4096 steps → 32 kB |
| Trinomial lattice | two vectors of `2n + 1` doubles | 4096 steps → 131 kB total |
| Monte Carlo | one `Block` per 2048 samples | 262k paths → 64 blocks, under 10 kB |
| CLI | one `std::map` of option strings | fixed by the option count |

No allocation happens inside a lattice inner loop, and none inside the Monte
Carlo sampling loop.

## 8. Build and CI

CMake options: `OPTION_PRICING_TESTS`, `OPTION_PRICING_BENCHMARKS`,
`OPTION_PRICING_DOCS`. Turning all three off leaves just the library and the CLI.

| CI job | What it proves | Why separate |
|---|---|---|
| `build` (ubuntu, windows) | Compiles with GCC and MSVC, tests pass, benchmarks run, Doxygen builds | The two platforms catch different warnings and different `long double` behaviour |
| `publish` (ubuntu) | The committed sources alone produce the published site | Only runs on `main`, needs Pages permissions |

The documentation job installs Doxygen, builds the `docs` target and uploads
`build/docs/html` as the Pages artifact; nothing from a developer machine is
involved.

## 9. Adding a method

1. Header and source in `include/option` and `src`, depending only on `contract`.
2. A test file with cases that pin the acceptance criteria from
   [requirements.md](requirements.md).
3. A workload in `benchmarks/bench_methods.cpp`.
4. A section in [methods.md](methods.md) and a row in the README accuracy table.
5. A requirement entry plus a traceability row.

## 10. Known technical debt

- The argument parser is hand-written and duplicated between numeric and
  integer conversion helpers.
- There is no batch mode; the Python check drives the binary one contract at a
  time.
- Benchmark numbers are reported but not compared against a stored baseline, so
  a performance regression would only be noticed by reading the table.
- macOS is supported by the scripts but absent from CI, because the macOS hosted
  runners were not allocatable for this account; the limitation is recorded
  rather than hidden.
- No static analysis job (clang-tidy or MSVC `/analyze`).
