#pragma once
#include "RenderPolicy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace worlddiff::dissolve::geometry {
struct Position { float height,ripple; uint32_t crystal; };
struct Row {
    UINT first{},count{};
    INT base{};
    UINT positionOffset{};
    float low{},inverseHeight{};
    std::vector<float> thresholds;
    UINT sortedFirst{};
};

// Read-only MOD3 data shared by the two renderers. No graphics resources.
struct Geometry {
    std::vector<Row> rows;
    std::vector<Position> positions;
    std::vector<uint16_t> sortedIndices;
};
inline bool LiveRows(const ModelPolicy& model,const uint8_t* headers) {
    __try {
        for(UINT row=0;row<model.materials.size();++row) {
            const auto live=reinterpret_cast<const uint8_t*>(model.meshes)+80ull*row;
            const auto file=headers+80ull*row;
            // The loader translates the vertex-format ID and mutable visibility flags.
            if(memcmp(live+2,file+2,8) || memcmp(live+14,file+14,10) || memcmp(live+28,file+28,12))return false;
        }
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
template<class T> T Field(const uint8_t* p,size_t offset) {
    T value;memcpy(&value,p+offset,sizeof(T));return value;
}

// The DX11 paths order whole triangles. Use the original silver height
// field, angular facets in model space, or expanding pools of ink.
inline float Level(const Position& p,float height,Style style) {
    if(style==Style::Silver)return height;
    const float x=float(p.crystal&1023)/1023.f-.5f;
    const float y=float((p.crystal>>10)&1023)/1023.f-.5f;
    const float z=float(p.crystal>>20)/1023.f-.5f;
    if(style==Style::Amber){
        const auto a=std::floor(13.f*x+9.f*y-6.f*z);
        const auto b=std::floor(9.f*z-11.f*y-4.f*x);
        const auto c=std::floor(14.f*x+13.f*z);
        const float cell=(a*7.f+b*3.f+c*11.f)/17.f;
        return .62f*height+.18f*(x+.5f)+.2f*(cell-std::floor(cell));
    }
    auto pool=[&](float u,float v,float w){
        return (x-u)*(x-u)+(y-v)*(y-v)+(z-w)*(z-w);
    };
    const auto spread=std::min({pool(.15f,.07f,.11f),pool(-.29f,.19f,-.24f),pool(.04f,-.31f,-.16f)});
    return std::sqrt(spread)+.34f*p.ripple;
}
inline std::unique_ptr<Geometry> Read(const std::filesystem::path& path,const ModelPolicy& model,
                                      size_t remaining,bool& exhausted,Style style=Style::Silver) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)return {};
    auto size=file.tellg();
    if(size<320 || size>128*1024*1024)return {};
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    file.seekg(0);if(!file.read(reinterpret_cast<char*>(bytes.data()),size))return {};
    const auto p=bytes.data();
    if(memcmp(p,"MOD\0\xed\0",6) || Field<uint16_t>(p,8)!=model.materials.size())return {};
    auto table=Field<uint64_t>(p,0x48),vb=Field<uint64_t>(p,0x50),ib=Field<uint64_t>(p,0x58);
    if(table<320||table>vb||vb>ib||ib>bytes.size()||model.materials.size()>(vb-table)/80 ||
       !LiveRows(model,p+table))return {};
    auto result=std::make_unique<Geometry>();
    result->rows.resize(model.materials.size());
    auto& positions=result->positions;
    auto& sortedIndices=result->sortedIndices;
    for(size_t i=0;i<result->rows.size();i++) {
        const auto h=p+table+80*i;
        const UINT vertices=Field<uint16_t>(h,2), stride=h[14];
        const UINT sub=Field<UINT>(h,16), first=Field<UINT>(h,28), count=Field<UINT>(h,32);
        const INT base=Field<INT>(h,36);
        const int64_t start=int64_t(sub)+base;
        if(start<0||stride<12||vertices<3||!count||count%3||uint64_t(first)+count>(bytes.size()-ib)/2)continue;
        const auto offset=vb+Field<UINT>(h,20)+uint64_t(start)*stride;
        if(offset>ib || uint64_t(vertices-1)*stride+12>ib-offset)continue;
        if((positions.size()+uint64_t(count)+3)*sizeof(Position)+(sortedIndices.size()+uint64_t(count))*sizeof(uint16_t)>remaining){exhausted=true;return {};}
        std::vector<Position> points(vertices);
        bool valid=true;
        for(UINT j=0;j<vertices;++j) {
            const auto pos=p+offset+size_t(j)*stride;
            const float x=Field<float>(pos,0),y=Field<float>(pos,4),z=Field<float>(pos,8);
            if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)){valid=false;break;}
            points[j]={y,.064f*std::sin(.075f*x+.038f*z)+.024f*std::sin(.33f*x+.09f*y+.23f*z),0};
        }
        if(!valid)continue;
        while(positions.size()%4)positions.push_back({});
        const auto before=positions.size();
        std::array<float,3> lower{FLT_MAX,FLT_MAX,FLT_MAX},upper{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        for(UINT j=0;j<count;++j) {
            UINT index=Field<uint16_t>(p+ib,2ull*(uint64_t(first)+j));
            if(index<sub||index-sub>=vertices){valid=false;break;}
            const auto v=points[index-sub];positions.push_back(v);
            const auto pos=p+offset+size_t(index-sub)*stride;
            for(unsigned axis=0;axis<3;++axis) {
                float value=Field<float>(pos,4*axis);
                lower[axis]=std::min(lower[axis],value);upper[axis]=std::max(upper[axis],value);
            }
        }
        const float low=lower[1],high=upper[1];
        if(!valid){positions.resize(before);continue;}
        const float span=std::max({upper[0]-lower[0],high-low,upper[2]-lower[2]});
        if(!(span>0.00001f)||!std::isfinite(span)){positions.resize(before);continue;}
        for(UINT j=0;j<count;++j) {
            const UINT index=Field<uint16_t>(p+ib,2ull*(uint64_t(first)+j));
            const auto pos=p+offset+size_t(index-sub)*stride;
            uint32_t packed=0;
            for(unsigned axis=0;axis<3;++axis) {
                const float local=((Field<float>(pos,4*axis)-lower[axis])-.5f*(upper[axis]-lower[axis]))/span;
                packed|=uint32_t(std::lround(1023.f*std::clamp(local+.5f,0.f,1.f)))<<(axis*10);
            }
            positions[before+j].crystal=packed;
        }
        auto& row=result->rows[i];
        row.first=first;row.count=count;row.base=base;row.positionOffset=static_cast<UINT>(before);
        row.low=low;row.inverseHeight=high-low>.00001f?1.f/(high-low):0.f;row.sortedFirst=static_cast<UINT>(sortedIndices.size());
        std::vector<std::pair<float,UINT>> order;
        order.reserve(count/3);
        for(UINT j=0;j<count;j+=3) {
            float level=0;
            for(UINT k=0;k<3;++k) {
                const auto& v=positions[before+j+k];
                const float y=std::clamp((v.height-low)*row.inverseHeight,0.f,1.f);
                level+=Level(v,std::clamp(y+4.f*y*(1.f-y)*v.ripple,0.f,1.f),style);
            }
            order.emplace_back(level/3.f,j);
        }
        std::sort(order.begin(),order.end());
        if(style!=Style::Silver){
            const float startLevel=order.front().first;
            const float range=order.back().first-startLevel;
            if(range>0.00001f)for(auto& t:order)t.first=.01f+.98f*(t.first-startLevel)/range;
            else for(auto& t:order)t.first=.5f;
        }
        row.thresholds.reserve(order.size());
        for(const auto& [level,j]:order) {
            row.thresholds.push_back(level);
            for(UINT k=0;k<3;++k)sortedIndices.push_back(Field<uint16_t>(p+ib,2ull*(uint64_t(first)+j+k)));
        }
    }
    if(positions.empty())return {};
    return result;
}
} // namespace worlddiff::dissolve::geometry
