#pragma once
#include <string>
#include <vector>

namespace lby {

enum class NTokenOp {
    REVERSE,
    SWAP,
    SPLICE,
    PUSH,
    UNSHIFT
};

struct NTokenRule {
    NTokenOp op = NTokenOp::REVERSE;
    int index   = 0;
    char value  = 0;
};

class NTokenTransformer {
public:
    NTokenTransformer() = default;

    // Load rules from a JSON string or array of rules
    bool loadRulesFromJson(const std::string& rules_json);

    // Apply the loaded transformation rules to an n-token string
    std::string transform(const std::string& n_value) const;

    // Direct registration of rules
    void addRule(const NTokenRule& rule);
    void clearRules();
    bool hasRules() const { return !rules_.empty(); }

private:
    std::vector<NTokenRule> rules_;
};

} // namespace lby
