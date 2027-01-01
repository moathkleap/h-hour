// Import prepared rigid vehicles only. The two GLBs have a shared UV atlas,
// hull first and turret second, with the turret vertices local to its pivot.
#pragma once
#include "Models.h"
#include "rlgl.h"
#include <set>

namespace {
struct VehicleLod {
    Model model{};
    Builder parts[2];
    Texture2D atlas{};
    int triangles = 0;
    VehicleLod() = default;
    VehicleLod(const VehicleLod&) = delete;
    ~VehicleLod() {
        // UnloadModel releases mesh and material storage, not the maps.
        std::set<unsigned> released;
        for (int i = 0; i < model.materialCount; ++i)
            for (int j = 0; j <= MATERIAL_MAP_BRDF; ++j) {
                Texture2D t = model.materials[i].maps[j].texture;
                if (t.id && t.id != rlGetTextureIdDefault() && released.insert(t.id).second) UnloadTexture(t);
            }
        if (model.meshes || model.materials) UnloadModel(model);
    }

    bool read(const std::string& path, int budget) {
        model = LoadModel(path.c_str());
        if (!IsModelValid(model) || model.meshCount != 2 || model.boneCount) return false;
        for (int i = 0; i < 2; ++i) {
            const Mesh& m = model.meshes[i];
            if (!m.vertices || !m.normals || !m.texcoords || m.triangleCount < 1 ||
                m.triangleCount > budget - triangles || m.vertexCount > 65535) return false;
            triangles += m.triangleCount;
            const int material = model.meshMaterial[i];
            if (material < 0 || material >= model.materialCount) return false;
            Texture2D t = model.materials[material].maps[MATERIAL_MAP_ALBEDO].texture;
            if (!t.id || t.id == rlGetTextureIdDefault() || t.width > 2048 || t.height > 2048 ||
                (i && t.id != atlas.id)) return false;
            atlas = t;
            for (int j = 0; j < 3 * m.triangleCount; ++j) {
                const int k = m.indices ? m.indices[j] : j;
                if (k >= m.vertexCount) return false;
                const float *p = m.vertices + k*3, *n = m.normals + k*3, *uv = m.texcoords + k*2;
                for (int a = 0; a < 3; ++a)
                    if (!std::isfinite(p[a]) || std::fabs(p[a]) > 3 || !std::isfinite(n[a])) return false;
                if (!std::isfinite(uv[0]) || !std::isfinite(uv[1])) return false;
                parts[i].v.push_back({{p[0],p[1],p[2]}, {n[0],n[1],n[2]}, {uv[0],uv[1]}, {255,255,255,MatCount}, {}, 1});
            }
        }
        return true;
    }
};

bool loadVehicle(Models::Pair& out, const ModelPlan& plan, const std::string& path) {
    if (!FileExists((path + "/near.glb").c_str())) return false;
    VehicleLod nearMesh, farMesh;
    if (!nearMesh.read(path + "/near.glb", 12000) || !farMesh.read(path + "/far.glb", 3000) ||
        farMesh.triangles >= nearMesh.triangles) {
        TraceLog(LOG_WARNING, "Rejected vehicle LOD pair: %s", path.c_str());
        return false;
    }
    Texture2D atlas = nearMesh.atlas;
    for (int i = 0; i < nearMesh.model.materialCount; ++i)
        nearMesh.model.materials[i].maps[MATERIAL_MAP_ALBEDO].texture = {};
    GenTextureMipmaps(&atlas);
    SetTextureFilter(atlas, TEXTURE_FILTER_TRILINEAR);
    out.body = {nearMesh.parts[0].upload(), farMesh.parts[0].upload(), atlas};
    out.head = {nearMesh.parts[1].upload(), farMesh.parts[1].upload(), atlas};
    out.hasHead = true;
    out.headX = plan.headX; out.headY = plan.headY;
    out.height = plan.height; out.vents = plan.vents; out.muzzle = plan.muzzle;
    TraceLog(LOG_INFO, "Vehicle GLB %s: %d / %d triangles", path.c_str(), nearMesh.triangles, farMesh.triangles);
    return true;
}
}
