#pragma once

#include "SceneEditorMeshSelection.h"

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

inline void setLodEditorSimulation(MStore& store, GPUMemory& memory, SceneObject& object, bool simulate)
{
    if (simulate) object.flags.clearFlag(MeshFlags::MESH_TYPE_LOD);
    else object.flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    for (ModelIndex index = object.index; index.isValid();) {
        GPUModel* model = store.getGPUModel(&object, index);
        if (simulate) model->flags &= ~PBRShader::MODEL_RENDER_FLAG_GPU_LOD;
        else model->flags |= PBRShader::MODEL_RENDER_FLAG_GPU_LOD;
        memory.updateElement(BufferType::ModelsMoving, *model, index.raw());
        index = model->next;
    }
}

inline SceneObject* replaceLodEditorObject(MStore& store, GPUMemory& memory, const MeshFile& file, MeshInfoIndex mesh, int category, bool simulate)
{
    const auto selected = selectSceneEditorLodMeshes(file, mesh, category);
    if (!selected || selected->size() != 1) return nullptr;

    store.clearSceneObjects();
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    if (!simulate) flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    SceneObject* object = store.addObject(selected->front(), glm::vec3(0.0f), flags, category);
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
