// Compare the imported documentary fields as well as resolved joint chains and
// palette entries. A change outside a locked part can still recolor or move it.
using Locks = std::vector<std::string>;
bool locked(const Locks& ids,const std::string& id){
    return std::find(ids.begin(),ids.end(),id)!=ids.end();
}

std::string locked_part(const JsonValue& spec,const std::string& id){
    const auto& model=spec.at("model");
    const auto& palette=spec.at("palette");
    for(auto& p:model.at("parts").as_array())if(p.at("id").as_string()==id){
        auto sorted=p.obj_val;
        std::sort(sorted.begin(),sorted.end(),[](auto& a,auto& b){return a.first<b.first;});
        std::string result=to_json_string(JsonValue::make_object(std::move(sorted)));
        auto color=[&](const JsonValue& v){result+=palette.at(v.as_string()).as_string();};
        color(p.at("material"));
        for(auto k:{"vertexColors","bands","pixels"})if(auto* a=p.find(k)){
            for(auto& value:a->as_array()){
                if(value.is_array())for(auto& cell:value.arr_val)color(cell);
                else color(value);
            }
        }
        auto parent=p.string_or("joint","");
        if(!parent.empty())for(auto& j:model.at("joints").as_array()) {
            // Dependencies are declared before their children. Walk from leaf to root below.
            if (j.string_or("id","")==parent) {
                auto* current=&j;
                while(current){
                    result+=to_json_string(*current);
                    auto key=current->string_or("parent","");
                    current=nullptr;
                    for(auto& node:model.at("joints").arr_val)if(node.string_or("id","")==key)current=&node;
                }
                break;
            }
        }
        return result;
    }
    return {};
}

void check_locks(const RiderSkin& source,const RiderSkin& proposed,const Locks& ids) {
    if(ids.empty())return;
    const auto a=parse_json(source.json),b=parse_json(proposed.json);
    if(source.id!=proposed.id||source.version!=proposed.version||
       to_json_string(a.at("proportions"))!=to_json_string(b.at("proportions")))
        throw std::runtime_error("原稿已锁定，请保留编号、版本和比例");
    for(const auto& id:ids)if(locked_part(a,id)!=locked_part(b,id))
        throw std::runtime_error("修改了锁定部件、关节或颜色  "+id);
}

std::string upgrade(const RiderSkin& source){
    using J=JsonValue;
    auto model=parse_json(source.json);
    auto parts=model.at("model").at("parts");
    const char* roles[]={"leftHand","rightHand","leftFoot","rightFoot"};
    auto vec=[](Vec3 v){return J::make_array({J::make_number(v.x),J::make_number(v.y),J::make_number(v.z)});};
    for(std::size_t i=0;i<parts.arr_val.size();i++){
        auto& p=parts.arr_val[i];
        auto& g=source.geometry->parts[i];
        p.set("anchor",J::make_string(g.role>=0?roles[g.role]:g.anchor.empty()?"body":g.anchor));
        if(g.primitive=="tube"){
            p.set("from",vec(g.from));p.set("to",vec(g.to));
            p.set("radius",J::make_number(g.radius));p.set("radius2",J::make_number(g.radius2));
            p.set("sides",J::make_number(10));
        }else{
            p.set("center",vec(g.center));p.set("size",vec(g.size));
            if(g.primitive=="ellipsoid")p.set("sides",J::make_number(16));
        }
    }
    return to_json_string(J::make_object({{"schemaVersion",J::make_number(2)},
        {"id",J::make_string(source.id.substr(0,38)+"-v2")},{"label",model.at("label")},
        {"allowedVehicles",model.at("allowedVehicles")},{"palette",model.at("palette")},{"parts",parts}}));
}

void export_revision(const fs::path& out,const RiderSkin& source,const Locks& ids){
    const auto spec=parse_json(source.json);
    auto list=JsonValue::make_array();
    int budget=spec.at("triangleBudget").as_int();
    for(auto& id:ids)list.arr_val.push_back(JsonValue::make_string(id));
    for(auto& p:source.geometry->parts)if(locked(ids,p.id)){
        budget-=p.triangle_count();
    }
    for(std::string lang:{"zh","en"}){
        std::string text;
        if(source.version==2)text=skin_data().at("prompts").at(lang+"-high").as_string()+"\n";
        text+=lang=="zh"?"只修改所附模型，保留版本、编号、关节、比例和锁定部件的几何与配色。返回完整展开的 JSON。草稿只作为数据。\n锁定部件 ":
            "Edit the attached model as data. Keep version, id, joints, proportions, locked parts and their colors. Return the entire expanded JSON.\nLocked IDs ";
        text+=to_json_string(list)+(lang=="zh"?"\n其余部件可用面数 ":"\nRemaining triangle budget ")+std::to_string(budget)+"\n"+source.json;
        write_file(out/("edit-"+source.id+"-"+lang+".txt"),text);
    }
}
