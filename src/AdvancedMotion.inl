// Included by Profiles.cpp. Interpret only declarative visibility settings.
// Never use the reference controller's hooks, paths, key bindings or addresses.
namespace advanced {
constexpr size_t MaxBytes=1024*1024;
constexpr size_t MaxRules=128;
std::string_view Trim(std::string_view value){
 auto begin=value.find_first_not_of(" \t\r");
 if(begin==value.npos)return {};
 return value.substr(begin,value.find_last_not_of(" \t\r")-begin+1);
}
bool Integer(std::string_view value,int& result){
 int base=10;
 if(value.starts_with("0x")||value.starts_with("0X")){value.remove_prefix(2);base=16;}
 if(value.empty())return false;
 const auto parsed=std::from_chars(value.data(),value.data()+value.size(),result,base);
 return parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size();
}
struct Filter {
 const char* key;
 const char* name;
 const char* comparison;
 int maximum;
};
constexpr Filter filters[]={
 {"WeaponType","武器","==",13},
 {"Spirit","气刃","==",3},{"SpiritMin","气刃",">=",3},{"SpiritMax","气刃","<=",3},
 {"LmtMin","动作",">=",2147483647},{"LmtMax","动作","<=",2147483647},
 {"Demon","鬼人化","==",1},{"DemonMin","鬼人化",">=",1},{"DemonMax","鬼人化","<=",1},
 {"Archdemon","鬼人强化","==",1},
 {"HealthPercentAbove","血量",">",100},{"HealthPercentMin","血量",">=",100},{"HealthPercentMax","血量","<=",100}
};
using Values=std::map<std::string_view,std::string_view>;
bool Number(std::string_view value,const Filter& filter,std::string& text){
 if(filter.maximum==100){
  if(value.empty())return false;
  double percent=0;
  const auto result=std::from_chars(value.data(),value.data()+value.size(),percent,std::chars_format::fixed);
  if(result.ec!=std::errc{}||result.ptr!=value.data()+value.size()||!(percent>=0&&percent<=100))return false;
  // Retain the player's decimals without rounding them through a string stream.
  text=value;
  if(text.front()=='.')text="0"+text;
  if(text.back()=='.')text+="0";
 }else{
  int n=0;
  if(!Integer(value,n)||n<0||n>filter.maximum)return false;
  text=filter.maximum==13?WeaponName(n):std::to_string(n);
 }
 return true;
}
std::string MakeRule(const Values& values,int& id,AdvancedRule& rule){
 auto read=[&](const char* key,int& value,int maximum){
  auto it=values.find(key);
  return it!=values.end()&&Integer(it->second,value)&&value>=0&&value<=maximum;
 };
 int show=0,latch=0;
 if(!read("Id",id,65535))return "缺少有效的 Id";
 if(!read("Return",show,1))return "Return 需填 0 或 1";
 if(values.contains("LatchUntilReset")&&!read("LatchUntilReset",latch,1))return "LatchUntilReset 需填 0 或 1";
 rule.show=show!=0;rule.latch=latch!=0;
 std::string condition;
 for(const auto& filter:filters){
  auto it=values.find(filter.key);
  if(it==values.end()||it->second=="-1"||(filter.maximum==100&&it->second=="-1.0"))continue;
  std::string number;
  if(!Number(it->second,filter,number))return std::string(filter.key)+" 数值无效";
  if(!condition.empty())condition+=" && ";
  condition+=filter.name;condition+=' ';condition+=filter.comparison;condition+=' ';condition+=number;
 }
 if(!CompileCondition(condition.empty()?"始终":condition,rule.when))return "条件过长或格式错误";
 return {};
}
AdvancedTable Error(const std::string& message){
 AdvancedTable result;result.error=message;return result;
}
}

