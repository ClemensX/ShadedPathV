#pragma once

inline std::optional<std::vector<MeshInfoIndex>> selectSceneEditorMeshes(
    const MeshFile& file, std::optional<MeshInfoIndex> selectedMesh)
{
    std::vector<MeshInfoIndex> meshes;
    for (const MeshFileEntry& mesh : file.mainMeshes) {
        if (!selectedMesh || mesh.meshIndex == *selectedMesh) {
            meshes.push_back(mesh.meshIndex);
        }
    }
    if (meshes.empty()) {
        return std::nullopt;
    }
    return meshes;
}
