#!/usr/bin/env python3
"""Behaviour checks for the option_pricer command line."""
import argparse
import json
import subprocess
import sys


def invoke(binary, *arguments):
    return subprocess.run([binary, *arguments], capture_output=True, text=True, timeout=180)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True)
    settings = parser.parse_args()
    binary = settings.binary
    problems = []

    def expect(name, condition, detail=""):
        if not condition:
            problems.append(f"{name}: {detail}")

    result = invoke(binary, "price")
    expect("default price exits cleanly", result.returncode == 0, result.stderr)
    expect("default call price", "10.45058357" in result.stdout, result.stdout)

    payload = json.loads(invoke(binary, "price", "--kind", "put", "--json").stdout)
    expect("json put price", abs(payload["price"] - 5.5735260223) < 1e-8, payload)
    expect("json reports kind", payload["kind"] == "put", payload)
    expect("json reports exercise", payload["exercise"] == "european", payload)

    result = invoke(binary, "price", "--method", "crr", "--steps", "1024")
    expect("crr runs", result.returncode == 0, result.stderr)
    lines = dict(line.split(None, 1) for line in result.stdout.splitlines() if line.strip())
    expect("crr near analytic", abs(float(lines["price"]) - 10.45058357) < 0.01, result.stdout)

    payload = json.loads(invoke(binary, "greeks", "--json").stdout)
    expect("delta matches analytic", abs(payload["delta"] - 0.6368306532) < 1e-6, payload)
    expect("vega matches analytic", abs(payload["vega"] - 37.524034) < 1e-3, payload)

    payload = json.loads(invoke(binary, "iv", "--price", "5.5735260223", "--kind", "put", "--json").stdout)
    expect("implied volatility recovers zero point two", abs(payload["volatility"] - 0.2) < 1e-6, payload)
    expect("implied volatility converged", payload["converged"] is True, payload)

    payload = json.loads(invoke(binary, "compare", "--json").stdout)
    names = {entry["name"] for entry in payload["methods"]}
    expect("compare covers every method",
           names == {"black-scholes", "crr", "trinomial", "monte-carlo"}, names)

    result = invoke(binary, "price", "--method", "bs", "--exercise", "american")
    expect("early exercise rejected by black-scholes", result.returncode == 1, result.stdout)

    result = invoke(binary, "price", "--volatility", "-1")
    expect("invalid volatility rejected", result.returncode == 1, result.stdout)

    result = invoke(binary, "unknown")
    expect("unknown command exits with two", result.returncode == 2, result.stdout)

    if problems:
        for problem in problems:
            print("FAIL", problem)
        return 1
    print("cli checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
