#include "race/skin.hpp"
#include "render/skin_geometry.hpp"
#include "core/json.hpp"

#include <charconv>
#include <cstdio>
#include <map>
#include <regex>
#include <set>

namespace forzero {
const JsonValue& skin_data();
namespace {
using namespace skin;
using J = JsonValue;
using A = J::Array;
using S = std::string;
using namespace std::string_literals;

void check(bool ok,const S& msg="字段格式错误") { if (!ok) throw std::runtime_error(msg); }
J str(S s){return J::make_string(std::move(s));}
J num(double x){return J::make_number(x);}
const J& get(const J& j,std::string_view k) {
    static const J none;
    auto p=j.find(k);
    return p?*p:none;
}
S text(const J& j,const S& k,const S& fallback=""){
    auto& v=get(j,k);
    check(v.is_null()||v.is_string(),k+" 应为文字");
    return v.is_null()?fallback:v.str_val;
}
void erase(J& obj,const S& key){std::erase_if(obj.obj_val,[&](const auto& p){return p.first==key;});}
const A& list(const J& j,std::size_t lo,std::size_t hi){
    check(j.is_array()&&j.arr_val.size()>=lo&&j.arr_val.size()<=hi,"数组长度超出范围");
    return j.arr_val;
}
const A& array(const J& obj,std::string_view key,int max){
    static const A empty;
    return obj.has(key)?list(obj.at(key),0,max):empty;
}
double range(const J& j,double lo,double hi){
    check(j.is_number()&&j.num_val>=lo&&j.num_val<=hi,"数值超出范围");
    return j.num_val;
}
double range(const J& j,const J& rule){return range(j,rule.arr_val[0].num_val,rule.arr_val[1].num_val);}
double val(const J& o,const S& k,double lo,double hi,double d){
    return get(o,k).is_null()?d:range(o.at(k),lo,hi);
}
int integer(double n){check(n==std::floor(n),"应为整数");return int(n);}
int idx(const J& j,int n){return integer(range(j,0,n-1));}
V point(const A& v,double lo=-2.5,double hi=2.5){
    return {range(v.at(0),lo,hi),range(v.at(1),lo,hi),range(v.at(2),lo,hi)};
}
V vec(const J& j,double lo=-2.5,double hi=2.5){return point(list(j,3,3),lo,hi);}
bool one(const S& key,std::initializer_list<const char*> names){
    return std::find(names.begin(),names.end(),key)!=names.end();
}
bool contains(const J& list,const S& name){
    return std::any_of(list.arr_val.begin(),list.arr_val.end(),[&](auto& j){return j.str_val==name;});
}
S trim(const S& s){
    auto i=s.find_first_not_of(" \t\r\n");
    return i==S::npos?"":s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
}
S lower(S s){for(char& c:s)if(c>='A'&&c<='Z') c+='a'-'A';return s;}
int units(const S& s){
    int n=0;
    for(unsigned char c:s)n+=c>=240?2:c<128||c>=192;
    return n;
}
void data_only(const J& j,bool strict,int depth=0){
    check(depth<=12,"模型嵌套过深");
    if(j.is_string()) {
        check(!strict||units(j.str_val)<=128,"文字超长");
        check(std::none_of(j.str_val.begin(),j.str_val.end(),[](unsigned char c){return c<32;}),"文字含控制字符");
    }
    if(j.is_number())check(std::isfinite(j.num_val));
    std::set<S> keys;
    for(auto& [k,v]:j.obj_val){
        check(keys.insert(k).second,"重复字段 "+k);
        check(!one(k,{"__proto__","constructor","prototype","script","src","url","shader"}),"不支持的字段 "+k);
        data_only(v,strict,depth+1);
    }
    for(auto& e:j.arr_val)data_only(e,strict,depth+1);
}
S digest(const S& s){
    std::uint32_t hash=2166136261u;
    for(std::size_t i=0;i<s.size();++i){
        unsigned c=(unsigned char)s[i];
        if(c>=128){
            int n=c<224?1:c<240?2:3;
            c&=0x7f>>(n+1);
            while(n--){check(++i<s.size()); c=c*64+(s[i]&63);}
        }
        hash=(hash^c)*16777619u;
    }
    char buf[24];std::snprintf(buf,sizeof(buf),"fnv1a-%08x",unsigned(hash));
    return buf;
}
// Match JSON.stringify's shortest decimal spelling for tiny coordinates.
S canonical(const J& j){
    if(j.is_number()&&std::abs(j.num_val)<1e-4&&j.num_val!=0){
        char buf[64];
        auto r=std::to_chars(buf,buf+sizeof buf,j.num_val,std::abs(j.num_val)>=1e-6?std::chars_format::fixed:std::chars_format::scientific);
        S out(buf,r.ptr);
        auto i=out.find("e-0");
        if(i!=S::npos)out.erase(i+2,1);
        return out;
    }
    if(!j.is_array()&&!j.is_object())return to_json_string(j);
    S out;
    for(auto& v:j.arr_val){if(!out.empty())out+=',';out+=canonical(v);}
    for(auto& [k,v]:j.obj_val){if(!out.empty())out+=',';out+=to_json_string(str(k))+":"+canonical(v);}
    return j.is_array()?"["+out+"]":"{"+out+"}";
}
using Palette = std::map<S,V>;
V ink(const Palette& colors,const S& name){
    auto it=colors.find(name);check(it!=colors.end(),"未知颜色 "+name);return it->second;
}
struct Bounds {
    V lo{99,99,99},hi{-99,-99,-99};
    void add(V v){
        lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
        hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
    }
    V size() const{return hi-lo;}
    V center() const{return (lo+hi)*.5;}
};
#include "skin_surfaces.inl"

void expand(const J& base,J& palette,A& parts){
    check(base.is_object(),"base 应为对象");
    const auto& data=skin_data();
    std::map<S,int> options;
    for(auto& [k,v]:base.obj_val){
        const auto& values=get(data.at("options"),k);
        check(v.is_string()&&contains(values,v.str_val),"未知的 base."+k);
        int i=1;
        for(auto& item:values.arr_val){if(item.str_val==v.str_val)break;++i;}
        options[k]=i;
    }
    auto resolve=[&](const J& index)->const J& {
        auto& pool=data.at("pool").arr_val;
        auto* p=&pool.at(index.as_int());
        while(p->has("key"))p=&pool.at(p->at("ids").arr_val.at(options[p->at("key").str_val]).as_int());
        return *p;
    };
    palette=resolve(data.at("palette"));
    for(auto& i:data.at("blocks").arr_val){
        const auto& block=resolve(i).arr_val;
        parts.insert(parts.end(),block.begin(),block.end());
    }
}
void reflect(J& p,const S& id){
    p.set("id",str(id));
    S a=text(p,"anchor");
    if(a.starts_with("left"))a="right"+a.substr(4);
    else if(a.starts_with("right"))a="left"+a.substr(5);
    if(!a.empty())p.set("anchor",str(a));
    p.set("yaw",num(-val(p,"yaw",-13,13,0)));
    auto flip=[](J& r){check(r.arr_val.size()>=3);r.arr_val[2].num_val*=-1;};
    for(auto& [k,v]:p.obj_val){
        if(one(k,{"center","from","to","bend"}))flip(v);
        if(one(k,{"vertices","sections","path","corners"}))for(auto& r:v.arr_val)flip(r);
        if(k=="faces")for(auto& f:v.arr_val)std::reverse(f.arr_val.begin(),f.arr_val.end());
        if(k=="motion")for(auto& [key,r]:v.obj_val)if(key=="pivot")flip(r);
    }
}
J motion(const J& raw,Motion& m){
    auto a=text(raw,"axis");
    check(one(a,{"x","y","z"}),"关节轴无效");
    m={a[0]-'x',vec(raw.at("pivot")),range(raw.at("amount"),-.25,.25),val(raw,"phase",-7,7,0)};
    return J::make_object({{"axis",str(a)},{"pivot",raw.at("pivot")},{"amount",num(m.amount)},{"phase",num(m.phase)}});
}
int role(const S& a,const S& id,bool v2){
    if(one(id,{"body","neck","head"}))return -1;
    if(a=="leftHand")return 0;
    if(a=="rightHand")return 1;
    if(a=="leftFoot")return 2;
    if(a=="rightFoot")return 3;
    if(v2||(!a.empty()&&a!="body"))return -1;
    static const std::regex l("(^|[_-])(left|l)($|[_-])|^left"),r("(^|[_-])(right|r)($|[_-])|^right"),
        arm("arm|hand|wrist|sleeve|forearm|shoulder|elbow|front[_-]?paw"),
        leg("leg|foot|feet|thigh|calf|shin|knee|ankle|shoe|boot|sock|hind[_-]?paw");
    bool left=std::regex_search(id,l),right=std::regex_search(id,r);
    if(left==right)return -1;
    return std::regex_search(id,arm)?int(right):std::regex_search(id,leg)?2+int(right):-1;
}


const std::map<S,S> fields{
    {"ellipsoid","center size sides"},{"box","center size"},{"bevel-box","center size"},
    {"tube","from to radius radius2 sides"},{"loft","sections sides capped"},
    {"sweep","path sides steps capped"},{"mesh","vertices faces"},{"patch","corners bend steps pixels"},
    {"decal","corners bend steps pixels"},{"extrude","outline size center"},{"wedge","size center"},
    {"ring","center radius width span steps sides"},{"arc","center radius width span steps sides"}
};

Bounds shape(Part& p,J& item,const J& scales,bool v2,const Palette& palette,int& pixels){
    S type=p.primitive;
    bool basic=one(type,{"box","bevel-box","ellipsoid","tube"});
    S key=one(type,{"prism","cone","capsule","cylinder"})?"tube":type;
    check(fields.contains(key)&&(v2||basic),"未知图元 "+type);
    if(v2){
        const S keys=" id primitive material anchor yaw roll bands pattern vertexColors finish motion joint bind "+fields.at(key)+" ";
        for(auto& [name,value]:item.obj_val)
            check(!name.empty()&&name.find(' ')==S::npos&&keys.find(" "+name+" ")!=S::npos,"未知字段 "+name);
        check(!item.has("capped")||item.at("capped").is_bool(),"capped 应为布尔值");
        if(!basic)return tessellate(p,item,palette,pixels);
        check(!item.has("bands")&&!item.has("pattern")&&!item.has("vertexColors"),"基础图元不能附带图案");
    }
    auto scale=[&](const S& k){return scales.at(k).as_number();};
    V s{scale("bodyDepthScale"),scale("heightScale"),scale("bodyWidthScale")};
    auto scaled=[&](V a){return V{-.222+(a.x+.222)*s.x,.99+(a.y-.99)*s.y,a.z*s.z};};
    V half;
    if(type=="tube"){
        p.from=scaled(vec(item.at("from")));p.to=scaled(vec(item.at("to")));
        if(v2)check(len(p.to-p.from)>.0001,"管段过短");
        double lo=v2?.002:.004,hi=v2?.205:.45;
        double r=range(item.at("radius"),lo,hi),r2=val(item,"radius2",lo,hi,r);
        p.radius=r*scale("limbRadiusScale");p.radius2=r2*scale("limbRadiusScale");
        p.center=(p.to+p.from)*.5;
        auto d=(p.to-p.from)*.5;
        double pad=std::max(p.radius,p.radius2);
        half={std::abs(d.x)+pad,std::abs(d.y)+pad,std::abs(d.z)+pad};
        item.set("radius2",num(r2));
    } else {
        bool ball=type=="ellipsoid";
        if(!v2&&!item.has("size"))item.set("size",item.at("radii"));
        p.center=scaled(vec(item.at("center")));
        V size=vec(item.at("size"),v2?.002:.004,v2?(ball?.48:.96):1.2);
        bool head=p.id.find("head")!=S::npos||p.id.find("eye")!=S::npos;
        p.size={size.x*s.x,size.y*s.y*(head?scale("headHeightScale"):1),size.z*s.z*(head?scale("headWidthScale"):1)};
        auto extent=[&](double x,double y,double z){
            x*=p.size.x;y*=p.size.y;z*=p.size.z;
            return ball?std::hypot(x,y,z):.5*(std::abs(x)+std::abs(y)+std::abs(z));
        };
        auto a=std::cos(p.yaw),b=std::sin(p.yaw),c=std::cos(p.roll),d=std::sin(p.roll);
        half={extent(a*c,-a*d,b),extent(d,c,0),extent(-b*c,b*d,a)};
    }
    if(v2&&(type=="tube"||type=="ellipsoid"))item.set("sides",num(p.sides));
    if(!v2){
        J clean=J::make_object();
        for(auto k:{"id","primitive","material","yaw","roll","anchor","from","to","radius","radius2","center","size"})
            if(item.has(k)&&((type=="tube")?!one(k,{"center","size"}):!one(k,{"from","to","radius","radius2"})))
                clean.set(k,item.at(k));
        item=std::move(clean);
    }
    return {p.center-half,p.center+half};
}

void check_v1(const Part& p,const J& j,const J& rule,V size){
    if(!one(p.id,{"body","head"}))return;
    check(p.primitive!="tube","主体和头部不能使用管段");
    auto& dims=rule.at(p.id+(p.primitive=="ellipsoid"?"Ellipsoid":"Box")).arr_val;
    auto& positions=rule.at(p.id+"Center").arr_val;
    for(int i=0;i<3;i++){
        range(j.at("size").arr_val[i],dims[i]);range(j.at("center").arr_val[i],positions[i]);
    }
    range(num(std::max({size.x,size.y,size.z})),rule.at(p.id+"Span"));
}

J accessories(const J& raw,const J& rules){
    J list=J::make_array();
    for(const auto& j:array(raw,"accessories",6)){
        S t=j.is_string()?j.str_val:text(j,"type");
        S a=text(j,"anchor",one(t,{"eye","antenna"})?"head":"body");
        check(contains(rules.at("accessories"),t)&&one(a,{"head","body","back","leftHand","rightHand"}),"未知配饰或挂点");
        J item=J::make_object({{"type",str(t)},{"anchor",str(a)},{"scale",num(val(j,"scale",.5,1.5,1))}});
        if(!get(j,"color").is_null()){
            auto color=lower(text(j,"color"));
            static const std::regex hex("#[0-9a-f]{6}");
            check(std::regex_match(color,hex),"配饰颜色无效");item.set("color",str(color));
        }
        list.arr_val.push_back(std::move(item));
    }
    return list;
}

SkinPtr parse_model(const J& raw,S& path,std::size_t bytes){
    static const auto& rules=skin_data().at("rules");
    static const auto& limits=skin_data().at("limits");
    static const auto& geo=rules.at("geometryRules");
    static const std::regex id_re(rules.at("skinIdPattern").str_val),part_re(rules.at("partIdPattern").str_val),
        part_v2("[a-z][a-z0-9_-]{0,47}"),mat_re(rules.at("materialPattern").str_val),mat_v2("[a-z][a-zA-Z0-9_-]{0,31}"),hex("#[0-9A-Fa-f]{6}");
    auto skin=std::make_shared<RiderSkin>();
    auto mesh=std::make_shared<SkinGeometry>();
    check(raw.is_object(),"需要模型对象");
    skin->version=integer(val(raw,"schemaVersion",1,2,1));
    bool v2=skin->version==2;
    data_only(raw,v2);
    const auto& model=get(raw,"model");
    const S rig=v2?"shared-rider-v2":"shared-rider-v1";
    check(text(raw,"class",v2?"model":"")=="model"&&text(raw,"rig",v2?rig:"")==rig,"模型类型或骨架不支持");
    if(v2){
        for(auto& [k,v]:raw.obj_val){
            if(v.is_number()&&limits.number_or(k,-1)==v.num_val&&limits.has(k))continue;
            check(one(k,{"schemaVersion","id","label","base","palette","parts","paint","model","class","rig","allowedVehicles",
                "triangleBudget","proportions","bounds","unlock","headMode","limbMode","animationProfile","accessories","omit","joints"}),"未知字段 "+k);
        }
        check(!raw.has("model")||(model.number_or("version",0)==2&&!raw.has("parts")),"模型版本错误");
    } else {
        check(bytes<=50000,"旧版模型超过大小限制");
        check(model.is_object()&&val(model,"version",1,1,1)==1,"旧版模型格式错误");
    }
    path="id";
    skin->id=text(raw,"id");
    if(!v2)skin->id=lower(trim(skin->id));
    check(std::regex_match(skin->id,id_re)&&skin->id!="default"&&!contains(rules.at("retiredIds"),skin->id),"模型编号无效或已保留");
    path="label";
    auto label=text(raw,"label",skin->id);
    skin->label=trim(label);
    if(v2)check(!skin->label.empty()&&units(label)<=64,"名称为空或过长");
    else if(units(skin->label)>64)skin->label=skin->id;
    path="base";
    J palette=J::make_object(),scales=rules.at("proportionDefaults"),bounds=J::make_object();
    A parts;
    if(v2&&raw.has("base"))expand(raw.at("base"),palette,parts);
    path="palette";
    if(!v2||raw.has("palette"))for(auto& [k,v]:raw.at("palette").as_object())palette.set(k,v);
    check(palette.obj_val.size()<=(v2?64:16),"颜色数量超限");
    Palette colors;
    for(auto& [k,v]:palette.obj_val){
        path="palette."+k;
        check(std::regex_match(k,v2?mat_v2:mat_re)&&v.is_string()&&std::regex_match(v.str_val,hex),"应为 #RRGGBB 颜色");
        if(!v2)v.str_val=lower(v.str_val);
        auto c=std::stoul(v.str_val.substr(1),nullptr,16);
        colors[k]={double(c>>16)/255,double(c>>8&255)/255,double(c&255)/255};
    }
    if(!v2){
        path="proportions";
        auto& values=raw.at("proportions");
        check(values.is_object());
        for(auto& [k,r]:rules.at("proportionRules").obj_val)if(values.has(k))scales.set(k,num(range(values.at(k),r)));
        path="bounds";
        for(auto& [k,r]:rules.at("boundsRules").obj_val)bounds.set(k,num(range(raw.at("bounds").at(k),r)));
        for(auto k:{"headMode","limbMode","animationProfile"})check(contains(rules.at(S(k)+"s"),text(raw,k)),S(k)+" 无效");
    }
    J joints=J::make_array();
    std::map<S,std::vector<Motion>> nodes;
    if(v2){
        path="model.joints";
        for(auto& joint:array(model.has("joints")?model:raw,"joints",24)){
            S id=text(joint,"id"),parent=text(joint,"parent");
            check(std::regex_match(id,part_v2)&&id!="constructor"&&!nodes.contains(id),"关节编号无效或重复");
            check(get(joint,"parent").is_null()||nodes.contains(parent),"父关节必须在前");
            auto& chain=nodes[id];
            if(!parent.empty())chain=nodes.at(parent);
            check(chain.size()<5,"关节层级过深");
            Motion m;
            J def=J::make_object({{"id",str(id)},{"parent",get(joint,"parent")}});
            auto fields=motion(joint,m);
            for(auto& [k,v]:fields.obj_val)def.set(k,v);
            joints.arr_val.push_back(def);
            chain.insert(chain.begin(),m);
        }
    }
    auto find_part=[&](const S& id){return std::find_if(parts.begin(),parts.end(),[&](auto& j){return text(j,"id")==id;});};
    if(v2){
        path="omit";
        std::set<S> omit;
        for(auto& id:array(raw,"omit",192)){
            check(find_part(id.as_string())!=parts.end(),"只能移除基础部件");omit.insert(id.str_val);
        }
        std::erase_if(parts,[&](auto& p){return omit.contains(text(p,"id"));});
    }
    std::set<S> ids;
    path="model.parts";
    const auto& input=v2?array(model.has("parts")?model:raw,"parts",192):list(model.at("parts"),2,72);
    for(std::size_t i=0;i<input.size();i++){
        path="model.parts["+std::to_string(i)+"]";
        J item=input[i];
        auto add=[&](const J& j){
            auto id=text(j,"id");
            check(std::regex_match(id,v2?part_v2:part_re)&&id!="constructor"&&ids.insert(id).second,"部件编号无效或重复");
            if(!v2)check(id.find("helmet")==S::npos&&id.find("backpack")==S::npos,"旧版模型不支持该部件");
            auto it=find_part(id);
            if(it==parts.end())parts.push_back(j);else *it=j;
        };
        bool mirror=v2&&item.has("mirror");
        S other=mirror?text(item,"mirror"):"";
        erase(item,"mirror");add(item);
        if(mirror){reflect(item,other);add(item);}
    }
    if(!v2)check(ids.contains("body")&&ids.contains("head"),"缺少主体或头部");
    check(parts.size()>=1&&parts.size()<=192,"部件数量超限");
    if(v2&&raw.has("paint")){
        for(auto& [k,v]:raw.at("paint").as_object()){
            path="paint."+k;
            auto it=find_part(k);
            check(it!=parts.end()&&colors.contains(v.as_string()),"未知的部件或颜色");
            it->set("material",v);erase(*it,"bands");
        }
    }


    Bounds all;
    int pixels=0;
    double glass=0,glow=0;
    bool solid=false;
    for(std::size_t i=0;i<parts.size();i++){
        J& item=parts[i];
        Part p;
        p.id=text(item,"id");
        path="model.parts["+std::to_string(i)+"] "+p.id;
        p.primitive=text(item,"primitive");
        p.color=ink(colors,text(item,"material"));
        p.anchor=text(item,"anchor",v2?"body":"");
        if(v2||item.has("anchor"))check(contains(rules.at("modelAnchors"),p.anchor),"挂点无效");
        if(v2)item.set("anchor",str(p.anchor));
        p.role=role(p.anchor,p.id,v2);
        double limit=v2?13:kTau*2;
        p.yaw=val(item,"yaw",-limit,limit,0);p.roll=val(item,"roll",-limit,limit,0);
        item.set("yaw",num(p.yaw));item.set("roll",num(p.roll));
        bool ball=p.primitive=="ellipsoid";
        p.sides=v2?integer(val(item,"sides",ball?5:3,24,ball?12:10)):(ball?16:10);
        if(v2){
            p.bind=text(item,"bind");
            if(item.has("bind"))check(one(p.bind,{"upper","lower","end"})&&p.role>=0,"肢体绑定错误");
            S finish=text(item,"finish","matte");
            check(one(finish,{"matte","metal","glass","glow"}),"表面材质无效");
            p.finish=finish=="glow"?-17:finish=="glass"?-18:finish=="metal"?-19:0;
            if(item.has("joint")){
                auto it=nodes.find(text(item,"joint"));check(it!=nodes.end(),"关节不存在");p.chain=it->second;
            }
            if(item.has("motion")){
                Motion m;
                auto def=motion(item.at("motion"),m);item.set("motion",def);p.chain.insert(p.chain.begin(),m);
            }
            check(p.chain.empty()||p.role<0,"肢体挂点不能使用关节");
        }
        auto box=shape(p,item,scales,v2,colors,pixels);
        int count=p.triangle_count();
        skin->triangles+=count;
        if(p.role>=0||!p.chain.empty())skin->dynamic_triangles+=count;
        V size=box.size(),center=box.center();
        if(v2){
            check(skin->triangles<=6000&&skin->dynamic_triangles<=1800&&pixels<=2048,"模型面数、动态面数或像素超限");
            double swing=0;
            for(auto& m:p.chain){
                V d=center-m.pivot;
                swing+=(len(V{std::abs(d.x),std::abs(d.y),std::abs(d.z)}+size*.5)+swing)*std::abs(m.amount);
            }
            check(swing<=.19,"关节运动幅度过大");
            double area=std::max({size.x*size.y,size.y*size.z,size.x*size.z});
            if(p.finish==-17)glow+=area;
            if(p.finish==-18)glass+=area;
            check(glass<=.14,"玻璃面积过大");
            if(p.role>=0)check(std::max({size.x,size.y,size.z})<=.68&&box.hi.y<=1.65,"肢体过大");
            if(p.chain.empty()&&one(p.anchor,{"body","back"})&&p.finish!=-18&&
                one(p.primitive,{"box","ellipsoid","bevel-box","loft"})&&size.x>=.14&&size.y>=.18&&size.z>=.16&&
                std::abs(center.x+.14)<.27&&center.y>=.99&&box.lo.y<=1.18&&box.hi.y>=1.13&&std::abs(center.z)<.16){
                if(p.primitive!="loft")solid=true;
                else {
                    double first=99;
                    for(auto& row:item.at("sections").arr_val)if(row.arr_val[3].num_val>=.07&&row.arr_val[4].num_val>=.08){
                        if(first==99)first=row.arr_val[1].num_val;
                        if(std::abs(first-row.arr_val[1].num_val)>=.12)solid=true;
                    }
                }
            }
            box.lo=box.lo-V{swing,swing,swing};box.hi=box.hi+V{swing,swing,swing};
            check(box.lo.x>=-.86&&box.lo.y>=.14&&box.lo.z>=-.64&&box.hi.x<=.72&&box.hi.y<=2.16&&box.hi.z<=.64,"超出骑手空间");
        } else check_v1(p,item,geo,size);
        all.add(box.lo);all.add(box.hi);
        mesh->parts.push_back(std::move(p));
    }
    path="model.bounds";
    V span=all.size();
    if(v2){
        for(auto& p:mesh->parts)if(p.finish==-17)p.intensity=glow>.14?.14/glow:1;
        check(solid,"需要可见的骑手主体");
        check(span.x<=1.36&&span.z<=1.2&&span.y>=.34,"骑手尺寸超限");
        bounds=J::make_object({{"depth",num(span.x)},{"height",num(span.y)},{"width",num(span.z)}});
    } else {
        range(num(span.x),geo.at("depth"));range(num(span.y),geo.at("height"));range(num(span.z),geo.at("width"));
        double d=bounds.at("depth").num_val,w=bounds.at("width").num_val,h=bounds.at("height").num_val;
        check(span.x<=d&&span.y<=h&&span.z<=w,"超过声明尺寸");
        for(auto v:{all.lo,all.hi})check(std::abs(v.x+.222)<=std::max(d*.72,.76)&&std::abs(v.z)<=w*.72&&std::abs(v.y-.99)<=h*.75,"偏离座位");
    }
    path="triangleBudget";
    int budget=integer(val(raw,"triangleBudget",1,v2?6000:4000,v2?6000:0));
    check(skin->triangles<=budget,"超出声明面数");
    path="allowedVehicles";
    J allowed=rules.at("vehicles");
    if(raw.has("allowedVehicles")){
        allowed=J::make_array();
        for(auto& key:list(raw.at("allowedVehicles"),1,4)){
            check(contains(rules.at("vehicles"),key.as_string()),"未知车型");
            if(contains(allowed,key.str_val)){check(!v2,"车型重复");continue;}
            allowed.arr_val.push_back(key);
        }
    }
    skin->bike=contains(allowed,"bike");skin->trail=contains(allowed,"trail");
    J out=J::make_object({{"version",num(skin->version)},{"parts",J::make_array(std::move(parts))}});
    if(v2)out.set("joints",std::move(joints));
    auto unlock=v2?J{}:get(raw,"unlock");
    check(unlock.is_null()||(unlock.is_string()&&units(unlock.str_val)<=80),"解锁条件无效");
    J spec=J::make_object({
        {"schemaVersion",num(skin->version)},{"id",str(skin->id)},{"label",str(skin->label)},{"class",str("model")},
        {"rig",str(rig)},{"palette",palette},{"proportions",scales},{"headMode",v2?str("integrated"):raw.at("headMode")},
        {"limbMode",v2?str("full"):raw.at("limbMode")},{"animationProfile",v2?str("seated-soft"):raw.at("animationProfile")},
        {"accessories",v2?J::make_array():accessories(raw,rules)},{"allowedVehicles",allowed},{"bounds",bounds},
        {"triangleBudget",num(budget)},{"model",std::move(out)},{"unlock",unlock}});
    skin->json=canonical(spec);
    check(skin->json.size()<=(v2?131072:50000),"展开后模型文件超限");
    skin->hash=digest(skin->json);
    skin->geometry=std::move(mesh);
    return skin;
}
} // namespace

SkinPtr parse_skin(std::string_view input){
    check(input.size()<=131072,"模型文件超过 128 KiB");
    S path="JSON";
    try {
        J root;
        try {root=parse_json(input);}
        catch (const std::exception&) {
            S cleaned(input);
            for(const S& token:std::array<S,7>{"\u200b","\u200c","\u200d","\u2060","&nbsp;","&#32;","&#x20;"}){
                for(auto i=cleaned.find(token);i!=S::npos;i=cleaned.find(token,i))
                    cleaned.replace(i,token.size(),token[0]=='&'?" ":"");
            }
            auto a=cleaned.find('{'),b=cleaned.rfind('}');
            check(a!=S::npos&&b!=S::npos&&a<b,"找不到模型");
            root=parse_json(cleaned.substr(a,b-a+1));
        }
        if(root.has("spec")){
            path="confidence";range(root.at(path),0,1);
            path="spec";return parse_model(root.at("spec"),path,input.size());
        }
        return parse_model(root,path,input.size());
    } catch(const std::exception& e) {
        throw std::runtime_error(path+"  "+e.what());
    }
}
} // namespace forzero
