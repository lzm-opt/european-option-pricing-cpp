# Numerical methods

## Binomial tree

The Cox-Ross-Rubinstein tree splits the maturity into `n` steps of length
`dt = T/n` and moves the spot by `u = e^{sigma sqrt(dt)}` or `d = 1/u`. The
risk-neutral up probability is

```
p = (e^{(r-q) dt} - d) / (u - d)
```

and the tree recombines: after `i` steps with `j` up moves the spot is
`S u^j d^{i-j}`. Nodes that share a level share a price, so a level needs
`i + 1` doubles instead of `2^i`.

The backward pass walks from the terminal payoff towards the root. For American
exercise each node takes the larger of the continuation value and the exercise
value, which is the only difference from the European pass and the reason
American prices need a tree rather than the closed form.

The spot at each node is generated multiplicatively (`S e^{-i a}` times
`e^{2a}` per node) instead of calling `exp` per node. That is worth roughly a
factor of three on the American path, where the exercise value needs the spot at
every node.

A configuration whose probability falls outside `[0, 1]` throws instead of being
clipped: that happens when `r - q` is far from zero relative to the volatility
and the step is coarse, and clipping would silently price a different model.

## Trinomial lattice

The Boyle lattice uses three branches with spacing `a = sigma sqrt(2 dt)`:

```
u = e^{a}, m = 1, d = e^{-a}
p_u = ((e^{(r-q) dt/2} - e^{-a/2}) / (e^{a/2} - e^{-a/2}))^2
p_d = ((e^{a/2} - e^{(r-q) dt/2}) / (e^{a/2} - e^{-a/2}))^2
p_m = 1 - p_u - p_d
```

The extra branch smooths the terminal payoff. For European options the lattice
at `n` steps reproduces the binomial at `2n` steps exactly, since two half-steps
of the binomial grid reconstruct the same node spacing; the convergence table in
the README shows the coincidence row by row. The methods diverge for American
options, because the trinomial checks exercise only at its own nodes.

Storage is two levels of `2n + 1` doubles, so 4096 steps allocate about 64 kB
per buffer.

## Monte Carlo

The terminal distribution is sampled directly, one draw per path:

```
Z = N(0,1)
S_T = S exp((r - q - sigma^2/2) T + sigma sqrt(T) Z)
X = e^{-rT} max(S_T - K, 0)   (call)
```

No path is needed because the payoff depends only on `S_T`.

Two variance reductions are on by default.

**Antithetic variates.** Each draw `Z` is paired with `-Z`, and the pair is
averaged into a single observation. The pair is negatively correlated, so its
variance is smaller than the variance of two independent draws. The path count
must be even.

**Control variate.** The terminal spot has a known expectation, `E[S_T] =
S e^{(r-q)T}`. Using `Y = S_T` as the control and estimating the coefficient from
the sample,

```
beta = cov(X, Y) / var(Y)
estimator = mean(X) - beta (mean(Y) - E[Y])
standard error = sqrt(var(X - beta Y) / n)
```

At 262144 paths on the reference contract the standard error is 0.0288 with
neither reduction, 0.0203 with antithetic pairs only, 0.0110 with the control
variate only, and 0.0054 with both, a factor of 5.3 at the same path count. The
control is free because both series come from the same draws.

Paths are processed in fixed blocks of 2048. A block keeps its own sums, threads
take blocks in a strided order, and the block sums are combined in index order.
The estimator is therefore bit-identical whether one thread or eight are used,
which the test suite checks explicitly. Each block seeds `mt19937_64` from the
configured seed mixed with a SplitMix64 step, so a run is reproducible from the
seed alone.

## What the tests pin down

- analytic prices against published values, and put-call parity for every method
- Greeks against central differences, including the zero-volatility limits
- implied volatility round trips across moneyness, maturity and volatility
- lattice convergence towards the analytic price
- American put above its European counterpart, and equality for calls without
  dividends
- Monte Carlo within a few standard errors of the analytic price, the variance
  reduction factors, and thread-count invariance
