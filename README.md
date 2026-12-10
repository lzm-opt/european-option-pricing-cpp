# Option pricing in C++

A C++17 library and command line tool for European and American options in a
Black-Scholes world: constant rate, continuous dividend yield, flat volatility.
Four pricing routes are available and share the same input validation:

- closed-form Black-Scholes, with analytic Greeks and an implied volatility solver
- Cox-Ross-Rubinstein binomial tree, European and American exercise
- Boyle trinomial lattice, European and American exercise
- Monte Carlo on the terminal distribution, with antithetic variates and a
  control variate

No runtime dependencies. doctest and Google Benchmark ship as pinned archives in
`third_party/archives`, so a build needs no network access.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

CMake 3.20 or newer and a C++17 compiler are enough. On Windows use
`./scripts/verify.ps1`; on Linux and macOS `bash scripts/verify.sh`. Both
configure, build, test, benchmark and build the documentation in one pass.

## Command line

```console
$ option_pricer price
method        bs
kind          call (european)
price         10.45058357

$ option_pricer price --kind put --exercise american --method crr --steps 1024
method        crr
kind          put (american)
steps         1024
price         6.08961376

$ option_pricer greeks
delta     0.636831
gamma     0.018762
vega      37.524035  per 1.00 vol
theta     -6.414028  per year
rho       53.232482

$ option_pricer iv --price 5.5735260223 --kind put
volatility  0.200000
iterations  4
converged   yes
```

`compare` prices the same contract with every method:

```console
$ option_pricer compare
method          price         difference      detail
black-scholes   10.450584     0.000000
crr             10.446679     -0.003905       steps=512
trinomial       10.448631     -0.001953       steps=512
monte-carlo     10.444223     -0.006361       paths=262144 se=0.005402
```

Contract options are `--spot --strike --rate --dividend --volatility --maturity
--kind --exercise`. Method options are `--method bs|crr|trinomial|mc`, plus
`--steps`, `--paths`, `--seed` and `--threads`. Every subcommand accepts
`--json`. Rates, dividend yields and volatility are decimals, so `0.05` is five
percent, and maturity is in years.

## Accuracy of the lattices

Reference contract: spot 100, strike 100, rate 5%, no dividend, volatility 20%,
one year. The analytical call is 10.45058357.

| steps | CRR | error | trinomial | error |
|---:|---:|---:|---:|---:|
| 64 | 10.4194001 | 3.1e-2 | 10.4349762 | 1.6e-2 |
| 128 | 10.4349762 | 1.6e-2 | 10.4427760 | 7.8e-3 |
| 256 | 10.4427760 | 7.8e-3 | 10.4466788 | 3.9e-3 |
| 512 | 10.4466788 | 3.9e-3 | 10.4486310 | 2.0e-3 |
| 1024 | 10.4486310 | 2.0e-3 | 10.4496072 | 9.8e-4 |
| 2048 | 10.4496072 | 9.8e-4 | 10.4500954 | 4.9e-4 |
| 4096 | 10.4500954 | 4.9e-4 | 10.4503395 | 2.4e-4 |

Both converge at first order in the step count. The trinomial at *n* steps
reproduces CRR at *2n* steps to the last digit for European options, because its
two half-steps reconstruct the binomial grid; the entries above are therefore
the same numbers shifted by one row. The implementations differ once early
exercise is involved, since only the tree that checks the exercise value at the
intermediate nodes can exercise there.

An American put on the same contract is worth 6.0896 at 1024 steps against
5.5716 for the European put, an early exercise premium of 0.518.

## Speed

Median of five repetitions on an x64 machine with MSVC 19.44 in Release mode,
one thread. Times are per price, including input validation.

| workload | time |
|---|---:|
| Black-Scholes call / put | 27.3 / 27.7 ns |
| analytic Greeks | 46.4 / 46.6 ns |
| CRR 512, European | 43.7 µs |
| CRR 512, American | 125.6 µs |
| trinomial 512, European | 112.5 µs |
| trinomial 512, American | 271 µs |
| Monte Carlo, 32768 paths | 0.94 ms |

Monte Carlo figures use antithetic variates and the control variate. The full
matrix over four contracts is the `run_benchmarks` target; see
[benchmarks](docs/benchmarks.md) for the setup and how to read the output.

## Tests

`ctest` runs 27 doctest cases plus a Python check of the command line, 28 in
total. The suite covers the analytic prices against published values, put-call
parity, Greeks against central differences, implied volatility round trips,
lattice convergence, the American early exercise premium, Monte Carlo confidence
intervals and the variance reduction factors.

```sh
ctest --test-dir build -C Release --output-on-failure
ctest --test-dir build -C Release -R cli_contract --output-on-failure
```

CI runs the same suite in Release on Linux and Windows on every push.

## Layout

```
include/option/   public headers: contract, black_scholes, lattice, monte_carlo
src/              implementations and the CLI
tests/            doctest cases and the command line check
benchmarks/       Google Benchmark workloads
docs/             requirements, architecture, model, methods, benchmarks, post-analysis
scripts/          verify.sh and verify.ps1
third_party/      pinned doctest and Google Benchmark archives, with licenses
```

## Limitations

- one constant volatility and one constant rate; no term structure, no smile
- continuous dividend yield only, no discrete dividend schedule
- American exercise only through lattices, so no Monte Carlo early exercise
- lattice storage is O(steps) per level, capped at 4096 steps
- implied volatility returns nothing useful when the time value is smaller than
  double precision; deep in-the-money contracts with low volatility are the
  usual case

Details of the model and the numerical methods are in [model](docs/model.md),
[methods](docs/methods.md) and [benchmarks](docs/benchmarks.md).

## Project documents

The same pages are published as HTML by the `publish` job on every push to
`main`: <https://lzm-opt.github.io/european-option-pricing-cpp/>.

| Document | Contents |
|---|---|
| [requirements](docs/requirements.md) | Functional and non-functional requirements, acceptance criteria, traceability to tests |
| [architecture](docs/architecture.md) | Module boundaries, data flow, the decisions behind them, concurrency and error handling |
| [model](docs/model.md) | Black-Scholes assumptions, pricing formulas, Greeks, implied volatility |
| [methods](docs/methods.md) | Tree construction, early exercise, Monte Carlo and variance reduction |
| [benchmarks](docs/benchmarks.md) | Workloads, how to read the output, reference timings |
| [post-analysis](docs/retrospective.md) | Measured results, defects found and fixed, open risks, next steps |
