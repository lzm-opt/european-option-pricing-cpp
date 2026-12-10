#include "option/black_scholes.hpp"
#include "option/contract.hpp"
#include "option/lattice.hpp"
#include "option/monte_carlo.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using option::Contract;
using option::Exercise;
using option::Greeks;
using option::ImpliedVolatility;
using option::Kind;
using option::MonteCarloConfig;
using option::MonteCarloResult;

const char* kUsage =
    "option_pricer - European and American option pricing\n"
    "\n"
    "usage: option_pricer <command> [options]\n"
    "\n"
    "commands\n"
    "  price      price one option with a chosen method\n"
    "  greeks     analytic Black-Scholes sensitivities\n"
    "  iv         implied volatility for an observed price\n"
    "  compare    price the same contract with every method\n"
    "\n"
    "common options\n"
    "  --spot N          spot, default 100\n"
    "  --strike N        strike, default 100\n"
    "  --rate N          continuous annual rate, default 0.05\n"
    "  --dividend N      continuous annual dividend yield, default 0\n"
    "  --volatility N    annual volatility, default 0.2\n"
    "  --maturity N      years to expiry, default 1\n"
    "  --kind call|put   default call\n"
    "  --exercise european|american, default european\n"
    "  --json            emit JSON instead of text\n"
    "\n"
    "price options\n"
    "  --method bs|crr|trinomial|mc   default bs\n"
    "  --steps N                      lattice steps, default 512\n"
    "  --paths N                      monte carlo paths, default 262144\n"
    "  --seed N                       monte carlo seed, default 20261028\n"
    "  --threads N                    monte carlo threads, 0 = all cores\n"
    "\n"
    "examples\n"
    "  option_pricer price --kind put --method crr --steps 2000\n"
    "  option_pricer compare --volatility 0.3 --json\n"
    "  option_pricer iv --price 6.2 --kind put --maturity 0.5\n";

class Options {
public:
    Options(int argc, char** argv) {
        for (int index = 2; index < argc; ++index) {
            std::string argument = argv[index];
            if (argument.rfind("--", 0) != 0) {
                throw std::invalid_argument("unexpected argument: " + argument);
            }
            std::string key = argument.substr(2);
            if (key == "json") {
                if (!values_.emplace(key, "true").second) {
                    throw std::invalid_argument("duplicate option: " + argument);
                }
                continue;
            }
            if (!known(key)) {
                throw std::invalid_argument("unknown option: " + argument);
            }
            if (index + 1 >= argc) {
                throw std::invalid_argument("missing value for " + argument);
            }
            if (!values_.emplace(key, argv[++index]).second) {
                throw std::invalid_argument("duplicate option: " + argument);
            }
        }
    }

    bool has(const std::string& key) const { return values_.count(key) != 0; }
    bool json() const { return has("json"); }

    std::string text(const std::string& key, const std::string& fallback) const {
        const auto found = values_.find(key);
        return found == values_.end() ? fallback : found->second;
    }

    double number(const std::string& key, double fallback) const {
        const auto found = values_.find(key);
        return found == values_.end() ? fallback : parse_number(found->second, key);
    }

    std::size_t integer(const std::string& key, std::size_t fallback) const {
        const auto found = values_.find(key);
        if (found == values_.end()) return fallback;
        const std::string& text = found->second;
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) {
            throw std::invalid_argument("--" + key + " expects a non-negative integer");
        }
        std::size_t value = 0;
        try {
            value = static_cast<std::size_t>(std::stoull(text));
        } catch (const std::exception&) {
            throw std::invalid_argument("--" + key + " is out of range");
        }
        return value;
    }

private:
    static bool known(const std::string& key) {
        static const std::set<std::string> names{
            "spot", "strike", "rate", "dividend", "volatility", "maturity",
            "kind", "exercise", "method", "steps", "paths", "seed", "threads", "price"};
        return names.count(key) != 0;
    }

    static double parse_number(const std::string& value, const std::string& key) {
        std::istringstream input(value);
        input.imbue(std::locale::classic());
        input >> std::noskipws;
        double result = 0.0;
        if (!(input >> result) || input.peek() != std::char_traits<char>::eof() ||
            !std::isfinite(result)) {
            throw std::invalid_argument("--" + key + " expects a finite number");
        }
        return result;
    }

    std::map<std::string, std::string> values_;
};

