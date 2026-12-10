# Model

## Assumptions

The spot follows a geometric Brownian motion in the risk-neutral measure,

```
dS = (r - q) S dt + sigma S dW
```

with a constant rate `r`, continuous dividend yield `q` and flat volatility
`sigma`. Trading is continuous, there are no transaction costs, and the option
can only be exercised at maturity unless the chosen method supports early
exercise.

Under these assumptions the terminal spot is lognormal:

```
S_T = S exp((r - q - sigma^2 / 2) T + sigma sqrt(T) Z),   Z ~ N(0, 1)
```

Everything in the library follows from that single distribution.

## European price

With `d1 = (ln(S/K) + (r - q + sigma^2/2) T) / (sigma sqrt(T))` and
`d2 = d1 - sigma sqrt(T)`, the call is

```
C = S e^{-qT} N(d1) - K e^{-rT} N(d2)
```

and the put follows from put-call parity,

```
P = C - S e^{-qT} + K e^{-rT}
```

The implementation evaluates the requested side directly rather than through
parity, then clamps a tiny negative result to zero. `N` is `erfc`, which loses no
precision in the far tails.

Two limits are handled before the formula: zero maturity returns the intrinsic
value, and zero volatility returns the discounted payoff of the forward. Both
collapse to `e^{-rT} max(F - K, 0)` with `F = S e^{(r-q)T}`, and both are tested
against that expression.

## Greeks

The analytic sensitivities of the European price:

| Greek | Call | Put |
|---|---|---|
| delta | `e^{-qT} N(d1)` | `-e^{-qT} N(-d1)` |
| gamma | `e^{-qT} phi(d1) / (S sigma sqrt(T))` | same |
| vega | `S e^{-qT} phi(d1) sqrt(T)` | same |
| theta | `-S e^{-qT} phi(d1) sigma / (2 sqrt(T)) - r K e^{-rT} N(d2) + q S e^{-qT} N(d1)` | `-S e^{-qT} phi(d1) sigma / (2 sqrt(T)) + r K e^{-rT} N(-d2) - q S e^{-qT} N(-d1)` |
| rho | `K T e^{-rT} N(d2)` | `-K T e^{-rT} N(-d2)` |

Vega and rho are reported per unit of volatility and rate, so a one percentage
point move is `vega / 100`. Theta is per year.

At zero volatility the sensitivities are the limits of these expressions: delta
becomes `+/- e^{-qT}` when the forward is in the money and zero otherwise, gamma
and vega vanish, and theta and rho reduce to the deterministic terms. The tests
compare all five against central differences, which catches sign errors and
factors of `sqrt(T)` that table checks alone would miss.

## Implied volatility

Given a market price, the solver looks for the volatility that reproduces it.
The price is monotone in volatility, so a bracket `[0, 5]` is safe. The iteration
takes Newton steps using the analytic vega and falls back to bisection whenever a
step leaves the bracket or vega becomes negligible, which happens for deep
out-of-the-money contracts. Convergence is measured on the price, not on the
volatility, with a default relative tolerance of `1e-9`.

Before iterating, the target is checked against the no-arbitrage bounds

```
max(S e^{-qT} - K e^{-rT}, 0) <= price <= S e^{-qT}   for calls
max(K e^{-rT} - S e^{-qT}, 0) <= price <= K e^{-rT}   for puts
```

A price outside those bounds is rejected instead of being fitted.

One case has no answer: when the time value underflows to zero in double
precision, every volatility from zero upwards gives the same price. Deep
in-the-money contracts with short maturity and low volatility land there, and
the solver reports a converged volatility of zero. The tests skip that region
rather than assert a value that is not identifiable.
