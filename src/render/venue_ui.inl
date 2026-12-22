// The scene is rendered by the dedicated GPU pass. Keep controls outside
// the hands and cabinets, and expose the same rows for touch and keyboard.
void draw_arcade(Canvas& c,JourneyView& view,const VenueSession& venues) {
    const auto& page=view.page;
    view.sheets.assign(page.rows.size(),0);
    view.sheet=0; view.pages=1; view.reveal=false;
    const float w=std::min(c.w-28,480.f),x=(c.w-w)*.5f,y=c.h-72,cell=(w-16)/3;
    c.box(14,14,180,45,panel,12);
    c.text(28,44,22,page.title,white,Face::Bold);
    c.text(180,43,16,fmt("%.1f s",venues.arcade_time()),ice,Face::Sport,1);
    if(!page.body.empty()) {
        const float width=std::min(c.w-20,c.measure(page.body,18,Face::Bold)+36);
        c.box((c.w-width)/2,y-56,width,42,panel,10);
        c.text(c.w/2,y-29,18,page.body,white,Face::Bold,.5f,width-24);
    }
    c.rect(x,y-8,w,3,hair);
    c.rect(x,y-8,w*float(venues.arcade_progress()),3,ice);
    for(int i=0;i<int(page.rows.size());++i)
        race_button(c,Action::JourneyPick,i,x+(cell+8)*i,y,cell,49,page.rows[i].title,i==view.focus);
}
