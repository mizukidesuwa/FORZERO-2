#pragma once

#include "world/scenery.hpp"
#include "render/camera.hpp"
#include <deque>

namespace forzero {
class GpuRenderer;

enum class SceneTool {
    Back=1, Play, Share, Paste, Solid, Undo, Redo, Remove, Smaller, Larger,
    TurnLeft, TurnRight, Toggle, Duplicate, Previous, Next, Orbit, Zoom,
    Forward, Backward, Left, Right, Recenter, Files, ImportScene, ImportModel, ExportScene, Add=100
};

// A staged edit is separate from the last saved ride. Undo snapshots share
// imported model bytes and GPU geometry is uploaded only on completed edits.
class SceneStudio {
    struct Document {
        Scenery project;
        int selected=-1;
    };
    Document work_;
    Scenery saved_;
    std::deque<Document> undo_,redo_;
    std::filesystem::path path_;
    Vec3 center_{};
    double heading_=0,range_=14;
    bool editing_=false,shown_=false,applied_=false,dirty_=false,discard_=false;
    bool unreadable_=false;
    std::string notice_;
    PreparedScene baked_;
    CameraFrame view_;
    void replace(Document next, MapWorldQuery&,GpuRenderer&,bool remember=true);
    void add(Document& next,std::string kind,Vec3 p);
    void focus_item();
    void refresh_view(MapWorldQuery&,double aspect);
public:
    bool use_clipboard=true;
    bool file_menu=false;
    int catalog_cursor=0;
    void file_result(const std::string& notice) { if(!notice.empty()) notice_=notice; }
    bool editing() const {return editing_;}
    bool shown() const {return shown_;}
    bool applied() const {return applied_;}
    bool dirty() const {return dirty_;}
    bool can_undo() const {return !undo_.empty();}
    bool can_redo() const {return !redo_.empty();}
    const std::string& notice() const {return notice_;}
    const Scenery& project() const {return work_.project;}
    const SceneItem* selection() const {return project().find(work_.selected);}
    std::size_t triangles() const {return baked_.triangles;}
    const CameraFrame& camera(MapWorldQuery& world,double aspect) {
        refresh_view(world,aspect);
        return view_;
    }
    std::optional<Vec3> project_point(const SceneItem& obj,MapWorldQuery& world) const;
    std::optional<Vec3> marker;
    std::string bind(const std::filesystem::path& root,MapWorldQuery&,GpuRenderer&);
    bool sync(bool allow,MapWorldQuery&,const Rider&,GpuRenderer&);
    void open(MapWorldQuery&,const Rider&);
    void command(SceneTool,MapWorldQuery&,const Rider&,GpuRenderer&,std::string text={});
    void drop(const std::filesystem::path&,MapWorldQuery&,GpuRenderer&);
    void point(double x,double y,MapWorldQuery&,GpuRenderer&);
};
} // namespace forzero
