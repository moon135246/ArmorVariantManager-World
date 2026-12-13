#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace worlddiff::app {
struct PlayerSnapshot;
enum class Truth : int8_t { Unknown=-1, No, Yes };
struct CustomFieldInfo {
 const char* key;
 const char* name;
 const char* example;
 const char* hint;
 int minimum,maximum;
};
std::span<const CustomFieldInfo> CustomFields();
// Negative means this snapshot cannot supply the selected field.
double ReadCustomField(size_t index,const PlayerSnapshot&);

// Compiled only on edit, import or profile load. No scripting engine, memory
// addresses or user-supplied executable code are part of the expression format.
class CustomExpression {
 friend class ConditionParser;
 struct Step {
  uint8_t op,field;
  double number;
  bool operator==(const Step&) const = default;
 };
 std::string source;
 std::vector<Step> code;
public:
 static constexpr size_t MaxBytes=512,MaxSteps=96;
 bool operator==(const CustomExpression&) const = default;
 bool Valid() const {return !code.empty()&&code.size()<=MaxSteps;}
 const std::string& Text() const {return source;}
 Truth Evaluate(const PlayerSnapshot&,bool requireInputs=false) const;
};
bool CompileCondition(std::string_view,CustomExpression&,std::string* error=nullptr);
}
