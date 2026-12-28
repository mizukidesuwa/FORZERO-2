#ifdef FORZERO_OBJECT_DEFORMATION
#include "tyre_contact.h"
vec3 deformPosition(vec3 p, vec4 parameters) { return tyreContact(p,parameters); }
#else
// Replay depth-writing surfaces only. Procedural limbs and grips use the
// movement of their local reference frame without matching vertex indices.
if (traffic) for (const auto& item : *traffic) {
    if (!item.part.key.domain) continue;
    const auto& m = traffic_meshes_.at(item.mesh);
    if (traffic_intersects_view(cam_frustum,item.model,m))
        object_velocity_.add(item.part,item.model.m,{m.vertex_buffer,m.index_buffer},{0,m.index_count,0});
}
for (const auto& item : rider_draw_list_.opaque_draws) {
    if (!item.main_pass) continue;
    const auto m = resolve_rider_draw(item);
    if (!m.vb || !m.ib || !m.index_count) continue;
    if (item.dynamic_slot!=RiderDynamicSlot::None && item.part.deformation==gpu::Deformation::Generated)
        object_velocity_.add_anchor(item.part,item.model.m,{m.vb,m.ib},{0,m.index_count,0});
    else
        object_velocity_.add(item.part,item.model.m,{m.vb,m.ib},{0,m.index_count,0},m.back_cull,item.tyre);
}
if (rider_draw_list_.draw_grips && limb_vb_ && limb_ib_) {
    object_velocity_.add_anchor(rider_draw_list_.grip_part,rider_draw_list_.grip_model.m,
        {limb_vb_,limb_ib_},{Uint32(body.indices.size()),Uint32(grips.indices.size()),
                            Uint32(body.vertices.size()/11)},.9f);
}
#endif
