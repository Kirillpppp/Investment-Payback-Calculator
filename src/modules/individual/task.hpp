#pragma once
// ============================================================================
// МОДУЛЬ INDIVIDUAL: каркас роута.
// Не содержит математики — только вызовы функций варианта.
// ============================================================================

#include <string>
#include <vector>
#include <utility>
#include "../../lib/httplib.h"
#include "../../database.hpp"
#include "../../json.hpp"
#include "../../routes/auth.hpp"

// ────────────────────────────────────────────────────────────────────────────
// ПОДКЛЮЧИТЕ СВОЙ ВАРИАНТ ЗДЕСЬ (замените одну строку).
// ────────────────────────────────────────────────────────────────────────────
// #include "variant_roi.hpp"
#include "variant_mine.hpp"

namespace Individual {
    using namespace std;
    using namespace httplib;

    // 20 automated checks of the individual calculation module.
    inline std::vector<std::pair<std::string, bool>> individual_tests() {
        using TaskVariant::parse;
        using TaskVariant::validate;
        using TaskVariant::calculate;
        using TaskVariant::fixed2;
        using std::string;
        auto input = [](const string& i, const string& cf,
                        const string& r, const string& n) {
            return "{\"initial_investment\":" + i + ",\"annual_cash_flow\":" + cf
                + ",\"discount_rate\":" + r + ",\"project_years\":" + n + "}";
        };
        auto check = [&](const string& body, const string& pp,
                         const string& dpp, const string& npv) {
            auto in = parse(body);
            if (!validate(in).empty()) return false;
            auto out = calculate(in);
            return (out.payback_period ? fixed2(*out.payback_period) : "none") == pp
                && (out.discounted_payback_period ? fixed2(*out.discounted_payback_period) : "none") == dpp
                && fixed2(out.npv) == npv;
        };
        auto reject = [&](const string& body) {
            return !validate(parse(body)).empty();
        };
        return {
            // Correct data (5)
            {"01 Standard calculation", check(input("100000", "25000", "10", "6"), "4.00", "5.37", "8881.52")},
            {"02 Zero discount rate", check(input("100000", "25000", "0", "6"), "4.00", "4.00", "50000.00")},
            {"03 No discounted payback", check(input("100000", "10000", "10", "5"), "10.00", "none", "-62092.13")},
            {"04 NPV exactly zero", check(input("100", "25", "0", "4"), "4.00", "4.00", "0.00")},
            {"05 Fractional payback", check(input("150", "100", "0", "2"), "1.50", "1.50", "50.00")},
            // Boundary values (8)
            {"06 Minimum investment", check(input("0.01", "0.01", "0", "1"), "1.00", "1.00", "0.00")},
            {"07 Maximum investment", check(input("1e12", "1e12", "0", "1"), "1.00", "1.00", "0.00")},
            {"08 Minimum cash flow", check(input("100000", "0", "10", "6"), "none", "none", "-100000.00")},
            {"09 Maximum cash flow", check(input("5e11", "1e12", "0", "1"), "0.50", "0.50", "500000000000.00")},
            {"10 Minimum discount rate", check(input("60", "30", "0", "3"), "2.00", "2.00", "30.00")},
            {"11 Maximum discount rate", check(input("50", "100", "100", "1"), "0.50", "1.00", "0.00")},
            {"12 Minimum project years", check(input("50", "100", "0", "1"), "0.50", "0.50", "50.00")},
            {"13 Maximum project years", check(input("100", "1", "0", "100"), "100.00", "100.00", "0.00")},
            // Invalid data (5)
            {"14 Investment outside range", reject(input("0.009", "25", "10", "6")) && reject(input("1000000000001", "25", "10", "6"))},
            {"15 Cash flow outside range", reject(input("100", "-1", "10", "6")) && reject(input("100", "1000000000001", "10", "6"))},
            {"16 Discount rate outside range", reject(input("100", "25", "-0.01", "6")) && reject(input("100", "25", "100.01", "6"))},
            {"17 Invalid project years", reject(input("100", "25", "10", "0")) && reject(input("100", "25", "10", "101")) && reject(input("100", "25", "10", "2.5"))},
            {"18 Non-numeric field", reject(input("\"abc\"", "25", "10", "6"))},
            // Incomplete data (2)
            {"19 Missing required field", reject("{\"initial_investment\":100,\"annual_cash_flow\":25,\"discount_rate\":10}")},
            {"20 Empty object", reject("{}")}
        };
    }

    inline void init_routes(Server& svr) {

        // ─── POST /works/calc-individual ────────────────────────────────────
        svr.Post("/api/v1.1/works/calc-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }

            auto in = TaskVariant::parse(req.body);

            string err = TaskVariant::validate(in);
            if (!err.empty()) {
                JObj o; o.str("error", err);
                res.status = 400;
                res.set_content(o.str(), "application/json");
                return;
            }

            auto out = TaskVariant::calculate(in);
            string result = TaskVariant::to_json(out);

            db_run("INSERT INTO works (user_id,datetime,input_json,result_json) "
                   "VALUES (?,?,?,?);",
                   {to_string(uid), now_iso(), req.body, result});
            res.set_content(result, "application/json");
        });

        // ─── GET /works/history-individual ──────────────────────────────────
        svr.Get("/api/v1.1/works/history-individual", [](const Request& req, Response& res) {
            string role, name;
            int uid = Auth::auth(req, role, name);
            if (!uid) { res.status = 401; return; }

            int limit = MAX_HISTORY_LIMIT;
            if (req.has_param("limit")) {
                try { limit = min(stoi(req.get_param_value("limit")), limit); }
                catch (...) {}
            }

            JArr arr;
            for (auto& r : db_all(
                "SELECT id,datetime,input_json,result_json FROM works "
                "WHERE user_id=" + to_string(uid) +
                " ORDER BY id DESC LIMIT " + to_string(limit) + ";")) {
                JObj o;
                o.int_("id", stoll(r[0]));
                o.str("datetime", r[1]);
                o.raw("input", r[2]);
                o.raw("result", r[3]);
                arr.add(o.str());
            }
            res.set_content(arr.str(), "application/json");
        });
        // Individual module autotests: admin and owner only.
        svr.Get("/api/v1.1/admin/run-tests-individual", [](const Request& req, Response& res) {
            string role, name;
            if (!Auth::auth(req, role, name)) { res.status = 401; return; }
            if (!Auth::admin(role)) { res.status = 403; return; }

            auto tests = individual_tests();
            int passed = 0;
            JArr cases;
            for (size_t i = 0; i < tests.size(); ++i) {
                if (tests[i].second) ++passed;
                JObj item;
                item.int_("tc_id", static_cast<long long>(i + 1));
                item.str("name", tests[i].first);
                item.str("status", tests[i].second ? "PASSED" : "FAILED");
                cases.add(item.str());
            }
            JObj report;
            report.str("status", passed == static_cast<int>(tests.size()) ? "success" : "failed");
            report.int_("total_tests", static_cast<long long>(tests.size()));
            report.int_("passed", passed);
            report.int_("failed", static_cast<long long>(tests.size()) - passed);
            report.raw("test_cases", cases.str());
            res.set_content(report.str(), "application/json");
        });
    }
}