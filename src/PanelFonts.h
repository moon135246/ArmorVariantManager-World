// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <bitset>
#include <filesystem>
#include <fstream>
#include <vector>
#include "Language.h"
#include "imgui.h"
#include "imgui_internal.h"
#pragma comment(lib,"bcrypt.lib")

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace worlddiff::fonts {
namespace fs=std::filesystem;
enum FontChoice : int { Unavailable, YaHei, Supplement, Deng, Jheng, Hei, Song, Kai, Fang,
                        Noto, SourceHan, Segoe, Arial, Default };
struct Family {
    FontChoice id;
    const wchar_t *regular,*bold,*editor;
};
inline constexpr Family families[]={
    {YaHei,L"msyh.ttc",L"msyhbd.ttc",L"Microsoft YaHei UI"},
    {Supplement,nullptr,nullptr,L"Noto Sans SC"},
    {Deng,L"Deng.ttf",L"Dengb.ttf",L"DengXian"},
    {Jheng,L"msjh.ttc",L"msjhbd.ttc",L"Microsoft JhengHei"},
    {Noto,L"NotoSansSC-Regular.otf",L"NotoSansSC-Bold.otf",L"Noto Sans SC"},
    {SourceHan,L"SourceHanSansSC-Regular.otf",L"SourceHanSansSC-Bold.otf",L"Source Han Sans SC"},
    {Hei,L"simhei.ttf",nullptr,L"SimHei"},
    {Song,L"simsun.ttc",nullptr,L"SimSun"},
    {Kai,L"simkai.ttf",nullptr,L"KaiTi"},
    {Fang,L"simfang.ttf",nullptr,L"FangSong"},
    {Segoe,L"segoeui.ttf",L"segoeuib.ttf",L"Segoe UI"},
    {Arial,L"arial.ttf",L"arialbd.ttf",L"Arial"}
};
inline const wchar_t* Editor(FontChoice id) {
    for(auto& face:families)if(face.id==id)return face.editor;
    return L"Segoe UI";
}
inline fs::path WindowsFontDirectory(){
    wchar_t path[MAX_PATH]{};
    const UINT n=GetWindowsDirectoryW(path,MAX_PATH);
    if(!n||n>=MAX_PATH)return {};
    return fs::path(path)/L"Fonts";
}
inline fs::path SupplementDirectory(){
    std::wstring path(32768,L'\0');
    DWORD n=GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase),path.data(),static_cast<DWORD>(path.size()));
    if(!n||n>=path.size())return {};
    path.resize(n);
    return fs::path(path).parent_path()/L"WorldDiff"/L"Fonts";
}

// Only pass our exact two OTFs to stb/GDI. Read and hash the same in-memory
// bytes used for rendering. Never search the working directory or install fonts.
struct Pair {
    std::vector<unsigned char> regular,bold;
    explicit operator bool() const {return !regular.empty()&&!bold.empty();}
};
inline Pair ReadPair(const fs::path& dir) noexcept try {
    if(dir.empty())return {};
    auto read=[&](const wchar_t* file,size_t size,const char* digest,std::vector<unsigned char>& bytes){
        std::ifstream in(dir/file,std::ios::binary|std::ios::ate);
        if(!in||in.tellg()!=static_cast<std::streamoff>(size))return false;
        bytes.resize(size);
        in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(bytes.data()),size))return false;
        unsigned char hash[32]{};
        if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,bytes.data(),static_cast<ULONG>(size),hash,32)<0)return false;
        constexpr char hex[]="0123456789abcdef";
        for(size_t i=0;i<32;i++)
            if(hex[hash[i]>>4]!=digest[2*i]||hex[hash[i]&15]!=digest[2*i+1])return false;
        return true;
    };
    Pair p;
    if(!read(L"Regular.otf",8331336,"faa6c9df652116dde789d351359f3d7e5d2285a2b2a1f04a2d7244df706d5ea9",p.regular)||
       !read(L"Bold.otf",8543168,"c6cb5a93abaa9edc8ee7463b7ebb7f42d618d40e6ed2f7a5371c97b0b64767c0",p.bold))return {};
    return p;
}catch(...){return {};}
inline const Pair& Installed(){
    static const Pair p=ReadPair(SupplementDirectory());
    return p;
}

