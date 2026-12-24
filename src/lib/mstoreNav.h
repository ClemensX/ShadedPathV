// mstoreNav.h
#pragma once

class MStoreNav final {
public:
    explicit MStoreNav(MStore& store) noexcept : store_(store) {}

    GPUMeshInfo* getGPUMeshInfoFromSceneObject(SceneObject* obj) const {
        GPUModel* model = store_.getGPUModel(obj);
        GPUMeshInfo* meshInfo = store_.getGPUMeshInfo(model->meshNumber);
        return meshInfo;
    }

    MeshInfoMetadata* getMeshMetadataFromSceneObject(SceneObject* obj) const {
        GPUMeshInfo* meshInfo = getGPUMeshInfoFromSceneObject(obj);
        MeshInfoMetadata* metadata = store_.getMeshMetadata(meshInfo->index);
        return metadata;
    }

    MeshInfoMetadata* metadata(MeshInfoIndex index) const;
    GPUMeshInfo* gpuInfo(MeshInfoIndex index) const;
    MeshFile* file(MeshInfoIndex index) const;
    LodMeshInfoMetadata* lodInfo(MeshInfoIndex index) const;

private:
    MStore& store_;
};