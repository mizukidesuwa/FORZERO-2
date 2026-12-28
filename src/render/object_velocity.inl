#ifdef FORZERO_OBJECT_DEFORMATION
#include "tyre_contact.h"
vec3 deformPosition(vec3 p, vec4 parameters) { return tyreContact(p,parameters); }
#else
// Replay only visible depth-writing surfaces. Unmatched generated meshes
// retain parent motion without inferring a vertex correspondence.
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
    if (item.dynamic_slot!=RiderDynamicSlot::None && item.part.deformation==gpu::Deformation::Generated) {
        auto part=item.part;
        part.corresponding_vertices=item.dynamic_slot==RiderDynamicSlot::PlayerLimbs && stable_body;
        object_velocity_.add_anchor(part,item.model.m,{m.vb,m.ib},{0,m.index_count,0},0,
                                    part.corresponding_vertices ? previous_body : nullptr);
    } else
        object_velocity_.add(item.part,item.model.m,{m.vb,m.ib},{0,m.index_count,0},m.back_cull,item.tyre);
}
if (rider_draw_list_.draw_grips && limb_vb_ && limb_ib_) {
    object_velocity_.add_anchor(rider_draw_list_.grip_part,rider_draw_list_.grip_model.m,
        {limb_vb_,limb_ib_},{Uint32(body.indices.size()),Uint32(grips.indices.size()),
                            Uint32(body.vertices.size()/11)},.9f);
}
#endif
