// SPDX-License-Identifier: GPL-3.0-only
// Files below are copies in a fresh fixture directory. Never change system fonts.
#include "../src/PanelFonts.h"
#include <cstdio>
#include <stdexcept>
using namespace worlddiff;
using namespace worlddiff::fonts;
namespace {
void Check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void Native(FontChoice choice,const Pair& pack){
    HANDLE handle=nullptr;
    if(choice==Supplement){
        DWORD n=0;
        handle=AddFontMemResourceEx(const_cast<unsigned char*>(pack.regular.data()),static_cast<DWORD>(pack.regular.size()),nullptr,&n);
        Check(handle&&n,"GDI font registration");
    }
    HDC dc=CreateCompatibleDC(nullptr);
    HFONT f=CreateFontW(-22,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,Editor(choice));
    Check(dc&&f,"DC");
    auto old=SelectObject(dc,f);
    wchar_t actual[LF_FACESIZE]{};
    Check(GetTextFaceW(dc,LF_FACESIZE,actual)&&(!wcscmp(Editor(choice),actual)||
          (choice==Deng&&!wcscmp(actual,L"等线"))||(choice==Song&&!wcscmp(actual,L"宋体"))),"native family");
    if(choice==Supplement){
        std::vector<unsigned char> selected(pack.regular.size());
        DWORD size=GetFontData(dc,0,0,selected.data(),static_cast<DWORD>(selected.size()));
        Check(size==selected.size()&&selected==pack.regular,"GDI selected exact private OTF");
    }
    std::wstring sample=choice==Segoe?L"World AVM":L"World 猎龍霞 装备差分预设";
    std::vector<WORD> glyphs(sample.size());
    Check(GetGlyphIndicesW(dc,sample.c_str(),static_cast<int>(sample.size()),glyphs.data(),GGI_MARK_NONEXISTING_GLYPHS)==sample.size(),"GDI coverage");
    for(auto g:glyphs)Check(g!=0xffff,"GDI missing glyph");
    SelectObject(dc,old);DeleteObject(f);DeleteDC(dc);
    if(handle)Check(RemoveFontMemResourceEx(handle)!=0,"remove private face");
}
void Panel(const fs::path& dir,const Pair& pack,FontChoice expected,int faces,bool native=true){
    auto* ctx=ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;
    auto& atlas=*io.Fonts;
    Fallbacks pending;atlas.UserData=&pending;
    auto choice=LoadPanelFonts(atlas,atlas.GetGlyphRangesChineseSimplifiedCommon(),dir,&pack);
    std::printf("choice=%d expected=%d faces=%d sources=%d\n",int(choice),int(expected),atlas.Fonts.Size,atlas.Sources.Size);
    Check(choice==expected&&atlas.Fonts.Size==faces,"font choice");
    bool western=choice==Segoe||choice==Default;
    Check(i18n::latinOnly==western&&i18n::English()==western,"display override");
    Check(i18n::local==i18n::Language::Chinese&&i18n::host==i18n::Language::Chinese,"preference preserved");
    i18n::host=i18n::Language::English;Check(i18n::English(),"English Hub");
    i18n::host=i18n::Language::Chinese;Check(i18n::English()==western,"Chinese Hub");
    i18n::bound=false;Check(i18n::English()==western,"unbound");
    i18n::bound=true;
    if(!western){
        for(auto* face:atlas.Fonts){
            for(wchar_t c:Required())if(c>=32)Check(face->IsGlyphInFont(c),"catalog coverage");
            for(wchar_t c:std::wstring_view(L"世界 冰狼 龍霞 用户预设AB ①"))Check(face->IsGlyphInFont(c),"dynamic Chinese");
        }
        Observe("用户预设 新名称");
        Check(!pending.pending.any(),"no extra font for covered text");
        if(choice==YaHei&&fs::exists(dir/L"seguisym.ttf")&&!atlas.Fonts[0]->IsGlyphInFont(0x2713)){
            Observe("✓");Check(pending.pending.any(),"deferred missing symbol");
            pending.Apply(atlas,dir);
            Check(atlas.Fonts[0]->IsGlyphInFont(0x2713),"merged check mark");
            const int count=atlas.Sources.Size;
            Observe("✓✓");pending.Apply(atlas,dir);
            Check(!pending.pending.any()&&atlas.Sources.Size==count,"single source per fallback");
        }
    }
    unsigned char* data=nullptr;int w=0,h=0;
    atlas.GetTexDataAsRGBA32(&data,&w,&h);
    Check(data&&w>0&&h>0,"atlas");
    if(native)Native(choice,pack);
    ImGui::DestroyContext(ctx);
}
}
int main()try{
    auto root=fs::temp_directory_path()/(L"WorldDiffFonts_"+std::to_wstring(GetCurrentProcessId()));
    Check(fs::create_directory(root),"new fixture");
    auto packDir=root/L"Fonts";fs::create_directory(packDir);
    fs::copy_file("third_party/noto/NotoSansSC-Regular.otf",packDir/L"Regular.otf");
    Check(!ReadPair(packDir),"missing bold pack");
    fs::copy_file("third_party/noto/NotoSansSC-Bold.otf",packDir/L"Bold.otf");
    auto good=ReadPair(packDir);Check(bool(good),"valid optional pack");
    {std::fstream f(packDir/L"Bold.otf",std::ios::binary|std::ios::in|std::ios::out);f.put('X');}
    auto bad=ReadPair(packDir);Check(!bad,"corrupt full-length pack");
    fs::resize_file(packDir/L"Regular.otf",16);Check(!ReadPair(packDir),"truncated");
    auto fonts=WindowsFontDirectory();
    auto dir=[&](const wchar_t* name,std::initializer_list<const wchar_t*> files){
        auto p=root/name;fs::create_directory(p);
        for(auto f:files)fs::copy_file(fonts/f,p/f);
        return p;
    };
    i18n::host=i18n::local=i18n::Language::Chinese;i18n::bound=true;
    Panel(root,bad,Default,1,false);
    Panel(root,good,Supplement,2);
    if(fs::exists(fonts/L"segoeui.ttf")&&fs::exists(fonts/L"segoeuib.ttf")){
        auto en=dir(L"western",{L"segoeui.ttf",L"segoeuib.ttf"});
        fs::copy_file(en/L"segoeui.ttf",en/L"msyh.ttc");
        Panel(en,bad,Segoe,2);
        Panel(en,good,Supplement,2);
    }
    if(fs::exists(fonts/L"Deng.ttf")&&fs::exists(fonts/L"Dengb.ttf"))
        Panel(dir(L"other",{L"Deng.ttf",L"Dengb.ttf",L"segoeui.ttf"}),bad,Deng,2);
    if(fs::exists(fonts/L"simsun.ttc"))Panel(dir(L"song",{L"simsun.ttc"}),bad,Song,1);
    if(fs::exists(fonts/L"msyh.ttc")&&fs::exists(fonts/L"seguisym.ttf")){
        auto normal=dir(L"yahei",{L"msyh.ttc",L"seguisym.ttf"});
        Panel(normal,good,YaHei,1);
        if(fs::exists(fonts/L"msyhbd.ttc")){
            fs::copy_file(fonts/L"msyhbd.ttc",normal/L"msyhbd.ttc");
            Panel(normal,good,YaHei,2);
        }
    }
    std::printf("PASS %zu catalog characters, isolated packs, system fonts, GDI, glyph fallback, Hub and local preferences\n",Required().size());
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"FAIL %s\n",e.what());return 1;}
