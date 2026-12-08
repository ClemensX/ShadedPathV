#pragma once

#include "SceneEditorMeshSelection.h"
#include <cmath>

inline std::optional<int> lodEditorCompatibleCategory(const MeshFile& file, MeshInfoIndex mesh)
{
    for (int category = 0; category < LOD_ENTRIES_COUNT; ++category) {
        if (selectSceneEditorLodMeshes(file, mesh, category)) return category;
    }
    return std::nullopt;
}

inline void updateLodEditorObjectTransform(MStore& store, GPUMemory& memory, SceneObject& object)
{
    glm::mat4 base(1.0f);
    store.prepareGPUModels(&object, base);
    for (ModelIndex index = object.index; index.isValid();) {
        GPUModel* model = store.getGPUModel(&object, index);
        memory.updateElement(BufferType::ModelsMoving, *model, index.raw());
        index = model->next;
    }
    store.updateMovingModelParams(&object);
}

inline const std::vector<LodMeshInfoMetadata>* lodEditorMeshGroup(const MeshFile& file, MeshInfoIndex mesh)
{
    if (!selectSceneEditorMeshes(file, mesh)) return nullptr;
    for (const auto& group : file.lodInfos) {
        if (group.empty()) continue;
        for (const auto level : group.front().meshIndex) {
            if (level == mesh && level.isValid()) {
                for (const auto& primitive : group) {
                    if (!primitive.meshIndex[0].isValid()) return nullptr;
                }
                return &group;
            }
        }
    }
    return nullptr;
}

struct LodEditorPrimitiveResult {
    std::optional<float> distance;
    int level = -1;
    std::string error;
};

struct LodEditorSimulationResult {
    std::vector<LodEditorPrimitiveResult> primitives;
    std::string error;
    bool changed = false;
};

inline LodEditorSimulationResult updateLodEditorSimulation(MStore& store, GPUMemory& memory,
    SceneObject& object, const std::vector<LodMeshInfoMetadata>& meshes, const LodEntry* definition,
    const glm::vec3& cameraPosition, bool simulate)
{
    LodEditorSimulationResult result;
    if (simulate) {
        if (!definition) {
            result.error = "The assigned category has no distance definition.";
        }
        else if (definition->max_index_used < 0 || definition->max_index_used >= 10 ||
            !std::isfinite(definition->minDistance) || !std::isfinite(definition->maxDistance) ||
            definition->minDistance > definition->maxDistance) {
            result.error = "The assigned LOD distance definition is invalid.";
        }
        else {
            for (int i = 0; i <= definition->max_index_used; ++i) {
                if (!std::isfinite(definition->dist_map[i])) {
                    result.error = "The assigned LOD distance definition is invalid.";
                    break;
                }
            }
        }
    }

    size_t modelCount = 0;
    for (ModelIndex index = object.index; index.isValid(); index = store.getGPUModel(&object, index)->next) ++modelCount;
    if (meshes.empty() || modelCount != meshes.size()) {
        result.error = "The LOD primitive list does not match the preview object.";
    }
    if (simulate) object.flags.clearFlag(MeshFlags::MESH_TYPE_LOD);
    else object.flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    const glm::mat4 transform = glm::translate(glm::mat4(1.0f), object.pos) *
        glm::rotate(glm::mat4(1.0f), object.rot.z, glm::vec3(0, 0, 1)) *
        glm::rotate(glm::mat4(1.0f), object.rot.y, glm::vec3(0, 1, 0)) *
        glm::rotate(glm::mat4(1.0f), object.rot.x, glm::vec3(1, 0, 0)) *
        glm::scale(glm::mat4(1.0f), object.scale);
    size_t primitive = 0;
    for (ModelIndex index = object.index; index.isValid(); ++primitive) {
        GPUModel* model = store.getGPUModel(&object, index);
        const ModelIndex next = model->next;
        LodEditorPrimitiveResult status;
        if (primitive < meshes.size()) {
            const auto& lodMeshes = meshes[primitive];
            if (!lodMeshes.meshIndex[0].isValid()) {
                status.error = "LOD 0 mesh is missing.";
            }
            else {
                const GPUMeshInfo* root = store.getGPUMeshInfo(lodMeshes.meshIndex[0]);
                const glm::vec3 center = (root->boundingBox.min + root->boundingBox.max) * 0.5f;
                const glm::vec3 worldCenter = glm::vec3(transform * root->baseTransform * glm::vec4(center, 1.0f));
                const float distance = glm::distance(cameraPosition, worldCenter);
                if (!std::isfinite(distance)) {
                    status.error = "Primitive distance is invalid.";
                }
                else {
                    status.distance = distance;
                }
                if (status.distance && result.error.empty() && simulate && distance >= definition->minDistance && distance < definition->maxDistance) {
                    status.level = 0;
                    for (int i = definition->max_index_used; i >= 0; --i) {
                        if (definition->dist_map[i] < 0.0f) {
                            status.level = -1;
                            break;
                        }
                        if (distance >= definition->dist_map[i]) {
                            status.level = i;
                            break;
                        }
                    }
                    if (status.level >= 0 && !lodMeshes.meshIndex[status.level].isValid()) {
                        status.error = "The selected LOD level is missing.";
                        status.level = -1;
                    }
                }
            }
        }
        GPUModel updated = *model;
        if (simulate) updated.flags &= ~PBRShader::MODEL_RENDER_FLAG_GPU_LOD;
        else updated.flags |= PBRShader::MODEL_RENDER_FLAG_GPU_LOD;
        const bool hidden = !result.error.empty() || !status.error.empty() || (simulate && status.level < 0) ||
            object.flags.hasFlag(MeshFlags::RENDER_DISABLE);
        if (hidden) updated.flags |= PBRShader::MODEL_RENDER_FLAG_DISABLE;
        else updated.flags &= ~PBRShader::MODEL_RENDER_FLAG_DISABLE;
        if (result.error.empty() && status.error.empty()) {
            const int level = simulate ? status.level : 0;
            if (level >= 0) updated.meshNumber = meshes[primitive].meshIndex[level];
        }
        if (updated.meshNumber != model->meshNumber || updated.flags != model->flags) {
            *model = updated;
            memory.updateElement(BufferType::ModelsMoving, *model, index.raw());
            result.changed = true;
        }
        result.primitives.push_back(std::move(status));
        index = next;
    }
    return result;
}

inline SceneObject* replaceLodEditorObject(MStore& store, GPUMemory& memory, const MeshFile& file, MeshInfoIndex mesh, int category, bool simulate)
{
    const auto* group = lodEditorMeshGroup(file, mesh);
    if (!group || (!simulate && !selectSceneEditorLodMeshes(file, mesh, category))) return nullptr;
    const MeshInfoIndex root = group->front().meshIndex[0];

    store.clearSceneObjects();
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    if (!simulate) flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    SceneObject* object = store.addObject(root, glm::vec3(0.0f), flags, category);
    if (!object) return nullptr;
    object->pos = glm::vec3(0.0f);
    object->rot = glm::vec3(0.0f);
    object->scale = glm::vec3(1.0f);
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        model->material_lod_category = category;
        index = model->next;
    }
    updateLodEditorObjectTransform(store, memory, *object);
    return object;
}
