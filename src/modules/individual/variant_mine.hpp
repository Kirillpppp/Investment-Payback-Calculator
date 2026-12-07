#pragma once
#include <string>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <regex>
#include <optional>
#include <limits>
#include <locale>
#include "../../json.hpp"

namespace TaskVariant {
    struct Input {
        double initial_investment = 0;
        double annual_cash_flow = 0;
        double discount_rate = 0;
        double project_years = 0;
        bool parsed = false;
    };

    struct Output {
        std::optional<double> payback_period;
        std::optional<double> discounted_payback_period;
        double npv = 0;
    };

    // Flat JSON object with four required numeric fields.
    inline Input parse(const std::string& body) {
        Input in;
        std::size_t first = body.find_first_not_of(" \t\r\n");
        std::size_t last = body.find_last_not_of(" \t\r\n");
        if (first == std::string::npos || body[first] != '{' || body[last] != '}')
            return in;
        std::string rest = body.substr(first + 1, last - first - 1);
        const std::regex field(R"rx(^\s*"(initial_investment|annual_cash_flow|discount_rate|project_years)"\s*:\s*(-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?)\s*)rx");
        unsigned seen = 0;
        for (int i = 0; i < 4; ++i) {
            std::smatch m;
            if (!std::regex_search(rest, m, field)) return in;
            double value;
            try { value = std::stod(m[2].str()); }
            catch (...) { return in; }
            const std::string key = m[1].str();
            unsigned bit;
            if (key == "initial_investment") { bit = 1; in.initial_investment = value; }
            else if (key == "annual_cash_flow") { bit = 2; in.annual_cash_flow = value; }
            else if (key == "discount_rate") { bit = 4; in.discount_rate = value; }
            else { bit = 8; in.project_years = value; }
            if (seen & bit) return in;
            seen |= bit;
            rest = m.suffix().str();
            if (i < 3) {
                if (rest.empty() || rest[0] != ',') return in;
                rest.erase(0, 1);
            }
        }
        in.parsed = seen == 15 && rest.empty();
        return in;
    }

    inline std::string validate(const Input& in) {
        if (!in.parsed) return "Expected four numeric JSON fields";
        if (!std::isfinite(in.initial_investment) || in.initial_investment < 0.01 || in.initial_investment > 1e12)
            return "initial_investment must be in [0.01, 1e12]";
        if (!std::isfinite(in.annual_cash_flow) || in.annual_cash_flow < 0 || in.annual_cash_flow > 1e12)
            return "annual_cash_flow must be in [0, 1e12]";
        if (!std::isfinite(in.discount_rate) || in.discount_rate < 0 || in.discount_rate > 100)
            return "discount_rate must be in [0, 100]";
        if (!std::isfinite(in.project_years) || in.project_years < 1 || in.project_years > 100 || std::floor(in.project_years) != in.project_years)
            return "project_years must be an integer in [1, 100]";
        return "";
    }

    inline Output calculate(const Input& in) {
        Output out;
        if (in.annual_cash_flow > 0) {
            double pp = in.initial_investment / in.annual_cash_flow;
            if (std::isfinite(pp)) out.payback_period = pp;
        }
        const double r = in.discount_rate / 100.0;
        double accumulated = 0;
        for (int year = 1; year <= static_cast<int>(in.project_years); ++year) {
            double discounted = in.annual_cash_flow / std::pow(1.0 + r, year);
            double previous = accumulated;
            accumulated += discounted;
            if (!out.discounted_payback_period && discounted > 0 && accumulated >= in.initial_investment) {
                out.discounted_payback_period = year - 1 + (in.initial_investment - previous) / discounted;
            }
        }
        out.npv = accumulated - in.initial_investment;
        return out;
    }

    inline std::string fixed2(double value) {
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s << std::fixed << std::setprecision(2) << value;
        return s.str() == "-0.00" ? "0.00" : s.str();
    }

    inline std::string to_json(const Output& out) {
        JObj o;
        o.str("payback_period", out.payback_period
            ? u8"Срок окупаемости: " + fixed2(*out.payback_period) + u8" лет"
            : u8"Срок окупаемости: не достигается");
        o.str("discounted_payback_period", out.discounted_payback_period
            ? u8"Дисконтированный срок: " + fixed2(*out.discounted_payback_period) + u8" лет"
            : u8"Дисконтированный срок: не достигнут за срок проекта");
        o.str("npv", "NPV: " + fixed2(out.npv));
        return o.str();
    }
}
