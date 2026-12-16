#include "mainheader.h"

// mstoreNav.cpp
#include "mstoreNav.h"

MeshInfoMetadata* MStoreNav::metadata(MeshInfoIndex index) const {
    return store_.getMeshMetadata(index);
}

GPUMeshInfo* MStoreNav::gpuInfo(MeshInfoIndex index) const {
    return store_.getGPUMeshInfo(index);
}

MeshFile* MStoreNav::file(MeshInfoIndex index) const {
    return store_.getMeshFileForMesh(index);
}

LodMeshInfoMetadata* MStoreNav::lodInfo(MeshInfoIndex index) const {
    auto* mesh = metadata(index);
    return mesh ? mesh->lodInfo : nullptr;
}
