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
