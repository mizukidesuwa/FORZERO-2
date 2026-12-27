#include "race/story_economy.hpp"
#include "sim/part_labels.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace forzero::story_economy {
namespace {
using std::string;
using std::to_string;
constexpr int max_balance = 1'000'000'000;

void require(bool ok,const string& message="作品账本或配装无效") {
    if (!ok) throw std::runtime_error(message);
}

bool integer(const J& n,int limit) {
    return n.is_number() && n.num_val>=0 && n.num_val<=limit && std::floor(n.num_val)==n.num_val;
}

const J::Array& rows(const J& obj,const char* key) {
    static const J::Array empty;
    return obj.has(key) ? obj.at(key).as_array() : empty;
}

J& field(J& obj,const string& key) {
    for (auto& [name,value]:obj.obj_val) if (key==name) return value;
    throw std::runtime_error("作品资产字段缺失");
}

void fields(const J& obj,std::initializer_list<std::string_view> names) {
    std::set<string> seen;
    for (const auto& [key,val]:obj.as_object())
        require(std::find(names.begin(),names.end(),key)!=names.end() && seen.insert(key).second,
                "经济字段未知或重复 "+key);
}

struct Product {
    string vehicle;
    int slot;
    string part;
    int price;
    string key() const {
        return slot<0 ? vehicle : vehicle+":"+to_string(slot)+":"+part;
    }
    string label() const {
        if (slot<0) return vehicle=="bike" ? "自行车" : "越野摩托";
        auto v=parse_vehicle_id(vehicle);
        return part_labels::part_name(v,slot,part);
    }
};

std::vector<Product> products(const J& book) {
    const auto& shop=book.at("economy");
    std::vector<Product> out;
    if (auto* vehicles=shop.find("vehicles")) {
        for (const auto& [id,price]:vehicles->as_object()) out.push_back({id,-1,{},price.as_int()});
    }
    for (const auto& item:rows(shop,"parts"))
        out.push_back({item.at("vehicle").as_string(),item.at("slot").as_int(),
                       item.at("id").as_string(),item.at("price").as_int()});
    return out;
}

// Keys are stable within a single revision. Node and notification IDs are global,
// option IDs are scoped to their parent and activity branches are ordered.
template<class F>
void events(const J& book,F visit) {
    for (const auto& chapter:rows(book,"chapters")) for (const auto& n:rows(chapter,"nodes")) {
        const auto& id=n.at("id").as_string();
        visit(n,"node:"+id);
        if (n.string_or("type","")=="choice")
            for (const auto& o:rows(n,"options")) visit(o,"choice:"+id+":"+o.at("optionId").as_string());
        if (n.string_or("type","")=="activity") {
            int i=0;
            for (const auto& b:rows(n,"branches")) visit(b,"branch:"+id+":"+to_string(++i));
        }
        for (const auto& m:rows(n,"notifications"))
            for (const auto& o:rows(m,"options"))
                visit(o,"reply:"+m.at("id").as_string()+":"+o.at("optionId").as_string());
    }
}

struct Charge {
    int minimum=0,fee=0,income=0;
    bool allowed(int cash) const {
        return cash>=minimum && cash>=fee && income<=max_balance-(cash-fee);
    }
    int after(int cash) const { return cash-fee+income; }
    string text() const {
        string result;
        if (minimum) result+="需余额 "+to_string(minimum)+" 元  ";
        if (fee) result+="-"+to_string(fee)+" 元  ";
        if (income) result+="+"+to_string(income)+" 元  ";
        return result;
    }
};

Charge charge(const J& row) {
    auto get=[&](const char* key) {
        const auto* value=row.find(key);
        if (!value) return 0;
        require(amount(*value),"金额无效 "+string(key));
        return value->as_int();
    };
    return {get("minBalance"),get("fee"),get("income")};
}

bool paid(const J& state,const string& key) {
    const auto& ledger=state.at("economy").at("ledger").as_array();
    return std::any_of(ledger.begin(),ledger.end(),[&](const J& e){return e.at("key").as_string()==key;});
}

struct Effect {
    string key;
    Charge cost;
    bool settled=false;
};
Effect effect(const J& book,const J& state,const J& row) {
    Effect result{{},charge(row)};
    if (!result.cost.fee && !result.cost.income) return result;
    events(book,[&](const J& candidate,const string& key){if (&candidate==&row) result.key=key;});
    require(!result.key.empty(),"经济事件来源无效");
    result.settled=paid(state,result.key);
    if (result.settled) result.cost.fee=result.cost.income=0;
    return result;
}

bool post(J& state,const string& key,Charge cost) {
    const int cash=balance(state);
    if (!cost.allowed(cash)) return false;
    if (key.empty()) return true;
    auto& wallet=field(state,"economy");
    const auto next=J::make_number(cost.after(cash));
    field(wallet,"ledger").arr_val.push_back(J::make_object({
        {"key",J::make_string(key)},{"fee",J::make_number(cost.fee)},
        {"income",J::make_number(cost.income)},{"balance",next}}));
    wallet.set("balance",next);
    return true;
}
} // namespace

