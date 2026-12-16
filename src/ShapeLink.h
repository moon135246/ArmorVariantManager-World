#pragma once
#include "ShapePlan.h"
namespace worlddiff::app::shape {
bool Compatible(const WSK_API*);
void Sync(const WSK_API*,const Scene&,uint64_t now,bool inspect);
}