Contract contract_from(const Options& options) {
    Contract contract;
    contract.spot = options.number("spot", contract.spot);
    contract.strike = options.number("strike", contract.strike);
    contract.rate = options.number("rate", contract.rate);
    contract.dividend_yield = options.number("dividend", contract.dividend_yield);
    contract.volatility = options.number("volatility", contract.volatility);
    contract.maturity = options.number("maturity", contract.maturity);
    option::validate(contract);
    return contract;
}

std::string format_number(double value, int precision = 8) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::fixed << std::setprecision(precision) << value;
    return output.str();
}

std::string format_difference(double value) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    if (value != 0.0 && std::abs(value) < 1e-4) {
        output << std::scientific << std::setprecision(3) << value;
    } else {
        output << std::fixed << std::setprecision(6) << value;
    }
    return output.str();
}

std::string padded(const std::string& text, std::size_t width) {
    return text.size() >= width ? text : text + std::string(width - text.size(), ' ');
}

double price_with(const std::string& method, const Contract& contract, Kind kind,
                  Exercise exercise, const Options& options) {
    if (method == "bs") {
        if (exercise == Exercise::american) {
            throw std::invalid_argument("black-scholes has no early exercise; use crr or trinomial");
        }
        return option::black_scholes(contract, kind);
    }
    if (method == "crr") {
        return option::crr_price(contract, kind, exercise, options.integer("steps", 512));
    }
    if (method == "trinomial") {
        return option::trinomial_price(contract, kind, exercise, options.integer("steps", 512));
    }
    if (method == "mc") {
        if (exercise == Exercise::american) {
            throw std::invalid_argument("monte carlo does not support early exercise");
        }
        MonteCarloConfig config;
        config.paths = options.integer("paths", config.paths);
        config.seed = options.integer("seed", static_cast<std::size_t>(config.seed));
        config.threads = static_cast<unsigned>(options.integer("threads", 0));
        return option::monte_carlo(contract, kind, config).price;
    }
    throw std::invalid_argument("--method must be bs, crr, trinomial or mc");
}

int command_price(const Options& options) {
    const Contract contract = contract_from(options);
    const Kind kind = option::kind_from_string(options.text("kind", "call"));
    const Exercise exercise = option::exercise_from_string(options.text("exercise", "european"));
    const std::string method = options.text("method", "bs");
    const double price = price_with(method, contract, kind, exercise, options);

    if (options.json()) {
        std::cout << "{\"method\":\"" << method << "\",\"kind\":\"" << option::kind_name(kind)
                  << "\",\"exercise\":\"" << option::exercise_name(exercise)
                  << "\",\"steps\":" << (method == "crr" || method == "trinomial"
                                             ? options.integer("steps", 512)
                                             : 0)
                  << ",\"price\":" << format_number(price, 12) << "}\n";
        return 0;
    }
    std::cout << padded("method", 14) << method << '\n'
              << padded("kind", 14) << option::kind_name(kind) << " (" << option::exercise_name(exercise)
              << ")\n";
    if (method == "crr" || method == "trinomial") {
        std::cout << padded("steps", 14) << options.integer("steps", 512) << '\n';
    }
    std::cout << padded("price", 14) << format_number(price, 8) << '\n';
    return 0;
}

int command_greeks(const Options& options) {
    const Contract contract = contract_from(options);
    const Kind kind = option::kind_from_string(options.text("kind", "call"));
    const Exercise exercise = option::exercise_from_string(options.text("exercise", "european"));
    if (exercise == Exercise::american) {
        throw std::invalid_argument("analytic greeks are European only; early exercise needs a lattice");
    }
    const Greeks greeks = option::black_scholes_greeks(contract, kind);
    if (options.json()) {
        std::cout << "{\"delta\":" << format_number(greeks.delta, 10)
                  << ",\"gamma\":" << format_number(greeks.gamma, 10)
                  << ",\"vega\":" << format_number(greeks.vega, 10)
                  << ",\"theta\":" << format_number(greeks.theta, 10)
                  << ",\"rho\":" << format_number(greeks.rho, 10) << "}\n";
        return 0;
    }
    std::cout << padded("delta", 10) << format_number(greeks.delta, 6) << '\n'
              << padded("gamma", 10) << format_number(greeks.gamma, 6) << '\n'
              << padded("vega", 10) << format_number(greeks.vega, 6) << "  per 1.00 vol\n"
              << padded("theta", 10) << format_number(greeks.theta, 6) << "  per year\n"
              << padded("rho", 10) << format_number(greeks.rho, 6) << '\n';
    return 0;
}

