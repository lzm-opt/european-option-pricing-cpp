# Repository notes

C++17 pricing library for European and American options. `include/option` is the
public API, `src` holds the implementations and the CLI, `tests` the doctest
suite and a command line check, `benchmarks` the Google Benchmark workloads, and
`docs` the model, numerical method and timing notes.

## Commands

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
cmake --build build --config Release --target run_benchmarks
cmake --build build --config Release --target docs
bash scripts/verify.sh          # Linux and macOS, all of the above
./scripts/verify.ps1            # Windows PowerShell
```

## Conventions

- C++17, no runtime dependencies outside the standard library. doctest and
  Google Benchmark are build-time only and come from `third_party/archives`;
  do not re-pin them without updating both the archive and its SHA-256 in
  `CMakeLists.txt`.
- Everything public lives in `namespace option`. Headers are self-contained and
  include what they use.
- Every entry point calls `option::validate` first. Invalid input throws
  `std::invalid_argument`; a non-finite intermediate result throws
  `std::runtime_error` rather than returning a poisoned number.
- Keep the build clean under `-Wall -Wextra -Wpedantic` and `/W4 /permissive-`.
- Comments explain why a step is there. Do not restate what the code does.

## Numerical rules

- Never clip a lattice probability into `[0,1]`. Throw; clipping silently prices
  a different model.
- European prices must satisfy put-call parity to machine precision, for the
  closed form and for every lattice.
- American prices must be at least the European price, equal for calls without
  dividends, and bounded by intrinsic value above.
- Monte Carlo results must not depend on the thread count. Blocks are summed in
  index order for that reason; keep it that way when touching the sampler.
- Implied volatility is fitted on the price, not on the volatility, and must
  reject targets outside the no-arbitrage bounds.

## Adding a method

Add a header and source pair, a doctest case file or a new `TEST_CASE` in the
matching file, a benchmark workload, and a paragraph in `docs/methods.md`.
Update the accuracy table in the README only with numbers produced by an actual
run, and say which machine produced them.

Every new capability also needs a row in `docs/requirements.md` with its
acceptance criterion and a traceability entry, plus a line in
`docs/architecture.md` if it changes a module boundary or a decision. Record
anything that was measured, fixed or left open in `docs/retrospective.md`; that
file is the one a reviewer reads to judge whether the work is understood.
