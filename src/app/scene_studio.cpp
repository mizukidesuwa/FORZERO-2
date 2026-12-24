#include "app/scene_studio.hpp"
#include "world/map_library.hpp"
#include "render/gpu_renderer.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <iostream>

namespace forzero {
namespace fs=std::filesystem;
using Tool=SceneTool;

void SceneStudio::replace(Document next,MapWorldQuery& world,GpuRenderer& gpu,bool remember) {
    next.project.compact();
    auto geometry=next.project.prepare(world);
    if(!geometry.model.submeshes.empty()) gpu.set_external_model(geometry.model);
    else if(!baked_.model.submeshes.empty()) gpu.clear_external_model();
    if(remember) {
        undo_.push_back(std::move(work_));
        if(undo_.size()>32) undo_.pop_front();
        redo_.clear();
        dirty_=true;
    }
    work_=std::move(next);
    baked_=std::move(geometry);
    applied_=false;
    shown_=false;
    discard_=false;
    notice_.clear();
}

std::string SceneStudio::bind(const fs::path& root,MapWorldQuery& world,GpuRenderer& gpu) {
    if(!baked_.model.submeshes.empty()) gpu.clear_external_model();
    *this={};
    path_=root/"scenes"/(map_stem(world.campus(),world.map_revision())+".fzscene");
    work_.project=saved_=Scenery(world);
    try {
        if(!fs::exists(path_)) return {};
        auto prior=Scenery::read(path_);
        replace({prior},world,gpu,false);
        saved_=std::move(prior);
    } catch(const std::exception& e) {
        std::cerr<<"Scene kept on disk: "<<e.what()<<'\n';
        unreadable_=true;
        return "本图布置读取失败，已保留原件";
    }
    return {};
}

bool SceneStudio::sync(bool allow,MapWorldQuery& world,const Rider& rider,GpuRenderer& gpu) {
    const bool available=allow && !project().items.empty();
    const bool want=available && !editing_ && project().enabled;
    if(want && !applied_ && baked_.blocks(rider.position)) {
        shown_=false;
        return false;
    }
    bool visible=available && (editing_ || want);
    if(visible!=shown_) gpu.invalidate_shadows();
    shown_=visible;
    if(want!=applied_) {
        if(want) baked_.apply(world);
        else world.clear_dynamic_obstacles();
        applied_=want;
    }
    return true;
}

void SceneStudio::open(MapWorldQuery& world,const Rider& rider) {
    if(editing_) return;
    editing_=true;
    file_menu=false;
    discard_=false;
    if(applied_) world.clear_dynamic_obstacles();
    applied_=false;
    notice_=unreadable_?"原场景无法读取，再次保存会保留备份":"";
    if(!view_.initialized) {
        heading_=rider.heading;
        center_={rider.position.x+8*std::cos(heading_),0,rider.position.z+8*std::sin(heading_)};
        if(!world.in_bounds(center_.x,center_.z)) center_=rider.position;
        if(!project().items.empty()) {
            work_.selected=project().items.front().id;
            focus_item();
        }
    }
}
void SceneStudio::focus_item() {
    if(const auto* item=selection()) center_={item->x,0,item->z};
}

void SceneStudio::refresh_view(MapWorldQuery& world,double aspect) {
    // Elevated three-quarter view. Projecting handles and unprojecting taps
    // use this same frame, including on high-DPI portrait devices.
    const double c=std::cos(heading_),s=std::sin(heading_);
    center_.y=world.ride_elevation(center_.x,center_.z)+.48;
    auto& frame=view_;
    frame={};
    frame.eye={center_.x-c*range_*.74,center_.y+range_*.68,center_.z-s*range_*.74};
    frame.eye.y=std::max(frame.eye.y,world.ride_elevation(frame.eye.x,frame.eye.z)+1.);
    frame.target=center_;
    frame.view=mat4_look_at(frame.eye,frame.target);
    const auto& a=frame.view.m;
    frame.right={a[0],a[4],a[8]};
    frame.up={a[1],a[5],a[9]};
    frame.back={a[2],a[6],a[10]};
    const double fov=std::clamp(.96/aspect,.78,1.45);
    frame.tan_half_fov_y=std::tan(fov*.5);
    frame.tan_half_fov_x=aspect*frame.tan_half_fov_y;
    frame.near_z=.2;
    frame.vp=mat4_multiply(mat4_perspective_zo(fov,aspect,frame.near_z,frame.far_z),frame.view);
    frame.initialized=true;
    marker=selection()?project_point(*selection(),world):std::nullopt;
}
std::optional<Vec3> SceneStudio::project_point(const SceneItem& item,MapWorldQuery& world) const {
    const auto& v=view_;
    Vec3 p{item.x-v.eye.x,world.ride_elevation(item.x,item.z)+.38-v.eye.y,item.z-v.eye.z};
    auto dot=[&](Vec3 d){return p.x*d.x+p.y*d.y+p.z*d.z;};
    const double z=-dot(v.back);
    if(z<=v.near_z) return {};
    return Vec3{.5+.5*dot(v.right)/(z*v.tan_half_fov_x),.5-.5*dot(v.up)/(z*v.tan_half_fov_y),z};
}

void SceneStudio::point(double x,double y,MapWorldQuery& world,GpuRenderer& gpu) try {
    if(!view_.initialized || x<0 || x>1 || y<0 || y>1) return;
    const auto& v=view_;
    int picked=-1;
    double closest=.042;
    for(auto& obj:project().items) if(auto p=project_point(obj,world)) {
        const double d=std::hypot((x-p->x)*v.tan_half_fov_x/v.tan_half_fov_y,y-p->y);
        if(d<closest) {closest=d;picked=obj.id;}
    }
    if(picked>=0) {
        work_.selected=picked;
        notice_.clear();
        return;
    }
    auto ray=[&](double d) {
        auto component=[&](double origin,double right,double up,double back) {
            return origin+d*((2*x-1)*v.tan_half_fov_x*right+(1-2*y)*v.tan_half_fov_y*up-back);
        };
        return Vec3{component(v.eye.x,v.right.x,v.up.x,v.back.x),
                    component(v.eye.y,v.right.y,v.up.y,v.back.y),component(v.eye.z,v.right.z,v.up.z,v.back.z)};
    };
    double near=v.near_z,far=range_*4;
    for(int i=0;i<22;++i) {
        double mid=(near+far)*.5;
        auto p=ray(mid);
        if(p.y>world.ride_elevation(p.x,p.z)) near=mid;
        else far=mid;
    }
    auto p=ray(far);
    if(!world.in_bounds(p.x,p.z) || std::abs(p.y-world.ride_elevation(p.x,p.z))>.05) {
        notice_="请点选地图内的地面";
        return;
    }
    if(!selection()) {
        center_=p;
        notice_="选一个物件放在此处";
        return;
    }
    auto next=work_;
    for(auto& obj:next.project.items) if(obj.id==next.selected) {obj.x=p.x;obj.z=p.z;}
    replace(std::move(next),world,gpu);
} catch(const std::exception& e) {notice_=e.what();}

void SceneStudio::add(Document& next,std::string kind,Vec3 p) {
    const int id=next.project.next_id();
    next.project.items.push_back({id,std::move(kind),p.x,p.z,kPi*.5-heading_,1,true});
    next.selected=id;
}
void SceneStudio::drop(const fs::path& path,MapWorldQuery& world,GpuRenderer& gpu) try {
    auto ext=path.extension().string();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char ch){return char(std::tolower(ch));});
    auto next=work_;
    if(ext==".glb") {
        auto key=next.project.import_model(path);
        add(next,key,center_);
    } else if(ext==".fzscene" || ext==".json") {
        next.project=Scenery::read(path);
        next.selected=next.project.items.empty()?-1:next.project.items.front().id;
    } else throw std::runtime_error("请拖入 GLB 模型或二代场景文件");
    replace(std::move(next),world,gpu);
    focus_item();
    notice_="已导入预览，可撤销";
} catch(const std::exception& e) {
    std::cerr<<"Import: "<<e.what()<<'\n';
    notice_="导入失败，请检查模型格式、地图和版本";
}