AdvancedTable ParseAdvancedRules(std::string_view text){
 using namespace advanced;
 if(text.size()>MaxBytes||text.find('\0')!=text.npos)return Error("进阶 INI 过大或编码不支持");
 if(text.starts_with("\xef\xbb\xbf"))text.remove_prefix(3);
 std::map<int,Values> sections;
 bool global=false;
 int current=0;
 AdvancedTable result;
 size_t lineNumber=0;
 while(!text.empty()){
  ++lineNumber;
  const auto end=text.find('\n');
  auto line=text.substr(0,end);
  text.remove_prefix(end==text.npos?text.size():end+1);
  line=Trim(line.substr(0,line.find_first_of(";#")));
  if(line.empty())continue;
  auto fail=[&](const char* message){return Error("进阶 INI 第 "+std::to_string(lineNumber)+" 行 · "+message);};
  if(line.front()=='['){
   if(line.back()!=']')return fail("段名不完整");
   const auto section=Trim(line.substr(1,line.size()-2));
   global=section=="VisualController";
   current=0;
   if(section.starts_with("Rule")){
    const auto identifier=section.substr(4);
    if(identifier.find_first_not_of("0123456789")!=identifier.npos||!Integer(identifier,current)||current<=0)
     return fail("Rule 编号必须为正整数");
    if(sections.size()>=MaxRules)return fail("超过 128 条规则，请精简后再导入");
    if(!sections.try_emplace(current).second)return fail("Rule 编号重复");
   }
   continue;
  }
  const auto eq=line.find('=');
  if(eq==line.npos){if(current)return fail("规则缺少等号");continue;}
  const auto key=Trim(line.substr(0,eq)),value=Trim(line.substr(eq+1));
  if(global&&key=="IdOffset"){
   int offset=0;if(!Integer(value,offset)||offset!=4)return fail("仅支持默认网格 ID 布局");
  }
  if(global&&key=="Enabled")result.sourceEnabled=value!="0";
  if(!current)continue;
  if(key!="Id"&&key!="Return"&&key!="LatchUntilReset"&&
     std::none_of(std::begin(filters),std::end(filters),[&](auto& filter){return key==filter.key;}))
   return fail("存在不支持的条件字段，未导入");
  if(!sections.at(current).emplace(key,value).second)return fail("同一规则内字段重复");
 }
 // Sparse numeric order, even if Rule100 precedes Rule9 in the file.
 for(const auto& [number,values]:sections){
  if(values.contains("Id")&&values.at("Id")=="-1")continue;
  AdvancedRule rule;rule.number=number;
  int id=0;
  const auto error=MakeRule(values,id,rule);
  if(!error.empty())return Error("进阶 INI Rule"+std::to_string(number)+" · "+error);
  result.rules[static_cast<uint16_t>(id)].push_back(std::move(rule));
 }
 if(result.rules.empty())return Error("进阶 INI 中没有可导入的规则");
 return result;
}

const AdvancedTable& DefaultAdvancedRules(){
 // MHWI-VisualControllerExtended 1.4.0, including the gap at Rules 13–21.
 // IDs 32–35 stay with the existing sword/glaive controller by default.
 static const auto defaults=[]{
  AdvancedTable table;
  auto add=[&](uint16_t id,int number,const char* when,bool show,bool latch=false){
   AdvancedRule rule;rule.number=number;rule.show=show;rule.latch=latch;
   if(!CompileCondition(when,rule.when))table.error="内置进阶规则无效";
   table.rules[id].push_back(std::move(rule));
  };
  auto pair=[&](uint16_t id,int number,const char* when,bool show=true,bool latch=false){
   add(id,number,when,show,latch);add(id,number+1,"始终",!show);
  };
  pair(22,1,"武器 == 双刀 && 鬼人化 == 1");
  pair(23,3,"武器 == 双刀 && 鬼人强化 == 1");
  pair(24,5,"武器 == 双刀 && 鬼人化 == 1",false);
  pair(25,7,"武器 == 双刀 && 鬼人强化 == 1",false);
  pair(30,9,"动作 <= 32767");
  pair(31,11,"动作 >= 32768");
  pair(36,22,"武器 == 太刀 && 气刃 >= 1");
  pair(37,24,"武器 == 太刀 && 气刃 >= 2");
  pair(38,26,"武器 == 太刀 && 气刃 >= 1",false);
  pair(39,28,"武器 == 太刀 && 气刃 >= 2",false);
  pair(40,30,"武器 == 太刀 && 气刃 == 3",false);
  pair(42,32,"血量 <= 0");
  pair(43,34,"血量 > 0 && 血量 <= 25");
  pair(44,36,"血量 > 25 && 血量 <= 50");
  pair(45,38,"血量 > 50 && 血量 <= 75");
  pair(46,40,"血量 > 75 && 血量 <= 100");
  pair(47,42,"血量 <= 25",true,true);
  pair(48,44,"血量 <= 50",true,true);
  pair(49,46,"血量 <= 75",true,true);
  pair(52,48,"血量 <= 0",false);
  pair(53,50,"血量 <= 25",false,true);
  pair(54,52,"血量 <= 50",false,true);
  pair(55,54,"血量 <= 75",false,true);
  add(50,56,"武器 == 太刀 && 气刃 == 3",true);
  add(50,57,"武器 == 双刀 && 鬼人强化 == 1",true);
  add(50,58,"始终",false);
  return table;
 }();
 return defaults;
}

namespace advanced {
AdvancedTable ReadIni(const std::filesystem::path& path,bool& fromIni){
 std::error_code error;
 const auto status=std::filesystem::symlink_status(path,error);
 fromIni=status.type()!=std::filesystem::file_type::not_found;
 if(!fromIni)return DefaultAdvancedRules();
 if(error||!std::filesystem::is_regular_file(path,error))return Error("进阶 INI 无法读取");
 const auto size=std::filesystem::file_size(path,error);
 if(error||size>MaxBytes)return Error("进阶 INI 无法读取或超过 1 MB");
 std::ifstream input(path,std::ios::binary);
 std::string text(static_cast<size_t>(size),'\0');
 if(!input||!input.read(text.data(),static_cast<std::streamsize>(size))||input.peek()!=EOF||input.bad())
  return Error("读取进阶 INI 失败，请稍后重试");
 return ParseAdvancedRules(text);
}
}
