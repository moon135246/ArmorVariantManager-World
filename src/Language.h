#pragma once
#include <algorithm>
#include <atomic>
#include <iterator>
#include <string>
#include <string_view>

namespace worlddiff::i18n {
// The worker owns binding. The Hub UI callback only publishes a language.
// Never persist the platform's selection over a standalone preference.
enum class Language { None, Chinese, English };
inline std::atomic<Language> local{Language::Chinese}, host{Language::None};
inline std::atomic<bool> bound{}, latinOnly{}; // A display override only, never saved.
inline bool Managed(){return bound.load() && host.load()!=Language::None;}
inline bool English(){return latinOnly.load() || (Managed()?host.load():local.load())==Language::English;}

struct Translation {std::string_view zh;const char* en;};
inline constexpr Translation catalog[]={
#include "English.inl"
};
inline const char* Lookup(std::string_view zh){
 auto it=std::lower_bound(std::begin(catalog),std::end(catalog),zh,
    [](const Translation& pair,std::string_view value){return pair.zh<value;});
 return it!=std::end(catalog)&&it->zh==zh?it->en:nullptr;
}
// Only pass built-in display strings. Never look up user input or resource IDs.
inline const char* Tr(const char* zh){
 if(English()&&zh)if(auto en=Lookup(zh))return en;
 return zh;
}

// Messages outlive the frame and can originate on the worker. Translate only
// known envelopes at display time, leaving inserted names and paths intact.
inline std::string Message(std::string_view value){
 if(!English()||value.empty())return std::string(value);
 if(auto en=Lookup(value))return en;
 for(auto prefix:{"已应用：","已载入装备预设：","已录制：","面板快捷键已保存：","快捷键已保存：","已创建方案：","已保存方案：",
                  "装备预设已被外部修改：","装备预设已被外部删除：","预设超过容量限制或无法重新读取，原文件已保留：",
                  "预设文件读取失败，已停止保存：","预设文件保存失败：","无法读取模板文件：","已保留旧外观草稿，位置为 Backups/"})
  if(value.starts_with(prefix))return Tr(prefix)+std::string(value.substr(std::string_view(prefix).size()));
 for(auto [before,after]:{std::pair{"快捷键已用于「","」，请换一个按键。"},
                          std::pair{"面板键与预设方案「","」冲突，请先修改该方案的快捷键。"}}){
  if(value.starts_with(before)&&value.ends_with(after)){
   const auto n=std::string_view(before).size();
   return Tr(before)+std::string(value.substr(n,value.size()-n-std::string_view(after).size()))+Tr(after);
  }
 }
 for(auto [before,after]:{std::pair{"第 "," 字符 · "},std::pair{"进阶 INI 第 "," 行 · "},std::pair{"进阶 INI Rule"," · "}}){
  if(!value.starts_with(before))continue;
  const auto n=std::string_view(before).size(),end=value.find(after,n);
  if(end!=value.npos)return Tr(before)+std::string(value.substr(n,end-n))+Tr(after)+Message(value.substr(end+std::string_view(after).size()));
 }
 constexpr std::string_view failed="换装前保存失败。";
 if(value.starts_with(failed))return Tr(failed.data())+Message(value.substr(failed.size()));
 if(value.starts_with("已从模板 ")){
  std::string msg(value);
  for(auto token:{"已从模板 "," 导入 → ","，保存为 ","；有 "," 条记录已保留，当前未应用"}){
   auto pos=msg.rfind(token);
   if(pos!=msg.npos)msg.replace(pos,std::string_view(token).size(),Tr(token));
  }
  return msg;
 }
 for(auto token:{"，未能记住其余分组的选择","，主列表已添加「基础预设」","，变身已启用","，预设快捷键已暂停","，恢复差分控制后生效","，全局设置保存失败，将自动重试","。已按磁盘文件重新识别。"," 数值无效"})
  if(value.ends_with(token))return Message(value.substr(0,value.size()-std::string_view(token).size()))+Tr(token);
 return std::string(value);
}
}
