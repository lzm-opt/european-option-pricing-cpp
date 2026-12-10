# Benchmarks

The `run_benchmarks` target builds and runs `option_benchmark`, a Google
Benchmark binary with seven workloads over four synthetic contracts:

| index | spot | strike | rate | dividend | volatility | maturity |
|---:|---:|---:|---:|---:|---:|---:|
| 0 | 100 | 100 | 5% | 0% | 20% | 1.00 |
| 1 | 100 | 95 | 3% | 2% | 25% | 0.50 |
| 2 | 90 | 110 | 2% | 1% | 30% | 2.00 |
| 3 | 110 | 100 | -1% | 1% | 20% | 0.75 |

Each contract is priced as a call and as a put, so every workload reports eight
rows. Lattices use 512 steps, Monte Carlo uses 32768 paths on one thread.

```sh
cmake --build build --config Release --target run_benchmarks
```

The CI log carries the full table. To reproduce the numbers below, keep the
aggregates only:

```sh
./build/bin/option_benchmark --benchmark_filter=scenario:0 \
    --benchmark_min_time=0.05s --benchmark_repetitions=5 \
    --benchmark_report_aggregates_only=true
```

## Reference numbers

Medians of five repetitions on a 24-core x64 machine, MSVC 19.44, Release mode.
Contract 0, call and put.

| workload | call | put |
|---|---:|---:|
| Black-Scholes price | 27.3 ns | 27.7 ns |
| analytic Greeks | 46.4 ns | 46.6 ns |
| CRR 512, European | 43.7 µs | 44.1 µs |
| CRR 512, American | 125.6 µs | 123.2 µs |
| trinomial 512, European | 112.5 µs | 113.2 µs |
| trinomial 512, American | 271 µs | 333 µs |
| Monte Carlo, 32768 paths | 0.94 ms | 0.96 ms |

Absolute timings move with the machine. The ratios are the stable part: the
analytic price costs tens of nanoseconds, a 512-step tree costs tens of
microseconds, and Monte Carlo costs about a microsecond per 32 paths.

## Reading the output

- `Time` is wall clock per iteration, `CPU` is the process time. For Monte Carlo
  the two drift apart on Windows because the worker thread sleeps between
  blocks; trust `Time`.
- The lattice numbers include input validation, which is a fixed cost of a few
  dozen nanoseconds per call.
- European and American runs are separate rows on purpose. The early exercise
  branch reads the spot at every node, so the American pass is the honest
  measure of what a tree costs when it has to do more than discount.
- The Monte Carlo row is a single-thread result. With `--threads` the wall time
  divides roughly by the core count while the standard error stays the same.

## Calibration check

Before the timing loops start, the binary prices every contract with both the
analytic and the 512-step tree method and prints the largest absolute difference.
A tree that silently stops converging shows up there before any timing is
reported.
