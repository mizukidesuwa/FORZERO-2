// Free traffic has no immutable race plan. Keep the closest original poses
// with the rider, including the two independently moving parts of a barrier.
// The recording owns these observations and never runs the contact solver.
constexpr size_t street_limit=8;

void record_street(PlaybackRecord& rec,const Frame& frame,const TrafficSystem* traffic,MapWorldQuery& world) {
    if (!traffic || traffic->actors().empty()) return;
    using namespace rigid;
    auto& samples=rec.street;
    if (samples.size()>=max_frames) {
        size_t n=1;
        for (size_t i=2;i<samples.size();i+=2) samples[n++]=std::move(samples[i]);
        samples.resize(n);
    }
    auto& out=samples.emplace_back(PlaybackStreet{frame.ms,{}}).objects;
    const auto time=frame.traffic;
    auto distance=[&](Vec3 p){return norm2(p-frame.position);};
    auto keep=[&](PlaybackObject item) {
        const auto d=distance(item.position);
        if (d>65*65 || item.opacity<=0) return;
        if (out.size()==street_limit) {
            if (d>=distance(out.back().position)) return;
            out.pop_back();
        }
        if (!out.capacity()) out.reserve(street_limit);
        const auto it=std::find_if(out.begin(),out.end(),[&](const auto& x){return distance(x.position)>d;});
        out.insert(it,item);
    };
    int ordinal=0;
    for (const auto& actor:traffic->actors()) {
        const int id=3*ordinal++;
        if (actor.barrier && actor.responses) {
            auto route=traffic_route_pose(actor,time);
            auto saved=works::sample(actor,time);
            if (route && route->opacity>0 && !(saved && saved->hidden)) {
                const auto anchor=works::anchor(actor,*route);
                if (saved || distance(anchor.point)<70*70) {
                    const auto type=works::track_for(actor).type(works::cycle(actor,time));
                    const auto& shape=works::preset(type);
                    const auto base=saved?rigid::Body{}:works::placed(anchor,world,shape);
                    for (int k:{0,1}) {
                        const auto child=saved?rigid::Body{}:shape.child(base,k);
                        keep({id+k+1,-1-k-(type==WorkType::Ballast?2:0),
                              saved?saved->centers[k]:child.center,saved?saved->axes[k]:child.frame,route->opacity});
                    }
                }
            }
        }
        const auto pose=traffic_position(actor,time);
        if (!pose || pose->mesh<0 || pose->opacity<=0) continue;
        auto p=pose->point;
        if (std::abs(p.x-frame.position.x)>65 || std::abs(p.z-frame.position.z)>65) continue;
        rigid::Frame axes;
        if (pose->orientation) axes=*pose->orientation;
        else if (actor.role==TrafficActor::Cone) {
            auto ground=traffic_ground(world,p);
            p=ground.point;
            axes=light::place(light::marker(),ground,pose->forward).frame;
        } else {
            p.y+=traffic_elevation(world,*pose);
            const auto f=unit(pose->forward*actor.direction);
            axes.z={-f.z,0,f.x};
            const double slope=traffic->pitch()?world.rider_grade(p,std::atan2(f.z,f.x)):0.;
            axes.x=unit({f.x,slope,f.z});
            axes.y=cross(axes.z,axes.x);
        }
        keep({id,pose->mesh,p,axes,pose->opacity});
    }
}

void sample_street(std::vector<PlaybackObject>& out,const std::vector<PlaybackStreet>& frames,double ms) {
    using namespace rigid;
    out.clear();
    if (frames.empty()) return;
    const auto next=std::upper_bound(frames.begin(),frames.end(),ms,[](double t,const auto& f){return t<f.ms;});
    if (next==frames.begin()) return;
    const auto& a=*(next-1);
    out=a.objects;
    if (next==frames.end() || next->ms-a.ms>1000) return;
    const double t=(ms-a.ms)/(next->ms-a.ms);
    for (auto& obj:out) {
        const auto it=std::find_if(next->objects.begin(),next->objects.end(),[&](const auto& b){return b.id==obj.id;});
        if (it==next->objects.end() || norm2(it->position-obj.position)>20*20) continue;
        obj.position=obj.position+(it->position-obj.position)*t;
        obj.opacity=mix(obj.opacity,it->opacity,t);
        auto& axes=obj.axes;
        const auto x=axes.x*(1-t)+it->axes.x*t,y=axes.y*(1-t)+it->axes.y*t;
        if (norm2(cross(x,y))<.001) continue;
        axes.x=unit(x);
        axes.z=unit(cross(x,y));
        axes.y=cross(axes.z,axes.x);
    }
}
