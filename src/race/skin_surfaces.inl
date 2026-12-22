// FORZERO-6 skin-surfaces.cjs. Bounds and budgets use the same geometry as drawing.
Bounds tessellate(Part& p,const J& input,const Palette& colors,int& pixels) {
    auto& v=p.points;
    auto& f=p.faces;
    const auto& shape=p.primitive;
    const int sides=p.sides;
    const auto pattern=text(input,"pattern","bands");
    check(one(pattern,{"bands","stripe","check"}),"未知图案");
    std::vector<V> bands;
    if(input.has("bands"))for(auto& k:list(input.at("bands"),1,64))bands.push_back(ink(colors,k.as_string()));
    auto tri=[&](int a,int b,int c,int i,int j){
        check(f.size()<2048,"单个曲面超过 2048 面");
        int k=pattern=="stripe"?j:pattern=="check"?i+j:i;
        f.push_back({a,b,c,bands.empty()?p.color:bands[k%bands.size()]});
    };
    auto connect=[&](int n,int rows,bool loop,bool cap){
        for(int i=0;i<rows-1;i++)for(int j=0;j<(loop?n:n-1);j++){
            int a=i*n+j,b=i*n+(j+1)%n;
            tri(a,b,b+n,i,j);tri(a,b+n,a+n,i,j);
        }
        if(cap)for(int j=1;j<n-1;j++){
            int b=(rows-1)*n;
            tri(0,j+1,j,0,j);tri(b,b+j,b+j+1,rows-2,j);
        }
    };
    auto normal=[](V d){check(len(d)>1e-7,"路径重叠或三点共线");return unit(d);};
    bool cap=input.bool_or("capped",true);
    auto steps=[&](int lo,int hi,int d){return integer(val(input,"steps",lo,hi,d));};
    if(shape=="mesh"){
        for(auto& j:list(input.at("vertices"),3,1152))v.push_back(vec(j));
        for(auto& face:list(input.at("faces"),1,2048)){
            auto& row=list(face,3,3);
            int a=idx(row[0],v.size()),b=idx(row[1],v.size()),c=idx(row[2],v.size());
            normal(cross(v[b]-v[a],v[c]-v[a]));
            tri(a,b,c,f.size(),f.size());
        }
    } else if(one(shape,{"patch","decal"})){
        auto& corners=list(input.at("corners"),4,4);
        V a=vec(corners[0]),b=vec(corners[1]),c=vec(corners[2]),d=vec(corners[3]);
        V bend=input.has("bend")?vec(input.at("bend"),-.25,.25):V{};
        bool grid=input.has("pixels");
        int h=grid?int(list(input.at("pixels"),1,32).size()):steps(1,24,4);
        int w=grid?int(list(input.at("pixels").arr_val[0],1,32).size()):h;
        for(int i=0;i<=h;i++)for(int j=0;j<=w;j++){
            double u=double(j)/w,t=double(i)/h;
            v.push_back((a*(1-u)+b*u)*(1-t)+(d*(1-u)+c*u)*t+bend*(16*u*(1-u)*t*(1-t)));
        }
        connect(w+1,h+1,false,false);
        if(grid){
            pixels+=h*w;
            for(int i=0;i<h;i++){
                const auto& row=list(input.at("pixels").arr_val[i],w,w);
                for(int j=0;j<w;j++){
                    int k=(i*w+j)*2;
                    f[k].color=f[k+1].color=ink(colors,row[j].as_string());
                }
            }
        }
    } else if(one(shape,{"wedge","extrude"})){
        std::vector<V> poly{{.5,-.5,0},{-.5,.5,0},{-.5,-.5,0}};
        if(shape=="extrude"){
            poly.clear();
            for(auto& row:list(input.at("outline"),3,32)){
                auto& r=list(row,2,2);
                poly.push_back({range(r[0],-2.5,2.5),range(r[1],-2.5,2.5),0});
            }
        }
        V size=vec(input.at("size"),.002,1.2),center=vec(input.at("center"));
        for(double z:{-.5,.5})for(V a:poly)v.push_back(center+rotate({a.x*size.x,a.y*size.y,z*size.z},p.roll,p.yaw));
        connect(poly.size(),2,true,true);
    } else if(shape=="loft"){
        const auto& rows=list(input.at("sections"),2,32);
        for(auto& row:rows){
            auto& r=list(row,5,7);
            V c=point(r);
            double x=range(r[3],.002,.62),z=range(r[4],.002,.62);
            double tilt=r.size()>5?range(r[5],-.35,.35):0,twist=r.size()>6?range(r[6],-7,7):0;
            for(int j=0;j<sides;j++){
                double a=-j*kTau/sides;
                v.push_back(c+rotate({x*std::cos(a),tilt*std::cos(a),z*std::sin(a)},0,twist));
            }
        }
        connect(sides,rows.size(),true,cap);
    } else {
        struct Knot { V pos,profile; };
        std::vector<Knot> path;
        if(shape=="sweep"){
            for(auto& row:list(input.at("path"),2,48)){
                auto& r=list(row,4,6);
                double radius=range(r[3],.001,.4);
                path.push_back({point(r),{radius,r.size()>4?range(r[4],.001,.4):radius,r.size()>5?range(r[5],-7,7):0}});
            }
            int n=steps(1,6,1);
            if(n>1){
                auto knots=path;
                check((knots.size()-1)*n<=64,"曲线分段过多");
                path.resize(1);
                for(std::size_t i=0;i+1<knots.size();i++)for(int j=1;j<=n;j++){
                    double t=double(j)/n;
                    V a=knots[i].pos,b=knots[i+1].pos,l=knots[i?i-1:0].pos,r=knots[std::min(i+2,knots.size()-1)].pos;
                    path.push_back({a+(b-l+(l*2-a*5+b*4-r+((a-b)*3+r-l)*t)*t)*(.5*t),lerp(knots[i].profile,knots[i+1].profile,t)});
                }
            }
        } else if(one(shape,{"ring","arc"})){
            V c=vec(input.at("center"));
            double r=range(input.at("radius"),.01,.56),w=range(input.at("width"),.002,r*.8);
            double span=val(input,"span",.05,kTau,kTau);
            int n=steps(4,40,16);
            for(int i=0;i<=n;i++){
                double a=span*i/n;
                path.push_back({c+rotate({r*std::cos(a),r*std::sin(a),0},p.roll,p.yaw),{w,w,0}});
            }
        } else {
            V a=vec(input.at("from")),b=vec(input.at("to"));
            double r=range(input.at("radius"),.003,.35),r2=val(input,"radius2",.002,.4,shape=="cone"?.002:r);
            path={{a,{r,r,0}},{b,{r2,r2,0}}};
            if(shape=="capsule"){
                V dir=normal(b-a);
                for(double t:{.7,.98}){
                    double s=std::sqrt(1-t*t);
                    path.insert(path.begin(),Knot{a-dir*(r*t),{r*s,r*s,0}});
                    path.push_back({b+dir*(r2*t),{r2*s,r2*s,0}});
                }
            }
        }
        V axis{0,0,1};
        for(std::size_t i=0;i<path.size();i++){
            V tangent=normal(path[std::min(i+1,path.size()-1)].pos-path[i?i-1:0].pos);
            if(std::abs(dot(tangent,axis))>.99)axis=std::abs(tangent.x)<.8?V{1,0,0}:V{0,1,0};
            V across=normal(cross(tangent,axis));
            axis=cross(across,tangent);
            auto& k=path[i];
            for(int j=0;j<sides;j++){
                double a=j*kTau/sides+k.profile.z;
                v.push_back(k.pos+axis*(std::cos(a)*k.profile.x)+across*(std::sin(a)*k.profile.y));
            }
        }
        connect(sides,path.size(),true,cap&&shape!="ring");
    }
    if(input.has("vertexColors"))for(auto& key:list(input.at("vertexColors"),v.size(),v.size()))
        p.tint.push_back(ink(colors,key.as_string()));
    check(v.size()<=2048,"曲面顶点过多");
    Bounds bounds;
    for(auto x:v)bounds.add(x);
    p.center=bounds.center();p.size=bounds.size();
    return bounds;
}