void SceneStudio::command(Tool tool,MapWorldQuery& world,const Rider& rider,GpuRenderer& gpu,std::string text) try {
    if(!editing_) return;
    if(tool==Tool::Files || (tool==Tool::Back && file_menu)) {
        file_menu=!file_menu;discard_=false;notice_.clear();return;
    }
    file_menu=false;
    const bool discard=discard_;
    discard_=false;
    notice_.clear();
    if(tool==Tool::Play || tool==Tool::Back) {
        if(tool==Tool::Play) {
            if(project().enabled && baked_.blocks(rider.position)) {
                notice_="骑手位置被挡住了，请移开物件或关闭碰撞";
                return;
            }
            if(unreadable_) {
                auto backup=path_;
                backup+="."+std::to_string(SDL_GetTicksNS())+".bak";
                fs::copy_file(path_,backup);
                unreadable_=false;
            }
            project().save(path_);
            saved_=project();
        } else if(dirty_) {
            if(!discard) {discard_=true;notice_="再次返回放弃未保存的修改";return;}
            replace({saved_},world,gpu,false);
            undo_.clear();redo_.clear();
        }
        editing_=dirty_=false;
        return;
    }
    if(tool==Tool::Share) {
        auto path=path_.parent_path()/"exports"/(project().campus+".fzscene");
        project().save(path);
        auto content=project().encode();
        const bool copied=use_clipboard && content.size()<=512*1024 && SDL_SetClipboardText(content.c_str());
        notice_=copied?"已复制作品并导出文件":"已导出到存档的 scenes 文件夹下的 exports";
        return;
    }
    if(tool==Tool::Paste) {
        auto imported=Scenery::decode(text);
        const int id=imported.items.empty()?-1:imported.items.front().id;
        replace({std::move(imported),id},world,gpu);
        focus_item();
        notice_="已粘贴预览，可撤销";
        return;
    }
    if(tool==Tool::Undo || tool==Tool::Redo) {
        auto& src=tool==Tool::Undo?undo_:redo_;
        auto& dst=tool==Tool::Undo?redo_:undo_;
        if(src.empty()) return;
        auto prior=work_;
        replace(src.back(),world,gpu,false);
        src.pop_back();
        dst.push_back(std::move(prior));
        dirty_=true;
        return;
    }
    if(tool==Tool::Orbit) { heading_=wrap_angle(heading_+kPi/4); return; }
    if(tool==Tool::Zoom) { range_=range_==14?22:range_==22?32:range_==32?9:14; return; }
    if(tool==Tool::Recenter) {
        work_.selected=-1;
        center_=rider.position;
        heading_=rider.heading;
        return;
    }
    if(tool==Tool::Previous || tool==Tool::Next) {
        const auto& objects=project().items;
        if(objects.empty()) return;
        int i=0,n=int(objects.size());
        while(i<n && objects[i].id!=work_.selected) ++i;
        work_.selected=objects[i==n?0:(i+n+(tool==Tool::Next?1:-1))%n].id;
        focus_item();
        return;
    }
    auto next=work_;
    const int index=int(tool)-int(Tool::Add);
    if(index>=0 && index<int(Scenery::catalog.size())) {
        Vec3 p=center_;
        if(const auto* obj=selection();obj && std::hypot(obj->x-p.x,obj->z-p.z)<.25) {
            p.x-=std::sin(heading_)*2;
            p.z+=std::cos(heading_)*2;
        }
        add(next,Scenery::catalog[index],p);
    } else if(tool==Tool::Toggle) {
        next.project.enabled=!next.project.enabled;
    } else {
        auto& objects=next.project.items;
        auto i=std::find_if(objects.begin(),objects.end(),[&](auto& obj){return obj.id==work_.selected;});
        if(i==objects.end()) {notice_="请先选择要调整的物件";return;}
        auto& obj=*i;
        const double c=std::cos(heading_)*.4,s=std::sin(heading_)*.4;
        switch(tool) {
        case Tool::Solid: obj.solid=!obj.solid;break;
        case Tool::Smaller: obj.scale=std::max(.1,obj.scale-.1);break;
        case Tool::Larger: obj.scale=std::min(10.,obj.scale+.1);break;
        case Tool::TurnLeft: obj.yaw=wrap_angle(obj.yaw+kPi/12);break;
        case Tool::TurnRight: obj.yaw=wrap_angle(obj.yaw-kPi/12);break;
        case Tool::Forward: obj.x+=c;obj.z+=s;break;
        case Tool::Backward: obj.x-=c;obj.z-=s;break;
        case Tool::Left: obj.x+=s;obj.z-=c;break;
        case Tool::Right: obj.x-=s;obj.z+=c;break;
        case Tool::Remove:
            objects.erase(i);
            next.selected=objects.empty()?-1:objects.back().id;
            break;
        case Tool::Duplicate: {
            auto copy=obj;
            copy.id=next.project.next_id();
            copy.x-=s*4;copy.z+=c*4;
            next.selected=copy.id;
            objects.push_back(std::move(copy));
            break;
        }
        default: return;
        }
    }
    replace(std::move(next),world,gpu);
    if(tool==Tool::Toggle) notice_=project().enabled?"保存后在自由骑行中展示":"保存后隐藏布置并移除碰撞";
} catch(const std::exception& e) {
    std::cerr<<"Scene: "<<e.what()<<'\n';
    notice_=tool==Tool::Paste?"请复制同一地图、同一版本的完整作品":e.what();
}
} // namespace forzero