inline ImFont* Add(ImFontAtlas& atlas,const fs::path& dir,const wchar_t* file,
                   const ImWchar* ranges,ImFont* merge=nullptr,const std::vector<unsigned char>* bytes=nullptr){
    ImFontConfig config;
    config.Flags|=ImFontFlags_NoLoadError;
    config.MergeMode=merge!=nullptr;
    config.DstFont=merge;
    if(bytes){
        config.FontDataOwnedByAtlas=false;
        return atlas.AddFontFromMemoryTTF(const_cast<unsigned char*>(bytes->data()),static_cast<int>(bytes->size()),22.f,&config,ranges);
    }
    if(!file||dir.empty())return nullptr;
    auto path=dir/file;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data)||data.nFileSizeHigh||
       data.nFileSizeLow<=100||data.nFileSizeLow>64u*1024*1024)return nullptr;
    auto u8=path.u8string();
    return atlas.AddFontFromFileTTF(reinterpret_cast<const char*>(u8.c_str()),22.f,&config,ranges);
}
inline const std::wstring& Required(){
    static const std::wstring chars=[]{
        std::wstring all;
        for(const auto& item:i18n::catalog){
            const auto count=static_cast<int>(item.zh.size());
            const size_t pos=all.size();
            all.resize(pos+count);
            int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,item.zh.data(),count,all.data()+pos,count);
            all.resize(pos+n);
        }
        std::sort(all.begin(),all.end());
        all.erase(std::unique(all.begin(),all.end()),all.end());
        return all;
    }();
    return chars;
}
inline bool Covers(ImFont* font,bool chinese){
    if(!font)return false;
    for(int i=32;i<=126;i++)if(!font->IsGlyphInFont(static_cast<ImWchar>(i)))return false;
    if(chinese)for(wchar_t c:Required())
        if(c>126&&c!=0x2212&&!font->IsGlyphInFont(c))return false;
    return true;
}
inline void Symbols(ImFontAtlas& atlas,ImFont* font,const fs::path& dir,const ImWchar* ranges){
    if(font->IsGlyphInFont(0x2212))return;
    for(auto file:{L"segoeui.ttf",L"seguisym.ttf",L"arial.ttf"})
        if(Add(atlas,dir,file,ranges,font)&&font->IsGlyphInFont(0x2212))return;
    font->AddRemapChar(0x2212,'-');
}

// Each renderer has its own pending set. Only attach extra sources between
// frames, never while ImGui is walking glyphs, and try each source at most once.
struct Fallbacks {
    enum { SymbolsFile, Korean, Han, Count };
    std::bitset<65536> seen;
    std::bitset<Count> pending,tried;
    void Observe(ImFontAtlas& atlas,std::string_view text){
        if(atlas.Fonts.empty()||text.empty()||tried.all())return;
        for(size_t i=0;i<text.size();){
            if(static_cast<unsigned char>(text[i])<128){++i;continue;}
            unsigned c=0;
            int n=ImTextCharFromUtf8(&c,text.data()+i,text.data()+text.size());
            if(n<=0)break;
            i+=n;
            if(c>=65536||c==0xfffd||seen.test(c))continue;
            seen.set(c);
            if(std::all_of(atlas.Fonts.begin(),atlas.Fonts.end(),[&](ImFont* f){return f->IsGlyphInFont(static_cast<ImWchar>(c));}))continue;
            auto file=c>=0xac00&&c<=0xd7af?Korean:c>=0x3400&&c<=0xfaff?Han:SymbolsFile;
            if(!tried.test(file))pending.set(file);
        }
    }
    void Apply(ImFontAtlas& atlas,const fs::path& dir=WindowsFontDirectory()){
        if(!pending.any()||atlas.Locked)return;
        constexpr const wchar_t* files[]={L"seguisym.ttf",L"malgun.ttf",L"simsun.ttc"};
        for(int i=0;i<Count;i++)if(pending.test(i)){
            tried.set(i);pending.reset(i);
            for(auto* font:atlas.Fonts)Add(atlas,dir,files[i],nullptr,font);
        }
    }
};
inline void Observe(std::string_view text){
    if(!ImGui::GetCurrentContext())return;
    auto& atlas=*ImGui::GetIO().Fonts;
    if(auto* state=static_cast<Fallbacks*>(atlas.UserData))state->Observe(atlas,text);
}

inline FontChoice LoadPanelFonts(ImFontAtlas& atlas,const ImWchar* ranges=nullptr,
                                 const fs::path& dir=WindowsFontDirectory(),const Pair* fixture=nullptr){
    for(const auto& family:families){
        const bool chinese=family.id!=Segoe&&family.id!=Arial;
        const Pair* pack=family.id==Supplement?(fixture?fixture:&Installed()):nullptr;
        if(pack&&!*pack)continue;
        auto* regular=Add(atlas,dir,family.regular,ranges,nullptr,pack?&pack->regular:nullptr);
        if(!regular)continue;
        if(!Covers(regular,chinese)){atlas.RemoveFont(regular);continue;}
        if(chinese)Symbols(atlas,regular,dir,ranges);
        auto* bold=Add(atlas,dir,family.bold,ranges,nullptr,pack?&pack->bold:nullptr);
        if(bold){
            if(!Covers(bold,chinese))atlas.RemoveFont(bold);
            else if(chinese)Symbols(atlas,bold,dir,ranges);
        }
        i18n::latinOnly=!chinese;
        return family.id;
    }
    i18n::latinOnly=true;
    ImFontConfig config;config.SizePixels=22.f;
    return atlas.AddFontDefault(&config)?Default:Unavailable;
}
}
