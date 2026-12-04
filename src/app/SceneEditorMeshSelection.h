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

inline bool sceneEditorLodCategoryValid(int category)
{
    return category >= 0 && category < LOD_ENTRIES_COUNT &&
        LOD_ENTRIES[category].category == category &&
        LOD_ENTRIES[category].max_index_used >= 0 && LOD_ENTRIES[category].max_index_used < 10;
}

inline std::optional<std::vector<MeshInfoIndex>> selectSceneEditorLodMeshes(
    const MeshFile& file, std::optional<MeshInfoIndex> selectedMesh, int category)
{
    if (!sceneEditorLodCategoryValid(category)) return std::nullopt;
    const auto selected = selectSceneEditorMeshes(file, selectedMesh);
    if (!selected) return std::nullopt;
    std::vector<MeshInfoIndex> result;
    for (const MeshInfoIndex mesh : *selected) {
        const std::vector<LodMeshInfoMetadata>* group = nullptr;
        for (const auto& candidate : file.lodInfos) {
            if (candidate.empty()) continue;
            for (const MeshInfoIndex level : candidate.front().meshIndex) {
                if (level == mesh) {
                    group = &candidate;
                    break;
                }
            }
            if (group) break;
        }
        if (!group || !group->front().meshIndex[0].isValid()) return std::nullopt;
        for (const auto& primitive : *group) {
            for (int level = 0; level <= LOD_ENTRIES[category].max_index_used; ++level) {
                if (!primitive.meshIndex[level].isValid()) return std::nullopt;
            }
        }
        const MeshInfoIndex root = group->front().meshIndex[0];
        if (std::find(result.begin(), result.end(), root) == result.end()) result.push_back(root);
    }
    return result;
}