int command_iv(const Options& options) {
    const Contract contract = contract_from(options);
    const Kind kind = option::kind_from_string(options.text("kind", "call"));
    if (!options.has("price")) {
        throw std::invalid_argument("iv needs --price");
    }
    const double target = options.number("price", 0.0);
    const ImpliedVolatility result = option::implied_volatility(contract, kind, target);
    if (options.json()) {
        std::cout << "{\"volatility\":" << format_number(result.volatility, 10)
                  << ",\"iterations\":" << result.iterations
                  << ",\"converged\":" << (result.converged ? "true" : "false") << "}\n";
        return result.converged ? 0 : 1;
    }
    std::cout << padded("volatility", 12) << format_number(result.volatility, 6) << '\n'
              << padded("iterations", 12) << result.iterations << '\n'
              << padded("converged", 12) << (result.converged ? "yes" : "no") << '\n';
    return result.converged ? 0 : 1;
}

int command_compare(const Options& options) {
    const Contract contract = contract_from(options);
    const Kind kind = option::kind_from_string(options.text("kind", "call"));
    const Exercise exercise = option::exercise_from_string(options.text("exercise", "european"));
    const std::size_t steps = options.integer("steps", 512);
    const std::size_t paths = options.integer("paths", 262144);

    std::vector<std::string> names;
    std::vector<double> prices;
    std::vector<std::string> details;
    if (exercise == Exercise::european) {
        names.push_back("black-scholes");
        prices.push_back(option::black_scholes(contract, kind));
        details.emplace_back();
    }
    names.push_back("crr");
    prices.push_back(option::crr_price(contract, kind, exercise, steps));
    details.push_back("steps=" + std::to_string(steps));
    names.push_back("trinomial");
    prices.push_back(option::trinomial_price(contract, kind, exercise, steps));
    details.push_back("steps=" + std::to_string(steps));
    if (exercise == Exercise::european) {
        MonteCarloConfig config;
        config.paths = paths;
        const MonteCarloResult simulation = option::monte_carlo(contract, kind, config);
        names.push_back("monte-carlo");
        prices.push_back(simulation.price);
        std::ostringstream detail;
        detail << "paths=" << simulation.paths << " se=" << std::setprecision(4)
               << simulation.standard_error;
        details.push_back(detail.str());
    }

    const double reference = prices.front();
    if (options.json()) {
        std::cout << "{\"kind\":\"" << option::kind_name(kind) << "\",\"exercise\":\""
                  << option::exercise_name(exercise) << "\",\"methods\":[";
        for (std::size_t index = 0; index < names.size(); ++index) {
            if (index != 0) std::cout << ',';
            std::cout << "{\"name\":\"" << names[index] << "\",\"price\":"
                      << format_number(prices[index], 12) << ",\"difference\":"
                      << format_number(prices[index] - reference, 12) << "}";
        }
        std::cout << "]}\n";
        return 0;
    }

    std::cout << padded("method", 16) << padded("price", 14) << padded("difference", 16)
              << "detail\n";
    for (std::size_t index = 0; index < names.size(); ++index) {
        std::cout << padded(names[index], 16) << padded(format_number(prices[index], 6), 14)
                  << padded(format_difference(prices[index] - reference), 16) << details[index]
                  << '\n';
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << kUsage;
        return 2;
    }
    const std::string command = argv[1];
    if (command == "--help" || command == "help") {
        std::cout << kUsage;
        return 0;
    }
    try {
        const Options options(argc, argv);
        if (command == "price") return command_price(options);
        if (command == "greeks") return command_greeks(options);
        if (command == "iv") return command_iv(options);
        if (command == "compare") return command_compare(options);
        std::cerr << "error: unknown command: " << command << "\n\n" << kUsage;
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
