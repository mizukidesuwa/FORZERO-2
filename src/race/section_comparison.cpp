#include "race/section_comparison.hpp"

#include <algorithm>
#include <utility>

namespace forzero {
namespace {

std::string describe_changes(const SectionAttempt& first, const SectionAttempt& next) {
    if (first.changed_on_road || next.changed_on_road) return "途中改过车，车价按接管时的配装计算";
    const auto& a=first.tuning;
    const auto& b=next.tuning;
    const auto left=split_vehicle_assembly(first.vehicle,first.parts,a);
    const auto right=split_vehicle_assembly(next.vehicle,next.parts,b);
    // Kit order is an editing detail. Compare each mount including all
    // sprockets, even when two different cassettes have the same price.
    auto differs=[&](std::string_view mount) {
        auto fitted=[&](const BikeAssembly& kit) {
            std::vector<std::pair<std::string,int>> items;
            for(const auto& item:kit.items) if(item.mount==mount)
                items.emplace_back(item.key,item.teeth);
            std::sort(items.begin(),items.end());
            return items;
        };
        return fitted(left)!=fitted(right);
    };
    std::string changes;
    int count=0;
    auto add=[&](bool different,std::string_view label) {
        if (!different) return;
        if (++count<=3) {
            if (!changes.empty()) changes+="、";
            changes+=label;
        }
    };
    add(differs("ring"),"牙盘");
    add(differs("cog"),"飞轮");
    add(differs("chain"),"链条");
    add(differs("gearbox"),"变速箱");
    if (first.vehicle==VehicleId::Trail) {
        for (std::size_t i=0;i<trail::gear_mount.size();++i) {
            if (differs(trail::gear_mount[i])) add(true,std::to_string(i+1)+" 挡齿数");
        }
        add(left.engaged!=right.engaged,"起步挡");
    }
    add(differs("final"),"终传");
    add(differs("engine"),"发动机");
    add(differs("frontTyre"),"前胎");
    add(differs("rearTyre"),"后胎");
    add(differs("frontBrake"),"前制动");
    add(differs("rearBrake"),"后制动");
    add(differs("frame") || differs("chassis"),"车架");
    add(differs("fork") || left.suspension[0]!=right.suspension[0],"前悬");
    add(differs("shock") || left.suspension[1]!=right.suspension[1],"后悬");
    add(differs("boost") || differs("sprint"),"冲刺");
    add(a.tyre_pressure!=b.tyre_pressure,"胎压");
    add(a.brake_bias!=b.brake_bias || a.front_brake_share!=b.front_brake_share,"制动调校");
    add(a.steer_response!=b.steer_response,"转向");
    add(a.gear_trim!=b.gear_trim || a.drive_ratio!=b.drive_ratio,"传动调校");
    if (count>3) changes+="等 "+std::to_string(count)+" 项";
    if (count) return "改动  "+changes;
    if (first.gear!=next.gear) return "接管挡位不同";
    if (first.parts!=next.parts || bool(a.assembly)!=bool(b.assembly)) return "配装方案不同";
    return "接管配装相同";
}

} // namespace

void SectionComparison::begin(VehicleId vehicle, const BikeParts& parts, const DrivingTuning& tuning, int gear) {
    if (reference_ && reference_->vehicle!=vehicle) clear();
    current_={};
    current_.vehicle=vehicle;
    current_.parts=parts;
    current_.tuning=tuning;
    current_.cost=summarize_build(vehicle,parts,BudgetClass::Open,tuning).total_price;
    if (vehicle==VehicleId::Trail) {
        const bool manual=tuning.assembly && tuning.assembly->engaged>0;
        current_.gear=(manual?"手动 ":"自动 ")+std::to_string(gear+1)+" 挡";
    } else if (tuning.assembly) {
        const auto m=resolve_assembly(*tuning.assembly);
        current_.gear=m.chain ? std::to_string(m.cog)+" 齿" : "滑行";
    } else current_.gear="单速";
    changes_.clear();
}

void SectionComparison::finish(const PracticeSectionStats& result) {
    current_.stats=result;
    if (reference_) changes_=describe_changes(*reference_,current_);
}

void SectionComparison::toggle_reference() {
    if (reference_) {
        reference_.reset();
        changes_.clear();
    } else if (current_.stats.attempt_count>0) {
        reference_=current_;
        changes_="重跑同一区间，完成后对比两次表现";
    }
}

} // namespace forzero
