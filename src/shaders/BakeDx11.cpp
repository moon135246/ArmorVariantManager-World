// Build-time only. Emit SM5.0 bytecode for our own effect stages, using
// the same HLSL sources as DX12. No shader files are needed at runtime.
#include "Dx11Fields.h"
#include <windows.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace worlddiff::dx11_dissolve;

std::string Read(const char* path){
    std::ifstream f(path,std::ios::binary);
    return {std::istreambuf_iterator<char>{f},std::istreambuf_iterator<char>{}};
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 1;
    auto silver=Read("src/shaders/DissolveCoverage.hlsl");
    auto amber=Read("src/shaders/AmberCrystal.hlsl");
    std::ofstream out(std::filesystem::path(argv[1]),std::ios::binary);
    if(!out||silver.empty()||amber.empty())return 1;
    std::string table="constexpr std::span<const unsigned char> bytecode[][5]={{},\n";
    for(unsigned i=1;i<=unsigned(Surface::ColorGITint);++i){
        const auto s=Surface(i);
        const auto prefix=Fields(s);
        auto build=[&](const std::string& body,const char* entry,const char* profile){
            const auto src=prefix+body;
            Microsoft::WRL::ComPtr<ID3DBlob> code,diagnostics;
            if(FAILED(D3DCompile(src.data(),src.size(),entry,nullptr,nullptr,entry,profile,
                   D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&diagnostics))||!code){
                if(diagnostics)std::cerr<<static_cast<const char*>(diagnostics->GetBufferPointer());
                return false;
            }
            const auto name=entry+std::to_string(i);
            table+=name+",";
            out<<"constexpr unsigned char "<<name<<"[]={";
            auto bytes=static_cast<const unsigned char*>(code->GetBufferPointer());
            for(size_t k=0;k<code->GetBufferSize();++k){
                if(k%32==0)out<<"\n";
                out<<unsigned(bytes[k])<<",";
            }
            out<<"\n};\n";
            return true;
        };
        table+="{";
        if(!build(silver,"CoverageGS","gs_5_0")||!build(amber,"AmberHS","hs_5_0")||
           !build(amber,"AmberDS","ds_5_0"))return 1;
        if(Lit(s)&&(!build(silver,"SilverAlbedoPS","ps_5_0")||!build(amber,"AmberAlbedoPS","ps_5_0")))return 1;
        table+="},\n";
    }
    out<<table<<"};\n";
    out.close();
    return out?0:1;
}
