#pragma once
#include "CustomCondition.h"
#include <map>

namespace worlddiff::app {
struct AdvancedRule {
 int number=0;
 CustomExpression when;
 bool show=false,latch=false;
 bool operator==(const AdvancedRule&) const = default;
};
using AdvancedRules=std::vector<AdvancedRule>;
struct AdvancedTable {
 std::map<uint16_t,AdvancedRules> rules;
 bool sourceEnabled=true;
 std::string error;
};
const AdvancedTable& DefaultAdvancedRules();
AdvancedTable ParseAdvancedRules(std::string_view text);
}
