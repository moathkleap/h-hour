// Builds all meshes: the slow part (shading) on several threads, the upload on the calling one.
#include "Models.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>

#include "VehicleAsset.h"

void Models::build(const gc::GameData& data, const std::string& dir, const std::function<void(float)>& told) {
    struct Job { std::function<void(Builder&)> make; Mesh* out; float coarse; bool ground; float reach, edge; Builder b; };
    std::vector<Job> jobs;
    jobs.reserve(640);
    const auto want = [&](Shape& s, std::function<void(Builder&)> make, float reach, bool ground, float least = 0.11f, float edge = 0, float farEdge = .6f) {
        jobs.push_back({make, &s.fine, 0, ground, reach, std::max({0.09f, reach * .62f, edge}), {}});
        jobs.push_back({make, &s.coarse, least, ground, reach, farEdge, {}});
    };
    const auto pair = [&](Pair& p, const ModelPlan& plan, float reach, float least, gc::UnitType type = {}, int tier = 0) {
        const auto dressed = [type, tier](void (*make)(Builder&), bool head) -> std::function<void(Builder&)> {
            if (type == gc::UnitType::Mbt && tier > 0)
                return [=](Builder& b) { buildTank(b, tier + 1, head); };
            if (type == gc::UnitType::Recon && tier == 0)
                return [=](Builder& b) { buildWheeledScout(b, head); };
            if (!tier) return make;
            return [=](Builder& b) { make(b); outfit(b, type, tier, head); };
        };
        // Broad flat armour plates need fewer subdivisions for baked shading.
        const bool armour = (type == gc::UnitType::Mbt && tier > 0) || (type == gc::UnitType::Recon && tier == 0);
        want(p.body, dressed(plan.body, false), reach, true, least, armour ? .31f : 0);
        if (plan.head) want(p.head, dressed(plan.head, true), reach, false, least, armour ? .24f : 0);
        p.hasHead = plan.head != nullptr;
        p.headX = plan.headX; p.headY = plan.headY; p.height = plan.height;
        p.vents = plan.vents;
        p.muzzle = plan.muzzle;
    };
    for (size_t i = 0; i < units.size(); ++i) {
        const gc::UnitType t = static_cast<gc::UnitType>(i);
        const float reach = gc::GameData::ship(t) ? 0.12f : 0.22f, least = i < 2 ? 0.03f : 0.06f;
        for (int tier = 0; tier <= kTiers; ++tier) {
            Pair& slot = tier ? better[i][static_cast<size_t>(tier - 1)] : units[i];
            const auto& plan = vehiclePlans()[i];
            if (plan.head && data[t].turret && data[t].tech <= tier + 1 &&
                loadVehicle(slot, plan, dir + "/models/" + data[t].id + "/L" + std::to_string(tier + 1))) continue;
            pair(slot, plan, reach, least, t, tier);
        }
    }
    for (size_t i = 0; i < buildings.size(); ++i) {
        const auto type = static_cast<gc::BuildingType>(i);
        const auto& plan = structurePlans()[i];
        auto& base=buildings[i];
        if (replacesBody(type) && !plan.head) {
            base.height=plan.height;
            base.vents=plan.vents;
            want(base.body,plan.body,.5f,true,.11f,.52f,.94f);
        } else pair(base,plan,.5f,.11f);
        heights[i][1]=plan.height;
        for (int level=2; level<=gc::kLevels; ++level) {
            auto& p=upgraded[i][level-2];
            p.vents=plan.vents;
            p.muzzle=plan.muzzle;
            p.hasHead=plan.head!=nullptr;
            if (p.hasHead) {
                p.headY=facilityPivot(type,level);
                p.muzzle.y+=p.headY-plan.headY;
                want(p.head,[type,level,&p](Builder& b) {
                    facilityHead(b,type,level);
                    if (!b.coarse) for (const auto& v : b.v) p.height=std::max(p.height,p.headY+v.p.y);
                },.24f,false,.064f,.26f);
            }
            const bool full=replacesBody(type);
            want(p.body,[this,i,type,level,full](Builder& b) {
                buildCampus(b,type,level);
                if (b.coarse) return;
                float h=full ? 0 : buildings[i].height;
                for (const auto& v : b.v) h=std::max(h,v.p.y);
                heights[i][level]=h;
            },full?.5f:.3f,true,.11f,full?.52f:.34f,full?.94f:.6f);
        }
    }
    town.resize(townPlans().size());
    for (size_t i = 0; i < town.size(); ++i) want(town[i], townPlans()[i].body, 0.3f, true, 0.09f);
    for (int i = 0; i < 3; ++i) want(rocks[static_cast<size_t>(i)], [i](Builder& b) { rock(b, i); }, 0.15f, true, 0.05f);
    want(flag, siteFlag, 0.2f, true);
    want(shrub, ::shrub, 0.12f, true, 0.05f);
    want(palm, ::palm, 0.2f, true, 0.05f);
    want(well, oilWell, 0.2f, true);
    want(shell, ::shell, 0.05f, false, 0.03f);
    want(missile, ::missile, 0.05f, false, 0.03f);
    want(bomb, ::bomb, 0.05f, false, 0.03f);
    want(torpedo, ::torpedo, 0.05f, false, 0.03f);
    want(crane, ::crane, 0.2f, true);
    // One by one by one, its top at the height of the floor; it is stretched to the size of what stands on it.
    want(footing, [](Builder& b) {
        b.box({0, -1, 0}, {1, 1, 1}, {150, 146, 138, Mat::Concrete}, 0);
        for (float s : {-1.0f, 1.0f}) { b.box({s * 0.497f, -0.03f, 0}, {0.012f, 0.05f, 1.004f}, {196, 192, 182, Mat::Concrete}, 0); b.box({0, -0.03f, s * 0.497f}, {1.004f, 0.05f, 0.012f}, {196, 192, 182, Mat::Concrete}, 0); }
    }, 0.2f, false);
    want(outriggers, ::outriggers, 0.12f, true, 0.03f);

    std::atomic<size_t> next{0}, done{0};
    std::vector<std::thread> crew;
    const unsigned hands = std::min(6u, std::max(2u, std::thread::hardware_concurrency()));
    for (unsigned w = 0; w < hands; ++w)
        crew.emplace_back([&] {
            for (size_t i; (i = next++) < jobs.size();) {
                Job& j = jobs[i];
                j.b.coarse = j.coarse;
                j.make(j.b);
                if (!j.b.v.empty()) j.b.bake(j.edge, j.reach * 0.09f, j.reach, j.ground);
                ++done;
            }
        });
    while (done < jobs.size()) {
        told(0.95f * static_cast<float>(done) / static_cast<float>(jobs.size()));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (std::thread& t : crew) t.join();
    size_t fine = 0, coarse = 0;
    for (const Job& j : jobs) (j.coarse > 0 ? coarse : fine) += j.b.v.size() / 3;
    TraceLog(LOG_INFO, "MODELS: %d meshes, %d triangles close up, %d far away", static_cast<int>(jobs.size()), static_cast<int>(fine), static_cast<int>(coarse));
    if (GetWindowHandle() && getenv("GC_MODELS")) for (size_t i = 0; i + 1 < jobs.size(); i += 2) std::printf("model %d: %d / %d\n", static_cast<int>(i / 2), static_cast<int>(jobs[i].b.v.size() / 3), static_cast<int>(jobs[i + 1].b.v.size() / 3));
    // Now that all workers have finished, include the rotating assembly in the reveal.
    for (size_t i=0;i<buildings.size();++i) for (int l=2;l<=gc::kLevels;++l) {
        auto& p=upgraded[i][l-2];
        if (p.hasHead) heights[i][l]=std::max(heights[i][l],p.height);
        p.height=heights[i][l];
    }
    for (size_t i = 0; i < jobs.size(); ++i) { *jobs[i].out = jobs[i].b.upload(); if (i % 32 == 31) told(0.95f + 0.05f * static_cast<float>(i) / static_cast<float>(jobs.size())); }
    if (getenv("GC_MODELS")) for (int i=0;i<gc::kBuildingTypes;++i) {
        auto type=static_cast<gc::BuildingType>(i);
        for (int l=data[type].level;l<=gc::kLevels;++l) {
            const Pair& p=building(type,l);
            const auto& base=buildings[i].body;
            const bool roof=l>1 && !replacesBody(type);
            std::printf("facility %s %d %d %d %d\n",data[type].id.c_str(),l,
                p.body.fine.triangleCount+p.head.fine.triangleCount+(roof?base.fine.triangleCount:0),
                p.body.coarse.triangleCount+p.head.coarse.triangleCount+(roof?base.coarse.triangleCount:0),
                p.head.fine.triangleCount);
        }
    }
}
