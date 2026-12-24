#include "mainheader.h"
#include "../app/SceneEditorMeshSelection.h"
#include <gtest/gtest.h>

TEST(SceneEditorMeshSelection, SelectsAllMainMeshesWithoutPrimitives)
{
    MeshFile file;
    file.mainMeshes = { { "first", MeshInfoIndex{ 1 } }, { "second", MeshInfoIndex{ 3 } } };
    file.allMeshes = { file.mainMeshes[0], { "primitive", MeshInfoIndex{ 2 }, false }, file.mainMeshes[1] };

    const auto meshes = selectSceneEditorMeshes(file, std::nullopt);
    ASSERT_TRUE(meshes.has_value());
    EXPECT_EQ(*meshes, (std::vector<MeshInfoIndex>{ MeshInfoIndex{ 1 }, MeshInfoIndex{ 3 } }));
}

TEST(SceneEditorMeshSelection, SelectsOnlyRequestedMainMesh)
{
    MeshFile file;
    file.mainMeshes = { { "first", MeshInfoIndex{ 1 } }, { "second", MeshInfoIndex{ 3 } } };
    file.allMeshes = { file.mainMeshes[0], { "primitive", MeshInfoIndex{ 2 }, false }, file.mainMeshes[1] };

    const auto meshes = selectSceneEditorMeshes(file, MeshInfoIndex{ 3 });
    ASSERT_TRUE(meshes.has_value());
    EXPECT_EQ(*meshes, (std::vector<MeshInfoIndex>{ MeshInfoIndex{ 3 } }));
    EXPECT_FALSE(selectSceneEditorMeshes(file, MeshInfoIndex{ 2 }).has_value());
    EXPECT_FALSE(selectSceneEditorMeshes(file, MeshInfoIndex{ 9 }).has_value());
}

TEST(SceneEditorMeshSelection, RejectsEmptyFile)
{
    const MeshFile file;
    EXPECT_FALSE(selectSceneEditorMeshes(file, std::nullopt).has_value());
    EXPECT_FALSE(selectSceneEditorMeshes(file, MeshInfoIndex{ 1 }).has_value());
}

TEST(SceneEditorMeshSelection, SelectsLodRootsAndDeduplicatesLevels)
{
    MeshFile file;
    LodMeshInfoMetadata first;
    LodMeshInfoMetadata primitive;
    LodMeshInfoMetadata second;
    for (uint32_t i = 0; i < 10; ++i) {
        first.meshIndex[i] = MeshInfoIndex{ i + 1 };
        primitive.meshIndex[i] = MeshInfoIndex{ i + 21 };
        second.meshIndex[i] = MeshInfoIndex{ i + 41 };
        file.mainMeshes.push_back({ "first", first.meshIndex[i] });
        file.mainMeshes.push_back({ "second", second.meshIndex[i] });
    }
    file.lodInfos = { { first, primitive }, { second } };

    const auto selected = selectSceneEditorLodMeshes(file, MeshInfoIndex{ 7 }, LOD_CATEGORY_GENERAL);
    ASSERT_TRUE(selected);
    EXPECT_EQ(*selected, (std::vector<MeshInfoIndex>{ MeshInfoIndex{ 1 } }));
    const auto all = selectSceneEditorLodMeshes(file, std::nullopt, LOD_CATEGORY_SMALL_GRASS);
    ASSERT_TRUE(all);
    EXPECT_EQ(*all, (std::vector<MeshInfoIndex>{ MeshInfoIndex{ 1 }, MeshInfoIndex{ 41 } }));
    EXPECT_FALSE(selectSceneEditorLodMeshes(file, MeshInfoIndex{ 22 }, LOD_CATEGORY_GENERAL));
    EXPECT_FALSE(selectSceneEditorLodMeshes(file, std::nullopt, LOD_CATEGORY_INVISIBLE));
    EXPECT_FALSE(selectSceneEditorLodMeshes(file, std::nullopt, -1));

    file.lodInfos[0][1].meshIndex[5] = MeshInfoIndex::invalid();
    EXPECT_FALSE(selectSceneEditorLodMeshes(file, MeshInfoIndex{ 1 }, LOD_CATEGORY_GENERAL));
    EXPECT_TRUE(selectSceneEditorLodMeshes(file, MeshInfoIndex{ 1 }, LOD_CATEGORY_SMALL_GRASS));
    EXPECT_FALSE(selectSceneEditorLodMeshes(file, std::nullopt, LOD_CATEGORY_GENERAL));
}