bool amount(const J& value) {return integer(value,1'000'000);}
bool enabled(const J& book) {return book.number_or("schemaVersion",0)==3 && book.has("economy");}

void validate(const J& book) {
    if (!book.has("economy")) return;
    require(enabled(book),"作品经济需要版本 3");
    const auto& shop=book.at("economy");
    fields(shop,{"initialBalance","vehicles","parts"});
    require(shop.has("initialBalance") && amount(shop.at("initialBalance")),"初始资金无效");
    if (auto* vehicles=shop.find("vehicles")) {
        fields(*vehicles,{"bike","trail"});
        for (const auto& [id,n]:vehicles->as_object()) require(amount(n),"车价无效 "+id);
    }
    std::set<string> ids;
    for (const auto& p:rows(shop,"parts")) {
        fields(p,{"vehicle","slot","id","price"});
        const auto v=p.string_or("vehicle",""), id=p.string_or("id","");
        require(shop.has("vehicles") && shop.at("vehicles").has(v),"零件车型未上架 "+v);
        require(p.has("slot") && integer(p.at("slot"),4) && p.has("price") && amount(p.at("price")),
                "零件槽位或价格无效 "+id);
        const int slot=p.at("slot").as_int();
        const auto keys=slot_option_keys(parse_vehicle_id(v),slot);
        require(id!="stock" && std::find(keys.begin(),keys.end(),id)!=keys.end() &&
                ids.insert(Product{v,slot,id,0}.key()).second,"零件无效或重复 "+id);
    }
}

void init(const J& book,J& state) {
    if (!enabled(book)) return;
    require(!state.has("economy"));
    state.set("economy",J::make_object({
        {"balance",book.at("economy").at("initialBalance")},{"ledger",J::make_array()},
        {"vehicle",J::make_string("")},{"kits",J::make_object()}}));
}

int balance(const J& state) {
    return state.has("economy") ? state.at("economy").at("balance").as_int() : 0;
}

bool allowed(const J& book,const J& state,const J& row) {
    return !enabled(book) || effect(book,state,row).cost.allowed(balance(state));
}

string detail(const J& book,const J& state,const J& row) {
    if (!enabled(book)) return {};
    auto e=effect(book,state,row);
    auto text=e.cost.text();
    if (e.settled) text+="已结算  ";
    if (!e.cost.allowed(balance(state))) text+=balance(state)<std::max(e.cost.minimum,e.cost.fee)
        ? "余额不足" : "余额将超限";
    return text;
}

bool apply(const J& book,J& state,const J& row) {
    if (!enabled(book)) return true;
    const auto e=effect(book,state,row);
    return post(state,e.settled?"":e.key,e.cost);
}

void restore(const J& book,const J& state) {
    require(state.has("economy")==enabled(book));
    if (!enabled(book)) return;
    const auto& wallet=state.at("economy");
    fields(wallet,{"balance","vehicle","ledger","kits"});
    std::map<string,Charge> sources;
    events(book,[&](const J& row,const string& key) {
        const auto c=charge(row);
        if (c.fee || c.income) sources.emplace(key,c);
    });
    for (const auto& item:products(book)) sources.emplace("buy:"+item.key(),Charge{0,item.price});
    int current=book.at("economy").at("initialBalance").as_int();
    std::set<string> seen;
    for (const auto& row:wallet.at("ledger").as_array()) {
        fields(row,{"key","fee","income","balance"});
        const auto& key=row.at("key").as_string();
        const auto it=sources.find(key);
        require(it!=sources.end() && seen.insert(key).second);
        if (key.starts_with("buy:")) {
            const auto split=key.find(':',4);
            if (split!=string::npos) require(seen.contains(key.substr(0,split)));
        }
        const Charge& c=it->second;
        require(c.allowed(current) && row.at("fee").as_number()==c.fee && row.at("income").as_number()==c.income);
        current=c.after(current);
        require(row.at("balance").as_number()==current);
    }
    require(wallet.at("balance").as_number()==current);
    const auto& active=wallet.at("vehicle").as_string();
    const auto& kits=wallet.at("kits");
    fields(kits,{"bike","trail"});
    require(active.empty() || kits.has(active));
    for (const auto& [vehicle,parts]:kits.as_object()) {
        require(seen.contains("buy:"+vehicle) && parts.as_array().size()==5);
        for (int i=0;i<5;++i) {
            const auto& id=parts.arr_val[i].as_string();
            require(id=="stock" || seen.contains("buy:"+Product{vehicle,i,id,0}.key()));
        }
    }
    for (const char* v:{"bike","trail"}) require(seen.contains(string("buy:")+v)==kits.has(v));
}

