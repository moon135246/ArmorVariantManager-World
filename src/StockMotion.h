#pragma once
#include "AdvancedMotion.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace worlddiff { struct Model; }

namespace worlddiff::app {
struct Document;
struct Group;
struct Target;

enum class MotionGroupKind : uint8_t { None, SheatheDraw, WeaponTier, Advanced };

// Detection and the original Beta profile format identify each mesh by its game group.
struct StockMotionPreset {
 uint64_t stamp=0;
 bool enabled=true;
 std::map<uint32_t,uint16_t> meshes;
 bool operator==(const StockMotionPreset&) const = default;
};
using StockMotionPresets=std::map<std::string,StockMotionPreset>;

enum class StockMotionAction { Generate, Append, Overwrite, Decline, Refresh };
struct AdvancedMotionPlan {
 StockMotionPresets models;
 AdvancedRules rules;
 bool operator==(const AdvancedMotionPlan&) const = default;
};
struct StockMotionSelection {
 bool basic=true;
 std::set<uint16_t> excluded;
};
struct StockMotionPlan {
 std::string scope,appearance;
 // Revalidate the preview's source at confirmation without changing the stored outfit fingerprint.
 uintptr_t entity=0;
 bool savePreview=false;
 std::map<MotionGroupKind,StockMotionPresets> groups;
 StockMotionPresets baseModels;
 std::map<uint16_t,AdvancedMotionPlan> advanced;
 std::set<uint16_t> generatedIds;
 bool ini=false,sourceEnabled=true;
 std::string warning;
 bool Empty()const{return groups.empty()&&advanced.empty();}
 std::set<MotionGroupKind> generatedGroups;
 std::map<std::string,std::set<std::string>> conflicts; // model path -> rule names
 bool hasProfile=false,canAppend=false,generated=false,declined=false;
 bool operator==(const StockMotionPlan&) const = default;
};

bool ReadStockMotionChoices();
StockMotionPlan PlanStockMotion(const std::string& scope);
StockMotionPlan SelectStockMotion(const StockMotionPlan&,const StockMotionSelection&);
bool ApplyStockMotion(const StockMotionPlan&,StockMotionAction,const StockMotionSelection& selection={});
bool BuildStockMotionGroup(Document&,const std::string& scope,MotionGroupKind,const StockMotionPresets&,bool initializeDefault=false);
std::vector<const Group*> StockMotionGroups(const Document&,const Model&);
const Group* StockMotionOwner(const std::vector<const Group*>&,const Target&);
std::set<std::string> StockMotionConflicts(const Document&,const Model&,const std::set<Target>&);
}
