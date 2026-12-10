# Post-analysis

What was built, what the measurements say, what went wrong, and what I would do
differently.

## 1. Delivered against the requirements

| Area | State | Evidence |
|---|---|---|
| Analytic pricing with dividends and negative rates | Done | `call and put match the standard reference`, `negative rates and dividend yields are accepted` |
| Degenerate limits | Done | `zero volatility collapses to the discounted payoff`, `zero maturity returns intrinsic value` |
| Greeks | Done | `greeks agree with central differences` |
| Implied volatility | Done, with a documented non-identifiable region | three `implied volatility` cases |
| Binomial and trinomial lattices, European and American | Done | convergence, parity and early exercise cases |
| Monte Carlo with variance reduction | Done | four Monte Carlo cases including thread invariance |
| CLI with four subcommands and JSON | Done | `cli_contract` |
| Requirements, architecture, this analysis | Done, but late | this document says why that is a defect |

## 2. Measured results

Accuracy against the analytic 10.45058357 on the reference contract:

| steps | CRR | error | trinomial | error |
|---:|---:|---:|---:|---:|
| 512 | 10.4466788 | 3.9e-3 | 10.4486310 | 2.0e-3 |
| 4096 | 10.4500954 | 4.9e-4 | 10.4503395 | 2.4e-4 |

First order, as expected. The trinomial at *n* steps reproduces CRR at *2n* to
the last digit for European options; that identity is also a regression check,
since a change to either tree would break it.

Early exercise: the American put is 6.0896 at 1024 steps against 5.5716 for the
European put, a premium of 0.518, and the deep in-the-money case prices within
0.1 of immediate exercise.

Monte Carlo at 262144 paths reports a standard error of 0.0054, which is 0.05%
of the price. With antithetic variates and the control variate off, the same
seed and path count gives a standard error several times larger; the two tests
assert a reduction, not a fixed number, so the check survives changes to the
sampler.

Timing, medians of five repetitions, MSVC 19.44, contract 0, single thread:

| workload | time |
|---|---:|
| analytic price | 27.3 ns |
| analytic Greeks | 46.4 ns |
| CRR 512 European | 43.7 µs |
| CRR 512 American | 125.6 µs |
| trinomial 512 European | 112.5 µs |
| trinomial 512 American | 271 µs |
| Monte Carlo, 32768 paths | 0.94 ms |

The whole CI run (two platforms, tests, benchmarks, documentation, Pages deploy)
takes under three minutes.

## 3. What went wrong, and what caught it

**The trinomial was nine times slower than the binomial.** The first
implementation called `exp` once per node to reconstruct the spot for the early
exercise check: 1.04 ms against 112 µs for 512 steps. The benchmark found it;
reading the code had not. Replacing the call with a multiplicative update
(`S e^{-ia}` at the start of a level, times `e^{2a}` per node) brought it to
112 µs, a 9.3x improvement, and the test values did not change.

**Implied volatility returned zero for deep in-the-money contracts.** The
round-trip test failed with `0 == Approx(0.08)` on a 0.1-year, 8% volatility
case. The cause was not the solver: the time value underflowed to zero in double
precision, so every volatility from zero upwards reproduced the same price. The
fix was to admit that the inverse is not identifiable there, document it in
[model.md](model.md), and have the test skip prices within 1e-6 of intrinsic
rather than assert a value the data cannot support.

**Monte Carlo results moved in the last bits with thread count.** The first
version accumulated per thread and summed in completion order. Fixing the block
partition and the aggregation order made the estimator bit-reproducible; the
test now asserts exact equality between one and four threads. This is the kind
of defect that a statistical tolerance hides forever.

**The CI matrix blocked publication.** The workflow first ran on Ubuntu, Windows
and macOS, and the documentation job waited for the whole matrix. The macOS
runners were not allocatable for this account: one job was cancelled after
fifteen minutes of queueing, another was still unassigned after seventeen. The
matrix was reduced to Ubuntu and Windows, macOS is recorded as a local
verification in the README, and the reason is written down instead of the
platform being quietly dropped.

**The first iteration shipped scaffolding instead of engineering.** A checklist
that repeated the assignment rubric, a directory of local verification dumps, a
page explaining how to publish the repository. None of it helps a reader
understand the code, and it makes the repository read as an exercise. It was
removed, the history was rewritten, and the space went to the documents a reader
actually needs.

**Two test cases were wrong, not the code.** `prices grow with volatility`
compared against the previous iteration starting from a higher volatility, and
the deep in-the-money American put asserted `< 50` when the correct value is
exactly 50 (immediate exercise). Both were test bugs; both were found by
running the suite, which is the point of having one.

## 4. What I would do differently

- Write [requirements.md](requirements.md) before the code. It was written after
  the second iteration, and several acceptance criteria were reverse-engineered
  from tests that already existed.
- Keep the timing table from the first iteration. The trinomial was nine times
  slower than the tree next to it, and only a benchmark made that visible.
- Extract `deterministic_price` into `contract` immediately. The duplication
  survived two iterations and only disappeared while writing
  [architecture.md](architecture.md).
- Generate the convergence table with a script instead of pasting numbers by
  hand; a hand-pasted table is a transcription risk every time the solver
  changes.
- Add a benchmark baseline file and fail CI on a large regression.

## 5. Open risks

- Deep in-the-money American puts near the exercise boundary carry the largest
  lattice error; the test only checks that the value is within 0.1 of intrinsic.
- Implied volatility near intrinsic is ill-conditioned by construction; the
  solver reports non-convergence rather than a plausible wrong number, but a
  caller that ignores the flag will get a bad value.
- Benchmark numbers are machine-specific. The README names the compiler and the
  machine, and the ratios are more trustworthy than the absolute values.
- On Windows the `CPU` column of Google Benchmark is unreliable for the threaded
  Monte Carlo workload; `Time` is the number to read.

## 6. Next steps

1. Longstaff-Schwartz regression for American Monte Carlo, which would let the
   sampler cover early exercise.
2. `clang-tidy` in CI.
3. Batch mode reading a CSV of contracts, to remove the Python check's
   one-process-per-contract loop.
4. A stronger control variate: the analytic payoff of the same terminal draw has
   a known expectation and would cut the variance further than the terminal spot.
