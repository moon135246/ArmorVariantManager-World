// Included by Transform.cpp.
namespace worlddiff::app {
namespace expressions {
enum Field : uint8_t {
 Health,Drawn,Sheathed,Weapon,Lmt,Spirit,Demon,Archdemon,Extracts,Mask,
 Bow,Hammer,ChargeBlade,SwitchAxe,Map,HealthPoints,MaxHealth,FieldCount
};
constexpr CustomFieldInfo fields[]={
 {"hp","血量","hp <= 50","百分比 0~100，支持小数",0,100},
 {"drawn","拔刀","drawn","动作编号 >= 32768",0,1},
 {"sheathed","收刀","sheathed","动作编号 < 32768",0,1},
 {"weapon","武器","weapon == 太刀","武器中文名或 0~13",0,13},
 {"lmt","动作","lmt == 49265","动作 LMT 编号",0,2147483647},
 {"spirit","气刃","spirit >= 2","无刃 0，白 1，黄 2，红 3",0,3},
 {"demon","鬼人化","demon","双刀鬼人化，可与鬼人强化同时成立",0,1},
 {"archdemon","鬼人强化","archdemon","双刀鬼人强化",0,1},
 {"extracts","灯数","extracts == 3","操虫棍精华数量 0~3",0,3},
 {"mask","灯色","mask == 5","操虫棍灯色相加，红 1，白 2，橙 4",0,7},
 {"bow","弓蓄力","bow >= 2","未蓄力 0，一蓄至三蓄 1~3",0,3},
 {"hammer","锤蓄力","hammer == 3","大锤蓄力 0~3",0,3},
 {"chargeblade","盾斧","chargeblade == 6","剑 0，斧 1，红盾 2，红剑 3，盾剑 4，红斧 5，三红 6",0,6},
 {"switchaxe","斩斧","switchaxe == 3","斧 0，剑 1，强化斧 2，高出力 3",0,3},
 {"map","地图","map == 101","地图编号 0~65535",0,65535},
 {"health","生命值","health <= 60","当前生命值，非百分比",0,100000},
 {"maxhealth","生命上限","maxhealth >= 150","最大生命值",1,100000}
};
static_assert(std::size(fields)==FieldCount);
enum Op : uint8_t { Eq,Ne,Lt,Le,Gt,Ge,Constant,Negate,And,Or };
bool Decimal(Field field){return field==Health||field==HealthPoints||field==MaxHealth;}
double Read(Field field,const PlayerSnapshot& p){
 switch(field){
 case Health:return p.healthPercent;
 case HealthPoints:return p.health;
 case MaxHealth:return p.maxHealth;
 case Drawn:case Sheathed:{
  if(!p.savePreview&&p.lmt<0)return -1;
  const bool drawn=!p.savePreview&&p.lmt>=0x8000;
  return (field==Drawn)==drawn?1:0;
 }
 case Weapon:return p.weapon;
 case Lmt:return p.lmt;
 case Spirit:return UsesWeaponState(p,3)?p.spirit:-1;
 case Demon:return UsesWeaponState(p,2)?p.demon:-1;
 case Archdemon:return UsesWeaponState(p,2)?p.archdemon:-1;
 case Extracts:return UsesWeaponState(p,10)?ExtractCount(p.extracts):-1;
 case Mask:return UsesWeaponState(p,10)?p.extracts:-1;
 case Bow:return UsesWeaponState(p,11)?p.bowCharge-1:-1;
 case Hammer:return UsesWeaponState(p,4)?p.hammerCharge:-1;
 case ChargeBlade:return ChargeBladeState(p);
 case SwitchAxe:return SwitchAxeState(p);
 case Map:return p.map;
 default:return -1;
 }
}
bool OtherWeaponField(Field field,int weapon){
 if(weapon<0||weapon>=14)return false;
 switch(field){
 case Demon:case Archdemon:return weapon!=2;
 case Spirit:return weapon!=3;
 case Hammer:return weapon!=4;
 case SwitchAxe:return weapon!=8;
 case ChargeBlade:return weapon!=9;
 case Extracts:case Mask:return weapon!=10;
 case Bow:return weapon!=11;
 default:return false;
 }
}
bool Compare(uint8_t op,double a,double b){
 switch(op){
 case Eq:return a==b;
 case Ne:return a!=b;
 case Lt:return a<b;
 case Le:return a<=b;
 case Gt:return a>b;
 case Ge:return a>=b;
 default:return false;
 }
}
}
std::span<const CustomFieldInfo> CustomFields(){return expressions::fields;}
double ReadCustomField(size_t index,const PlayerSnapshot& p){
 using namespace expressions;
 if(!p.entity||index>=FieldCount)return -1;
 const auto x=Read(static_cast<Field>(index),p);
 return x>=fields[index].minimum&&x<=fields[index].maximum?x:-1;
}
Truth CustomExpression::Evaluate(const PlayerSnapshot& p,bool requireInputs) const {
 using namespace expressions;
 if(!Valid()||!p.entity)return Truth::Unknown;
 Truth stack[MaxSteps];size_t n=0;
 for(const auto& step:code){
  if(step.op==Negate){
   auto& a=stack[n-1];if(a!=Truth::Unknown)a=a==Truth::Yes?Truth::No:Truth::Yes;
  }else if(step.op==And||step.op==Or){
   const auto b=stack[--n];auto& a=stack[n-1];
   // Unknown is distinct from false, including under negation. A known
   // false guard (e.g. another weapon) still excludes an unavailable branch.
   const auto decisive=step.op==And?Truth::No:Truth::Yes;
   if(a==decisive||b==decisive)a=decisive;
   else if(b==Truth::Unknown)a=Truth::Unknown;
  }else if(step.op==Constant)stack[n++]=step.number?Truth::Yes:Truth::No;
  else{
   const auto x=ReadCustomField(step.field,p);
   // The INI controller checks its data dependencies before selecting a
   // fallback. Mechanics of a different weapon share storage and are only
   // relevant if the expression's weapon guard has not already ruled them out.
   if(x<0&&requireInputs&&!OtherWeaponField(static_cast<Field>(step.field),p.weapon))return Truth::Unknown;
   stack[n++]=x<0?Truth::Unknown:
       Compare(step.op,x,step.number)?Truth::Yes:Truth::No;
  }
 }
 return stack[0];
}

class ConditionParser {
 using Field=expressions::Field;
 using Op=expressions::Op;
 std::string_view input;
 size_t pos=0;
 std::string* error;
 CustomExpression program;
 bool Fail(const char* reason){
  if(error){
   size_t column=1;
   for(unsigned char c:input.substr(0,pos))if((c&0xc0)!=0x80)++column;
   *error="第 "+std::to_string(column)+" 字符 · "+reason;
  }
  return false;
 }
 void Space(){while(pos<input.size()&&input[pos]==' ')++pos;}
 bool Take(std::string_view token){
  Space();
  if(!input.substr(pos).starts_with(token))return false;
  pos+=token.size();return true;
 }
 std::string Word(){
  Space();const auto start=pos;
  while(pos<input.size()){
   const auto c=static_cast<unsigned char>(input[pos]);
   if(c<128&&!(c>='A'&&c<='Z')&&!(c>='a'&&c<='z')&&c!='_')break;
   ++pos;
  }
  std::string name(input.substr(start,pos-start));
  for(char& c:name)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
  return name;
 }
 bool Emit(Op op,Field field=expressions::Health,double value=0){
  if(program.code.size()>=CustomExpression::MaxSteps)return Fail("条件过多，请拆分规则");
  program.code.push_back({op,field,value});return true;
 }
 bool Number(Field field,double& value){
  using namespace expressions;
  Space();auto start=pos;
  if(field==Weapon){
   const auto name=Word();
   if(!name.empty()){
    for(int i=0;i<14;++i)if(name==WeaponName(i)){value=i;return true;}
    return Fail("请填写武器中文名或编号");
   }
  }
  while(pos<input.size()&&input[pos]>='0'&&input[pos]<='9')++pos;
  if(start==pos)return Fail("缺少数值");
  if(Decimal(field)&&TakeDecimal()){
   const auto decimal=pos;
   while(pos<input.size()&&input[pos]>='0'&&input[pos]<='9')++pos;
   if(decimal==pos)return Fail("小数点后缺少数字");
  }
  const auto end=input.data()+pos;
  auto parsed=std::from_chars(input.data()+start,end,value,std::chars_format::fixed);
  if(parsed.ec!=std::errc{}||parsed.ptr!=end||!(value>=fields[field].minimum&&value<=fields[field].maximum))
   return Fail("数值超出字段范围");
  if(Decimal(field))value=static_cast<float>(value);
  if(field==Health)Take("%");
  return true;
 }
 bool TakeDecimal(){if(pos==input.size()||input[pos]!='.')return false;++pos;return true;}
 bool Predicate(){
  using namespace expressions;
  const auto name=Word();
  if(name=="true"||name=="始终")return Emit(Constant,Health,1);
  if(name=="false"||name=="从不")return Emit(Constant);
  Field field=FieldCount;
  for(uint8_t i=0;i<FieldCount;++i)if(name==fields[i].key||name==fields[i].name)field=static_cast<Field>(i);
  if(name=="weapontype")field=Weapon;
  if(name=="healthpercent")field=Health;
  if(field==FieldCount)return Fail("请输入字段名或左括号");
  Op op=Eq;
  if(Take("!="))op=Ne;
  else if(Take("<="))op=Le;
  else if(Take(">="))op=Ge;
  else if(Take("<"))op=Lt;
  else if(Take(">"))op=Gt;
  else if(!Take("==")&&!Take("=")){
   if(fields[field].maximum==1)return Emit(Eq,field,1);
   return Fail("缺少比较符，例如 <= 或 ==");
  }
  double number=0;return Number(field,number)&&Emit(op,field,number);
 }
 bool Unary(int depth){
  if(depth>16)return Fail("括号或取反嵌套过深");
  if(Take("!"))return Unary(depth+1)&&Emit(expressions::Negate);
  if(!Take("("))return Predicate();
  return Disjunction(depth+1)&&(Take(")")||Fail("缺少右括号"));
 }
 bool Conjunction(int depth){
  if(!Unary(depth))return false;
  while(Take("&&"))if(!Unary(depth)||!Emit(expressions::And))return false;
  return true;
 }
 bool Disjunction(int depth){
  if(!Conjunction(depth))return false;
  while(Take("||"))if(!Conjunction(depth)||!Emit(expressions::Or))return false;
  return true;
 }
public:
 ConditionParser(std::string_view text,std::string* message):input(text),error(message){}
 bool Compile(CustomExpression& out){
  if(error)error->clear();
  if(input.size()>CustomExpression::MaxBytes)return Fail("表达式最多 512 字节");
  if(!Disjunction(0))return false;
  Space();if(pos!=input.size())return Fail("多余内容，请用 && 或 || 连接条件");
  program.source=input;out=std::move(program);return true;
 }
};
bool CompileCondition(std::string_view text,CustomExpression& out,std::string* error){
 return ConditionParser(text,error).Compile(out);
}
}