std::optional<Equipment> equipped(const J& state) {
    if (!state.has("economy")) return {};
    const auto& wallet=state.at("economy");
    const auto& id=wallet.at("vehicle").as_string();
    if (id.empty()) return {};
    Equipment out{parse_vehicle_id(id),{}};
    const auto& kit=wallet.at("kits").at(id).as_array();
    for (int i=0;i<5;++i) out.parts.slot(i)=kit.at(i).as_string();
    return out;
}

namespace {
struct Offer {
    Product item;
    bool owned,installed;
    string command() const { return (owned?"equip:":"buy:")+item.key(); }
};

std::vector<Offer> offers(const J& book,const J& state) {
    std::vector<Offer> result;
    const auto& wallet=state.at("economy");
    const auto& active=wallet.at("vehicle").as_string();
    const auto& kits=wallet.at("kits");
    for (const auto& p:products(book)) {
        if (p.slot<0) {
            result.push_back({p,kits.has(p.vehicle),active==p.vehicle});
        } else if (p.vehicle==active) {
            const auto& current=kits.at(active).as_array().at(p.slot).as_string();
            result.push_back({p,paid(state,"buy:"+p.key()),current==p.part});
        }
    }
    if (!active.empty()) {
        for (int i=0;i<5;++i) if (kits.at(active).as_array()[i].as_string()!="stock")
            result.push_back({Product{active,i,"stock",0},true,false});
    }
    return result;
}

string source(const string& key,const std::vector<Product>& shop) {
    if (key.starts_with("buy:")) {
        for (const auto& item:shop) if (key=="buy:"+item.key()) return "购买"+item.label();
    }
    const auto id=key.substr(key.find(':')+1);
    if (key.starts_with("choice:")) return "选项  "+id;
    if (key.starts_with("reply:")) return "回复  "+id;
    if (key.starts_with("branch:")) return "活动分支  "+id;
    return "节点  "+id;
}
}

JourneyPage page(const J& book,const J& state,bool ledger) {
    JourneyPage p{ledger?"作品账本":"作品车库","余额 "+to_string(balance(state))+" 元"};
    p.phone.app=HandsetContent::Workshop;
    const auto& wallet=state.at("economy");
    if (ledger) {
        p.body="初始资金 "+to_string(book.at("economy").at("initialBalance").as_int())+" 元";
        const auto shop=products(book);
        const auto& entries=wallet.at("ledger").as_array();
        for (auto it=entries.rbegin();it!=entries.rend();++it) {
            const auto& key=it->at("key").as_string();
            const auto c=charge(*it);
            const string change=c.fee || c.income ? c.text() : "免费  ";
            p.rows.push_back({source(key,shop),change+"余额 "+to_string(it->at("balance").as_int())+" 元","",false});
        }
        return p;
    }

    p.body="资金与车辆仅用于本作品。选用车辆后可购买并安装零件。";
    p.rows.push_back({"查看账本",to_string(wallet.at("ledger").arr_val.size())+" 笔收支","ledger"});
    for (const auto& offer:offers(book,state)) {
        const auto& item=offer.item;
        const bool affordable=offer.owned || balance(state)>=item.price;
        const string action=offer.installed?"":!offer.owned?"购买":item.slot<0?"选用":"安装";
        const string cost=offer.installed?"使用中":offer.owned?"已拥有":
            to_string(item.price)+" 元"+(affordable?"":"  余额不足");
        p.rows.push_back({action+item.label(),cost,offer.command(),affordable && !offer.installed});
    }
    return p;
}

bool choose(const J& book,J& state,const string& id) {
    if (!enabled(book)) return false;
    for (const auto& offer:offers(book,state)) {
        if (offer.installed || offer.command()!=id) continue;
        const auto& item=offer.item;
        auto& wallet=field(state,"economy");
        auto& kits=field(wallet,"kits");
        if (!offer.owned) {
            if (!post(state,id,{0,item.price})) return false;
            if (item.slot<0) kits.set(item.vehicle,J::make_array(J::Array(5,J::make_string("stock"))));
        } else if (item.slot<0) {
            wallet.set("vehicle",J::make_string(item.vehicle));
        } else {
            field(kits,item.vehicle).arr_val.at(item.slot)=J::make_string(item.part);
        }
        return true;
    }
    return false;
}
}
