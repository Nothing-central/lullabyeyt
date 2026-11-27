#include "ntoken.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace lby {

using json = nlohmann::json;

void NTokenTransformer::addRule(const NTokenRule& rule) {
    rules_.push_back(rule);
}

void NTokenTransformer::clearRules() {
    rules_.clear();
}

bool NTokenTransformer::loadRulesFromJson(const std::string& rules_json) {
    try {
        json j = json::parse(rules_json);
        if (!j.is_array()) return false;

        clearRules();
        for (const auto& item : j) {
            if (!item.is_object() || !item.contains("op")) continue;
            std::string op_str = item["op"].get<std::string>();
            NTokenRule rule;

            if (op_str == "reverse") {
                rule.op = NTokenOp::REVERSE;
            } else if (op_str == "swap") {
                rule.op = NTokenOp::SWAP;
                if (item.contains("index")) rule.index = item["index"].get<int>();
            } else if (op_str == "splice") {
                rule.op = NTokenOp::SPLICE;
                if (item.contains("index")) rule.index = item["index"].get<int>();
            } else if (op_str == "push") {
                rule.op = NTokenOp::PUSH;
                if (item.contains("value") && item["value"].is_string() && !item["value"].get<std::string>().empty()) {
                    rule.value = item["value"].get<std::string>()[0];
                }
            } else if (op_str == "unshift") {
                rule.op = NTokenOp::UNSHIFT;
                if (item.contains("value") && item["value"].is_string() && !item["value"].get<std::string>().empty()) {
                    rule.value = item["value"].get<std::string>()[0];
                }
            } else {
                continue;
            }

            rules_.push_back(rule);
        }
        return true;
    } catch (...) {
        return false;
    }
}

std::string NTokenTransformer::transform(const std::string& n_value) const {
    if (rules_.empty() || n_value.empty()) {
        return n_value;
    }

    std::string arr = n_value;

    for (const auto& r : rules_) {
        if (arr.empty()) break;

        switch (r.op) {
            case NTokenOp::REVERSE: {
                std::reverse(arr.begin(), arr.end());
                break;
            }
            case NTokenOp::SWAP: {
                if (arr.size() > 1) {
                    size_t target_idx = static_cast<size_t>(r.index % arr.size());
                    std::swap(arr[0], arr[target_idx]);
                }
                break;
            }
            case NTokenOp::SPLICE: {
                int count = r.index;
                if (count > 0 && count <= static_cast<int>(arr.size())) {
                    arr.erase(0, count);
                }
                break;
            }
            case NTokenOp::PUSH: {
                arr.push_back(r.value);
                break;
            }
            case NTokenOp::UNSHIFT: {
                arr.insert(arr.begin(), r.value);
                break;
            }
        }
    }

    return arr;
}

} // namespace lby
