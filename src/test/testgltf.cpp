
#include "mainheader.h"
#include "test.h"
#include "TextureAnalyzer.h"
#include "../app/LODEditorObjectSelection.h"
//#include <gtest/gtest.h>


using namespace std;
using namespace glm;

class GLTFParserTest : public WorkingDirectoryTest {
protected:
    ShadedPathEngine* engine = nullptr;

    void SetUp() override {
        WorkingDirectoryTest::SetUp();

        // Create engine instance
        engine = new ShadedPathEngine();
        minimalEngineInitialization(engine, 50, "test_samples");

        // Set up test data folder structure
        //setupTestDataFolder();
        engine->files.findAssetFolder("test_samples");
    }

    void TearDown() override {
        if (engine) {
            delete engine;
            engine = nullptr;
        }
        WorkingDirectoryTest::TearDown();
    }
};

TEST_F(GLTFParserTest, ClearSceneObjectsResetsModelsAndAllowsReplacement) {
    MStore& store = engine->mstore;
    MeshFile* meshFile = store.loadMesh("cube_single.gltf", "SceneResetTest");
    ASSERT_NE(meshFile, nullptr);
    ASSERT_FALSE(meshFile->allMeshes.empty());
    const MeshInfoIndex meshIndex = meshFile->allMeshes[0].meshIndex;
    MeshFlagsCollection movingFlags;
    movingFlags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    ASSERT_NE(store.addObject(meshIndex, glm::vec3(1.0f)), nullptr);
    ASSERT_NE(store.addObject(meshIndex, glm::vec3(2.0f), movingFlags), nullptr);
    ASSERT_EQ(store.getSceneObjectCount(), 1u);
    ASSERT_EQ(store.getMovingSceneObjectCount(), 1u);

    store.clearSceneObjects();
    EXPECT_EQ(store.getSceneObjectCount(), 0u);
    EXPECT_EQ(store.getMovingSceneObjectCount(), 0u);
    auto& memory = engine->globalRendering.gpuMemory;
    EXPECT_EQ(memory.getElementCount(BufferType::Models), 0u);
    EXPECT_EQ(memory.getElementCount(BufferType::ModelsMoving), 0u);
    EXPECT_EQ(memory.getElementCount(BufferType::ModelsParam), 0u);

    ASSERT_NE(store.addObject(meshIndex, glm::vec3(3.0f)), nullptr);
    ASSERT_NE(store.addObject(meshIndex, glm::vec3(4.0f), movingFlags), nullptr);
    EXPECT_EQ(store.getSceneObjectCount(), 1u);
    EXPECT_EQ(store.getMovingSceneObjectCount(), 1u);
    EXPECT_EQ(store.getSceneObject(0)->pos, glm::vec3(3.0f));
    EXPECT_EQ(store.getMovingSceneObject(0)->pos, glm::vec3(4.0f));
    EXPECT_EQ(store.getGPUModel(store.getSceneObject(0))->meshNumber, meshIndex);
    EXPECT_EQ(store.getGPUModel(store.getMovingSceneObject(0))->meshNumber, meshIndex);
}

class GLTF_OLD : public WorkingDirectoryTest {
protected:
    ShadedPathEngine* engine = nullptr;

    void SetUp() override {
        WorkingDirectoryTest::SetUp();

        // Create engine instance
        engine = new ShadedPathEngine();
        minimalEngineInitialization(engine);

        // Set up test data folder structure
        //setupTestDataFolder();
        engine->files.findAssetFolder("test_samples");
    }

    void TearDown() override {
        if (engine) {
            delete engine;
            engine = nullptr;
        }
        WorkingDirectoryTest::TearDown();
    }

    // Helper to validate basic MeshInfo structure
    void validateMeshInfo(MeshInfo* mi, const std::string& expectedId, int expectedPrimitiveIndex = 0) {
        ASSERT_NE(mi, nullptr) << "MeshInfo should not be null for id: " << expectedId;
        EXPECT_EQ(mi->id, expectedId);
        EXPECT_TRUE(mi->available) << "Mesh should be available: " << expectedId;
        EXPECT_EQ(mi->gltfPrimitiveIndex, expectedPrimitiveIndex);
        EXPECT_GT(mi->vertices.size(), 0) << "Mesh should have vertices: " << expectedId;
        EXPECT_GT(mi->indices.size(), 0) << "Mesh should have indices: " << expectedId;
    }

    // Helper to validate MeshCollection structure
    void validateCollection(MeshCollection* coll, const std::string& expectedId) {
        ASSERT_NE(coll, nullptr) << "MeshCollection should not be null for id: " << expectedId;
        EXPECT_EQ(coll->id, expectedId);
        EXPECT_TRUE(coll->available);
        EXPECT_GT(coll->meshCount(), 0) << "Collection should contain allMeshes";
    }

    // Helper to count major meshes (non-additional primitives)
    int countMajorMeshes(MeshCollection* coll) {
        int count = 0;
        for (auto* mi : *coll) {
            if (!mi->isAdditionalPrimitive()) {
                count++;
            }
        }
        return count;
    }

    // Helper to validate LOD structure
    void validateLODStructure(MeshCollection* coll, int expectedLODCount) {
        int majorCount = countMajorMeshes(coll);
        EXPECT_EQ(majorCount, expectedLODCount)
            << "Expected " << expectedLODCount << " LOD levels, found " << majorCount;

        // Verify LOD flags are set
        for (auto* mi : *coll) {
            if (majorCount == 10) {
                EXPECT_TRUE(mi->isLodMesh()) << "Mesh should have LOD flag: " << mi->id;
            }
        }

        // Verify primitive map is filled
        coll->logLodMeshes();
    }

    // Helper to validate primitive chaining
    void validatePrimitiveChain(MeshInfo* firstPrimitive, int expectedChainLength) {
        ASSERT_NE(firstPrimitive, nullptr);
        EXPECT_EQ(firstPrimitive->gltfPrimitiveIndex, 0)
            << "First mesh in chain should have primitive index 0";

        int chainLength = 1;
        MeshInfo* current = firstPrimitive;

        while (current->gltfNextPrimitiveIndex >= 0) {
            chainLength++;
            int nextIndex = current->gltfNextPrimitiveIndex;
            auto* coll = engine->meshStore.meshCollectionStore.getMeshCollectionByIndex(
                current->collectionStoreIndex);
            ASSERT_NE(coll, nullptr);
            current = coll->getMeshInfoAt(nextIndex);
            ASSERT_NE(current, nullptr) << "Chained primitive should exist";
        }

        EXPECT_EQ(chainLength, expectedChainLength)
            << "Expected primitive chain length: " << expectedChainLength
            << ", found: " << chainLength;
    }
};

TEST_F(GLTF_OLD, TextureReuse) {
    string glbFile = engine->files.findFile("cube_single.gltf", FileCategory::MESH, false);
    EXPECT_NE(0, glbFile.size()); // check that we found file

    int cur_global_textures = engine->textureStore.size();
    engine->meshStore.loadMesh("cube_single.gltf", "SingleMesh");
    int textures_after_mesh_loading = engine->textureStore.size();
    EXPECT_EQ(textures_after_mesh_loading, cur_global_textures + 3) << "Expected 3 new texture to be loaded";

    // now load the same mesh again with a different name - should reuse textures:
    //engine->meshStore.loadMesh("mesh_with_lods.gltf", "SingleMeshCopy");
    engine->meshStore.loadMesh("cube_single.gltf", "SingleMeshCopy");
    int textures_after_second_load = engine->textureStore.size();
    EXPECT_EQ(textures_after_second_load, textures_after_mesh_loading) << "Expected textures to be reused";

}


// Test 1: Single mesh with no primitives or LODs
TEST_F(GLTF_OLD, SingleMesh_NoPrimitives) {
    engine->files.findAssetFolder("test_samples");
    string glbFile = engine->files.findFile("cube_single.gltf", FileCategory::MESH, false);
    EXPECT_NE(0, glbFile.size()); // check that we found file

    engine->meshStore.loadMesh("cube_single.gltf", "SingleMesh");

    MeshInfo* mi = engine->meshStore.getMesh("SingleMesh");
    ASSERT_NE(mi, nullptr) << "MeshInfo should not be null for id: SingleMesh";
    validateMeshInfo(mi, "SingleMesh", 0);

    // Verify it's not LOD and not an additional primitive
    EXPECT_FALSE(mi->isLodMesh());
    EXPECT_FALSE(mi->isAdditionalPrimitive());
    EXPECT_NE(mi->gltfMeshIndex, -1); // mesh loaded from gltf file
    EXPECT_EQ(mi->gltfNextPrimitiveIndex, -1); // No chained primitives
}

// Test new gltf implementation
TEST_F(GLTFParserTest, SingleMesh_NoPrimitives) {
    MStore& mstore = engine->mstore;
    engine->files.findAssetFolder("test_samples");
    string glbFile = engine->files.findFile("cube_single.gltf", FileCategory::MESH, false);
    EXPECT_NE(0, glbFile.size()); // check that we found file

    int cur_global_textures = engine->textureStore.size();
    auto meshCount = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos);
    engine->mstore.loadMesh("cube_single.gltf", "SingleMesh");
    int textures_after_mesh_loading = engine->textureStore.size();

    EXPECT_EQ(textures_after_mesh_loading, cur_global_textures + 3) << "Expected 3 new texture to be loaded";

    // check mesh count in file:
    MeshFile* meshFile = mstore.getMeshFileByID("SingleMesh");
    EXPECT_EQ(meshFile->allMeshes.size(), 1) << "Expected 1 mesh in gltf file cube_single.gltf";

    // access textures of the mesh:
    size_t textureCount = mstore.gltf.getTextureCount();
    EXPECT_EQ(textureCount, 3) << "Expected 3 textures for SingleMesh";
    for (size_t i = 0; i < textureCount; ++i) {
        auto globIdx = mstore.gltf.getGlobalTextureIndex(static_cast<int>(i));
        auto* texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(globIdx));
        Log("Texture " << i << ": global index = " << globIdx << ", id = " << texInfo->id << ", filename = " << texInfo->filename << "\n");
    }
    auto meshCountAfterLoad = engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos);
    EXPECT_GT(meshCountAfterLoad, meshCount) << "Expected mesh count to increase after loading";

    auto loaded = mstore.getMeshFileByID("SingleMesh"); // ensure we can retrieve the mesh file by ID
    EXPECT_EQ(loaded->allMeshes.size(), 1); // should be 1 mesh
    auto meshInfo = mstore.getGPUMeshInfo(loaded->allMeshes[0].meshIndex);
    const auto meshMetadata = mstore.getMeshMetadata(loaded->allMeshes[0].meshIndex);
    EXPECT_EQ(meshMetadata->name, "Cube");

    // access newest mesh info, from the file just loaded:
    const GPUMaterial* material = mstore.getGPUMaterial(meshInfo->material);
    EXPECT_GT(material->baseColorTextureSet, 0);
    EXPECT_GT(material->physicalDescriptorTextureSet, 0);
    EXPECT_GT(material->normalTextureSet, 0);
    EXPECT_TRUE(material->occlusionTextureSet == -1);
    EXPECT_TRUE(material->emissiveTextureSet == -1);

    auto* texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(material->baseColorTextureSet));
    //Log("Texture: global index = " << material->baseColorTextureSet << ", id = " << texInfo->id << ", filename = " << texInfo->filename << "\n");

    // Example validations:
    // 1. Check if texture has expected color distribution
    // glm::vec4 expectedMean(0.5f, 0.5f, 0.5f, 1.0f); // Gray with full alpha
    // auto colorResult = TextureAnalyzer::validateColorRange(stats, expectedMean, 0.2f);
    // EXPECT_TRUE(colorResult.passed) << colorResult.message;

    // 2. Check if texture has reasonable variance (not solid color or too noisy)
    // auto varianceResult = TextureAnalyzer::validateVariance(stats, 0.05f, 0.3f);
    // EXPECT_TRUE(varianceResult.passed) << varianceResult.message;

    // 3. Check if texture is mostly a solid color
    // bool isSolid = TextureAnalyzer::isSolidColor(stats);
    // Log("Is solid color: " << (isSolid ? "yes" : "no") << "\n");

    // Analyze texture data using TextureAnalyzer
    
    auto lightRedColor = glm::vec3(0.80f, 0.32f, 0.32f);
    auto darkRedColor = glm::vec3(0.40f, 0.149f, 0.149f);
    auto greenColor = glm::vec3(0.0f, 0.502f, 0.0f);
    auto normalColor = glm::vec3(0.502f, 0.502f, 1.0f);
    auto stats = TextureAnalyzer::analyzeTexture(engine, texInfo);
    //TextureAnalyzer::printStats(stats, "BaseColor Texture");

    auto colorResult = TextureAnalyzer::validateDominantColor(stats, lightRedColor, 0.50f);
    EXPECT_TRUE(colorResult.passed) << colorResult.message;
    colorResult = TextureAnalyzer::validateDominantColor(stats, darkRedColor, 0.50f);
    EXPECT_TRUE(colorResult.passed) << colorResult.message;

    texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(material->physicalDescriptorTextureSet));
    stats = TextureAnalyzer::analyzeTexture(engine, texInfo);
    EXPECT_TRUE(TextureAnalyzer::isSolidColor(stats));
    colorResult = TextureAnalyzer::validateDominantColor(stats, greenColor, 1.00f);
    EXPECT_TRUE(colorResult.passed) << colorResult.message;

    texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(material->normalTextureSet));
    stats = TextureAnalyzer::analyzeTexture(engine, texInfo);
    EXPECT_TRUE(TextureAnalyzer::isSolidColor(stats));
    colorResult = TextureAnalyzer::validateDominantColor(stats, normalColor, 1.00f);
    EXPECT_TRUE(colorResult.passed) << colorResult.message;

    // check vertices and indices
    EXPECT_GT(meshMetadata->vertices.size(), 0);
    EXPECT_GT(meshMetadata->indices.size(), 0);
}

// Test access to mesh info, textures, model and material
TEST_F(GLTFParserTest, SingleMesh_CheckShaderData) {
    MStore& mstore = engine->mstore;
    engine->mstore.loadMesh("cube_single.gltf", "SingleMesh");

    MeshFile* meshFile = mstore.getMeshFileByID("SingleMesh");
    MeshInfoIndex meshIndex = meshFile->allMeshes[0].meshIndex;
    GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
    MeshInfoMetadata* meshMetadata = mstore.getMeshMetadata(meshIndex);
    GPUMaterial* material = mstore.getGPUMaterial(meshInfo->material);

    EXPECT_NE(meshInfo, nullptr);
    EXPECT_NE(meshMetadata, nullptr);
    EXPECT_NE(material, nullptr);

    // material and textures
    EXPECT_GT(material->baseColorTextureSet, 0);
    EXPECT_GT(material->physicalDescriptorTextureSet, 0);
    EXPECT_GT(material->normalTextureSet, 0);
    TextureInfo* texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(material->baseColorTextureSet));
    EXPECT_NE(texInfo, nullptr);
    texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(material->physicalDescriptorTextureSet));
    EXPECT_NE(texInfo, nullptr);
    texInfo = engine->textureStore.getTextureByIndex(static_cast<uint32_t>(material->normalTextureSet));
    EXPECT_NE(texInfo, nullptr);

    // mesh vertex data:
    EXPECT_EQ(meshMetadata->vertices.size(), 24); // cube_single.gltf has 24 vertices
    EXPECT_EQ(meshMetadata->indices.size(), 36); // cube_single.gltf has 36 indices (12 triangles)
    mstore.getBoundingBox(meshInfo->boundingBox, *meshInfo);
    EXPECT_EQ(meshInfo->boundingBox.min, glm::vec3(-1.0f, -1.0f, -1.0f));
    EXPECT_EQ(meshInfo->boundingBox.max, glm::vec3(1.0f, 1.0f, 1.0f));

    // stationary objects:
    for (uint32_t i = 0; i < engine->getMaxObjects(); ++i) {
        auto obj = engine->mstore.addObject(meshIndex, glm::vec3(0.0f, 0.0f, 0.0f));
        EXPECT_TRUE(obj != nullptr) << "Failed to add object at index " << i;
        EXPECT_EQ(obj->index.raw(), i);
    }
    // adding another object should exit()
    //engine->mstore.addObject(meshIndex, glm::vec3(0.0f, 0.0f, 0.0f));

    // moving objects:
    for (uint32_t i = 0; i < engine->getMaxMovingObjects(); ++i) {
        MeshFlagsCollection flagsMoving;
        flagsMoving.setFlag(MeshFlags::RENDER_TYPE_MOVING);
        auto obj = engine->mstore.addObject(meshIndex, glm::vec3(0.0f, 0.0f, 0.0f), flagsMoving);
        EXPECT_TRUE(obj != nullptr) << "Failed to add moving object at index " << i;
        EXPECT_EQ(obj->index.raw(), i);
    }
}

// Test meshlet generation and access to meshlet data
TEST_F(GLTFParserTest, Meshlets) {
    MStore& mstore = engine->mstore;
    engine->mstore.loadMesh("cube_single.gltf", "SingleMesh");
    MeshFile* meshFile = mstore.getMeshFileByID("SingleMesh");
    MeshInfoIndex meshIndex = meshFile->allMeshes[0].meshIndex;
    MeshInfoMetadata* meshMetadata = mstore.getMeshMetadata(meshIndex);

    EXPECT_FALSE(meshMetadata->hasMeshlets()) << "cube_single.gltf should not have meshlets without generating them";

    // now load again with meshlet generation enabled:
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    flags.setFlag(MeshFlags::FORCE_RELOAD);
    engine->mstore.loadMesh("cube_single.gltf", "SingleMesh_Meshlets", flags);
    meshFile = mstore.getMeshFileByID("SingleMesh_Meshlets");
    meshIndex = meshFile->allMeshes[0].meshIndex;
    meshMetadata = mstore.getMeshMetadata(meshIndex);

    EXPECT_TRUE(meshMetadata->hasMeshlets()) << "cube_single.gltf meshlet regeneration failed";

    // upload all to GPU
    engine->shaders.pbrShader.initialUpload(true);
    auto m = mstore.getGPUMeshInfo(meshIndex);
    EXPECT_NE(m->vertexOffset, 0) << "GPUMeshInfo should not be null after upload";
}

// Test access to mesh info, textures, model and material
TEST_F(GLTFParserTest, Mesh_Indices) {
    MStore& mstore = engine->mstore;
    engine->mstore.loadMesh("cube_single.gltf", "SingleMesh");
    MeshFile* meshFile = mstore.getMeshFileByID("SingleMesh");
    MeshInfoIndex meshIndex = meshFile->allMeshes[0].meshIndex;
    EXPECT_EQ(meshIndex.asSize(), 0) << "Expected mesh index 0 for first mesh";
    MeshInfoMetadata* meshMetadata = mstore.getMeshMetadata(meshIndex);
    EXPECT_GT(meshMetadata->vertices.size(), 0) << "Expected non-zero vertex count";
    EXPECT_GT(meshMetadata->indices.size(), 0) << "Expected non-zero index count";
    GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
    EXPECT_EQ(meshInfo->index.asSize(), meshIndex.asSize()) << "GPUMeshInfo index should match mesh index";

    // now load again and check higher indices:
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::FORCE_RELOAD);
    engine->mstore.loadMesh("cube_single.gltf", "SingleMesh_Meshlets", flags);
    meshFile = mstore.getMeshFileByID("SingleMesh_Meshlets");
    meshIndex = meshFile->allMeshes[0].meshIndex;
    uint32_t mIdx = meshIndex.asSize();
    EXPECT_EQ(mIdx, 1) << "Expected mesh index 1 for second mesh";
    MeshInfoMetadata* meshMetadata2 = mstore.getMeshMetadata(meshIndex);
    EXPECT_NE(meshMetadata2, meshMetadata) << "Expected new MeshInfoMetadata for second mesh";
    meshInfo = mstore.getGPUMeshInfo(meshIndex);
    EXPECT_EQ(meshInfo->index.asSize(), mIdx) << "GPUMeshInfo index should match mesh index for second mesh";

    // recheck GPUMeshInfo array:
    EXPECT_EQ(engine->globalRendering.gpuMemory.getElementCount(BufferType::MeshInfos), 2) << "Expected 2 GPUMeshInfo entries after loading two allMeshes";
    auto mesh0 = mstore.getGPUMeshInfo(static_cast<MeshInfoIndex>(0));
    uint32_t mesh0idx = mesh0->index.asSize();
    EXPECT_EQ(mesh0idx, 0) << "First GPUMeshInfo index should be 0";
    auto mesh1 = mstore.getGPUMeshInfo(static_cast<MeshInfoIndex>(1));
    uint32_t mesh1idx = mesh1->index.asSize();
    EXPECT_EQ(mesh1idx, 1) << "Second GPUMeshInfo index should be 1";
    EXPECT_NE(mesh0, mesh1) << "GPUMeshInfo entries should be distinct";
}

// test gltf files with more than one primitive
TEST_F(GLTFParserTest, MultiMesh_TwoPartTree) {
    MStore& mstore = engine->mstore;
    TextureStore& tstore = engine->textureStore;
    engine->setTextureReuse(false); // disable texture reuse for this test (otherwise texture counting is off)

    int numTextures = tstore.size();

    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    engine->mstore.loadMesh("tree_primitives.gltf", "tree", flags);
    EXPECT_EQ(mstore.getMeshFiles().size(), 1) << "Expected 1 mesh file loaded";
    int numTexturesLoaded = tstore.size() - numTextures;

    MeshFile* meshFile = mstore.getMeshFileByID("tree");
    EXPECT_EQ(meshFile->allMeshes.size(), 2) << "Expected 2 allMeshes in tree_primitives.gltf";

    for (size_t i = 0; i < meshFile->allMeshes.size(); ++i) {
        MeshInfoIndex meshIndex = meshFile->allMeshes[i].meshIndex;
        MeshInfoMetadata* meshMetadata = mstore.getMeshMetadata(meshIndex);
        GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
        EXPECT_TRUE(meshMetadata->hasMeshlets()) << "meshlet regeneration failed for primitive " << i;
        // log triangle count and vertex count
        Log("Primitive " << i << ": vertices = " << meshMetadata->vertices.size()
            << ", triangles = " << meshMetadata->indices.size() / 3
            << ", meshlets = " << meshMetadata->meshletsForMesh.meshlets.size() << "\n");
        Log("  has next index: " << meshInfo->next.raw() << "\n");
        // check material and textures
        GPUMaterial* material = mstore.getGPUMaterial(meshInfo->material);
        Log("Material for primitive " << i << ": baseColorTextureSet = " << material->baseColorTextureSet
            << ", physicalDescriptorTextureSet = " << material->physicalDescriptorTextureSet
            << ", normalTextureSet = " << material->normalTextureSet << "\n");
    }

    // verify basic gltf parsing data:
    // assert number of textures loaded: There are 6 textures in the file, but 2 roughnes sand normal textures are
    // the same, so we have to disable texture reuse to get 6 textures loaded!
    EXPECT_EQ(numTexturesLoaded, 6) << "Expected 6 new textures loaded for tree_primitives.gltf";

    // add a stationary object
    MeshInfoIndex meshIndex = meshFile->allMeshes[0].meshIndex;
    GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
    SceneObject* object = mstore.addObject(meshIndex, vec3(0.0f, 0.0f, 0.0f));
    EXPECT_TRUE(!object->flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING)) << "Object should be stationary";

    // check linking to next primitive:
    MeshInfoIndex meshIndex2 = meshFile->allMeshes[1].meshIndex;
    GPUMeshInfo* meshInfo2 = mstore.getGPUMeshInfo(meshIndex2);
    GPUModel* model = mstore.getGPUModel(object);
    EXPECT_TRUE(meshInfo->next.isValid()) << "Object mesh should have another primitive";
    EXPECT_EQ(meshInfo2->index, meshInfo->next) << "Next primitive index should match";
    EXPECT_EQ(model->meshNumber, meshInfo->index) << "Model's mesh index should match first primitive";
    ASSERT_TRUE(model->next.isValid()) << "Model should have next primitive";
    // get next stationary model:
    GPUModel* model2 = mstore.getGPUModel(object, model->next);
    EXPECT_EQ(model2->meshNumber, meshInfo2->index) << "Second model's mesh index should match second primitive";

    // check transform:
    mat4 baseTransform = mat4(1.0); // use unmodified base transform from gltf
    mstore.prepareGPUModels(object, baseTransform);
    EXPECT_EQ(model->model, mat4(1.0)) << "Model transform should be identity";
    EXPECT_EQ(model->model, model2->model) << "Models transform should be the same for each primitive (gltf transform will be applied in shader)";

    // check main meshes list:
    EXPECT_EQ(meshFile->mainMeshes.size(), 1) << "Expected 1 main mesh";
    EXPECT_EQ(meshFile->mainMeshes[0].meshIndex, meshFile->allMeshes[0].meshIndex) << "Main mesh should be the first mesh";

}

// test gltf files with multiple objects
TEST_F(GLTFParserTest, MultiMesh) {
    MStore& mstore = engine->mstore;
    TextureStore& tstore = engine->textureStore;
    engine->setTextureReuse(false); // disable texture reuse for this test (otherwise texture counting is off)

    int numTextures = tstore.size();

    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    engine->mstore.loadMesh("multiple_objects.gltf", "multi", flags);
    EXPECT_EQ(mstore.getMeshFiles().size(), 1) << "Expected 1 mesh file loaded";
    int numTexturesLoaded = tstore.size() - numTextures;

    MeshFile* meshFile = mstore.getMeshFileByID("multi");
    EXPECT_EQ(meshFile->allMeshes.size(), 3) << "Expected 3 allMeshes in multiple_objects.gltf";

    for (size_t i = 0; i < meshFile->allMeshes.size(); ++i) {
        MeshInfoIndex meshIndex = meshFile->allMeshes[i].meshIndex;
        MeshInfoMetadata* meshMetadata = mstore.getMeshMetadata(meshIndex);
        GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
    }
    // verify mesh names from the gltf file:
    EXPECT_EQ(meshFile->allMeshes[0].name, "Cube");
    EXPECT_EQ(meshFile->allMeshes[1].name, "Sphere");
    EXPECT_EQ(meshFile->allMeshes[2].name, "Cylinder");

    EXPECT_EQ(meshFile->byName("Cube").meshIndex, meshFile->allMeshes[0].meshIndex);
    EXPECT_EQ(meshFile->byName("Sphere").meshIndex, meshFile->allMeshes[1].meshIndex);
    EXPECT_EQ(meshFile->byName("Cylinder").meshIndex, meshFile->allMeshes[2].meshIndex);

    // we don't have additional primitives in this file, so all meshes should be main meshes:
    EXPECT_EQ(meshFile->mainMeshes.size(), 3) << "Expected 3 main meshes";
}

// test gltf files with multiple objects and LOD details. One object has 2 primitives.
TEST_F(GLTFParserTest, MultiMeshLOD) {
    MStore& mstore = engine->mstore;
    TextureStore& tstore = engine->textureStore;

    int numTextures = tstore.size();

    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    // we do not set GENERATE: test should fail if meshlet data is not found
    engine->mstore.loadMesh("test_multi_prim_lod.gltf", "multi", flags);
    EXPECT_EQ(mstore.getMeshFiles().size(), 1) << "Expected 1 mesh file loaded";

    MeshFile* meshFile = mstore.getMeshFileByID("multi");
    EXPECT_EQ(meshFile->allMeshes.size(), 30) << "Expected 30 allMeshes in test_multi_prim_lod.gltf";

    ASSERT_TRUE(mstore.checkMeshletDataAvailable(meshFile)) << "Meshlet data needs to be pre-calculated for this test";
    ASSERT_TRUE(meshFile->isLod()) << "Mesh file should be marked as LOD";

    // verify mesh names from the gltf file:
    EXPECT_EQ(meshFile->allMeshes[0].name, "Cylinder");
    EXPECT_EQ(meshFile->allMeshes[20].name, "Sphere");

    // we should have 2 main meshes, both with lod --> makes 30 meshes in total and 30 main meshes
    EXPECT_EQ(meshFile->mainMeshes.size(), 20) << "Expected 20 main meshes";
    EXPECT_EQ(meshFile->allMeshes.size(), 30) << "Expected 30 all meshes";

    // object creation:
    EXPECT_EQ(meshFile->lodInfos.size(), 2) << "Expected 2 LOD entries for the mesh file";
    MeshInfoIndex meshIndex = meshFile->byName("Sphere").meshIndex;
    GPUMeshInfo* meshInfo = mstore.getGPUMeshInfo(meshIndex);
    SceneObject* object = mstore.addObject(meshIndex, vec3(0.0f, 0.0f, 0.0f), flags, LOD_CATEGORY_GENERAL);
    EXPECT_EQ(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD), true) << "Object should have LOD flag set";
}

TEST_F(GLTFParserTest, SceneEditorLodSelectionCreatesObjectsWithCategory) {
    MStore& store = engine->mstore;
    MeshFlagsCollection loadFlags;
    loadFlags.setFlag(MeshFlags::MESH_TYPE_LOD);
    MeshFile* file = store.loadMesh("test_multi_prim_lod.gltf", "editor_lod", loadFlags);
    ASSERT_NE(file, nullptr);
    const auto selected = selectSceneEditorLodMeshes(*file, file->mainMeshes[1].meshIndex, LOD_CATEGORY_SIMPLE_STONE);
    ASSERT_TRUE(selected);
    ASSERT_EQ(selected->size(), 1u);
    EXPECT_EQ(selected->front(), file->lodInfos[0][0].meshIndex[0]);
    const auto all = selectSceneEditorLodMeshes(*file, std::nullopt, LOD_CATEGORY_SIMPLE_STONE);
    ASSERT_TRUE(all);
    EXPECT_EQ(all->size(), 2u);

    for (bool moving : { false, true }) {
        MeshFlagsCollection flags;
        flags.setFlag(MeshFlags::MESH_TYPE_LOD);
        if (moving) flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
        SceneObject* object = store.addObject(selected->front(), vec3(0.0f), flags, LOD_CATEGORY_SIMPLE_STONE);
        ASSERT_NE(object, nullptr);
        mat4 base(1.0f);
        store.prepareGPUModels(object, base);
        int count = 0;
        for (ModelIndex index = object->index; index.isValid();) {
            GPUModel* model = store.getGPUModel(object, index);
            EXPECT_EQ(model->material_lod_category, LOD_CATEGORY_SIMPLE_STONE);
            EXPECT_NE(model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
            index = model->next;
            ++count;
        }
        EXPECT_EQ(count, 2);
    }
    MeshFlagsCollection simpleFlags;
    SceneObject* simple = store.addObject(file->mainMeshes[1].meshIndex, vec3(0.0f), simpleFlags);
    ASSERT_NE(simple, nullptr);
    mat4 base(1.0f);
    store.prepareGPUModels(simple, base);
    EXPECT_EQ(store.getGPUModel(simple)->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
}

TEST_F(GLTFParserTest, LodEditorReplacesSingleMovingObject) {
    MStore& store = engine->mstore;
    auto& memory = engine->globalRendering.gpuMemory;
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    MeshFile* file = store.loadMesh("test_multi_prim_lod.gltf", "lod_editor", flags);
    ASSERT_NE(file, nullptr);
    ASSERT_EQ(file->lodInfos.size(), 2u);
    const MeshInfoIndex cylinder = file->lodInfos[0][0].meshIndex[0];
    const MeshInfoIndex sphere = file->lodInfos[1][0].meshIndex[0];
    const auto category = lodEditorCompatibleCategory(*file, cylinder);
    ASSERT_TRUE(category);
    SceneObject* object = replaceLodEditorObject(store, memory, *file, cylinder, *category, true);
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(store.getMovingSceneObjectCount(), 1u);
    EXPECT_EQ(store.getSceneObjectCount(), 0u);
    EXPECT_TRUE(object->flags.hasFlag(MeshFlags::RENDER_TYPE_MOVING));
    EXPECT_FALSE(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD));
    EXPECT_EQ(object->pos, vec3(0.0f));
    EXPECT_EQ(object->rot, vec3(0.0f));
    EXPECT_EQ(object->scale, vec3(1.0f));
    int primitives = 0;
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        GPUModelParam* param = store.getGPUModelParam(index);
        EXPECT_EQ(model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
        EXPECT_EQ(model->material_lod_category, *category);
        EXPECT_EQ(param->pos, vec3(0.0f));
        EXPECT_EQ(param->rot, vec3(0.0f));
        EXPECT_EQ(param->scale, vec3(1.0f));
        index = model->next;
        ++primitives;
    }
    EXPECT_EQ(primitives, 2);
    EXPECT_EQ(memory.getElementCount(BufferType::ModelsMoving), 2u);
    EXPECT_EQ(memory.getElementCount(BufferType::ModelsParam), 2u);
    store.validate();
    updateLodEditorSimulation(store, memory, *object, file->lodInfos[0], nullptr, vec3(0.0f), false);
    EXPECT_TRUE(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD));
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        EXPECT_NE(model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
        EXPECT_EQ(model->material_lod_category, *category);
        index = model->next;
    }
    updateLodEditorSimulation(store, memory, *object, file->lodInfos[0], &LOD_ENTRIES[*category], vec3(0.0f), true);
    EXPECT_FALSE(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD));
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        EXPECT_EQ(model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
        EXPECT_EQ(model->material_lod_category, *category);
        index = model->next;
    }

    object->pos = vec3(2.0f, 3.0f, 4.0f);
    object->rot = vec3(0.2f, 0.3f, 0.4f);
    object->scale = vec3(2.0f);
    updateLodEditorObjectTransform(store, memory, *object);
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        GPUModelParam* param = store.getGPUModelParam(index);
        EXPECT_EQ(param->pos, object->pos);
        EXPECT_EQ(param->rot, object->rot);
        EXPECT_EQ(param->scale, object->scale);
        index = model->next;
    }
    store.validate();

    const MeshInfoIndex previousMesh = store.getGPUModel(object)->meshNumber;
    EXPECT_EQ(replaceLodEditorObject(store, memory, *file, MeshInfoIndex::invalid(), *category, true), nullptr);
    EXPECT_EQ(store.getMovingSceneObjectCount(), 1u);
    EXPECT_EQ(store.getGPUModel(store.getMovingSceneObject(0))->meshNumber, previousMesh);
    object = replaceLodEditorObject(store, memory, *file, sphere, *category, false);
    ASSERT_NE(object, nullptr);
    EXPECT_EQ(store.getMovingSceneObjectCount(), 1u);
    EXPECT_EQ(store.getSceneObjectCount(), 0u);
    EXPECT_TRUE(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD));
    EXPECT_NE(store.getGPUModel(object)->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
    EXPECT_EQ(store.getGPUModel(object)->material_lod_category, *category);
    EXPECT_EQ(store.getGPUModel(object)->meshNumber, sphere);
    EXPECT_EQ(memory.getElementCount(BufferType::ModelsMoving), 1u);
    EXPECT_EQ(memory.getElementCount(BufferType::ModelsParam), 1u);
    EXPECT_EQ(object->pos, vec3(0.0f));
    EXPECT_EQ(object->rot, vec3(0.0f));
    EXPECT_EQ(object->scale, vec3(1.0f));
    EXPECT_EQ(store.getGPUModelParam(object->index)->scale, vec3(1.0f));
    store.validate();
}

TEST_F(GLTFParserTest, LodEditorUpdatesGpuCategoryForAllPrimitives) {
    MStore& store = engine->mstore;
    auto& memory = engine->globalRendering.gpuMemory;
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    MeshFile* file = store.loadMesh("test_multi_prim_lod.gltf", "lod_gpu_category", flags);
    ASSERT_NE(file, nullptr);
    ASSERT_FALSE(file->lodInfos.empty());
    const auto meshes = file->lodInfos[0];
    ASSERT_EQ(meshes.size(), 2u);
    SceneObject* object = replaceLodEditorObject(store, memory, *file, meshes[0].meshIndex[0], LOD_CATEGORY_GENERAL, true);
    ASSERT_NE(object, nullptr);
    auto result = updateLodEditorGpuCategory(store, memory, *object, meshes, LOD_CATEGORY_SIMPLE_STONE);
    EXPECT_TRUE(result.error.empty());
    EXPECT_TRUE(result.changed);
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        EXPECT_EQ(model->material_lod_category, LOD_CATEGORY_SIMPLE_STONE);
        EXPECT_EQ(model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
        index = model->next;
    }
    result = updateLodEditorGpuCategory(store, memory, *object, meshes, LOD_CATEGORY_SIMPLE_STONE);
    EXPECT_FALSE(result.changed);
    auto preview = updateLodEditorSimulation(store, memory, *object, meshes, nullptr, vec3(0.0f), false);
    EXPECT_TRUE(preview.error.empty());
    result = updateLodEditorGpuCategory(store, memory, *object, meshes, LOD_CATEGORY_SMALL_GRASS);
    EXPECT_TRUE(result.changed);
    EXPECT_TRUE(result.error.empty());
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        EXPECT_EQ(model->material_lod_category, LOD_CATEGORY_SMALL_GRASS);
        EXPECT_NE(model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD, 0u);
        index = model->next;
    }
    for (const auto invalid : { std::optional<int>{}, std::optional<int>{ -1 }, std::optional<int>{ LOD_ENTRIES_COUNT } }) {
        result = updateLodEditorGpuCategory(store, memory, *object, meshes, invalid);
        EXPECT_FALSE(result.error.empty());
        EXPECT_FALSE(result.changed);
    }
    auto incomplete = meshes;
    incomplete[1].meshIndex[9] = MeshInfoIndex::invalid();
    result = updateLodEditorGpuCategory(store, memory, *object, incomplete, LOD_CATEGORY_GENERAL);
    EXPECT_FALSE(result.error.empty());
    EXPECT_FALSE(result.changed);
    incomplete.pop_back();
    result = updateLodEditorGpuCategory(store, memory, *object, incomplete, LOD_CATEGORY_SMALL_GRASS);
    EXPECT_FALSE(result.error.empty());
    EXPECT_FALSE(result.changed);
    for (ModelIndex index = object->index; index.isValid();) {
        GPUModel* model = store.getGPUModel(object, index);
        EXPECT_EQ(model->material_lod_category, LOD_CATEGORY_SMALL_GRASS);
        index = model->next;
    }
}

TEST_F(GLTFParserTest, LodEditorSimulatesAssignedDefinitionForAllPrimitives) {
    MStore& store = engine->mstore;
    auto& memory = engine->globalRendering.gpuMemory;
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    MeshFile* file = store.loadMesh("test_multi_prim_lod.gltf", "lod_simulation", flags);
    ASSERT_NE(file, nullptr);
    ASSERT_FALSE(file->lodInfos.empty());
    const auto meshes = file->lodInfos[0];
    ASSERT_EQ(meshes.size(), 2u);
    const auto category = lodEditorCompatibleCategory(*file, meshes[0].meshIndex[0]);
    ASSERT_TRUE(category);
    SceneObject* object = replaceLodEditorObject(store, memory, *file, meshes[0].meshIndex[0], *category, true);
    ASSERT_NE(object, nullptr);
    for (size_t i = 0; i < meshes.size(); ++i) {
        GPUMeshInfo* root = store.getGPUMeshInfo(meshes[i].meshIndex[0]);
        root->boundingBox.min = vec3(-0.5f);
        root->boundingBox.max = vec3(0.5f);
        root->baseTransform = translate(mat4(1.0f), vec3(static_cast<float>(i) * 10.0f, 0.0f, 0.0f));
    }
    LodEntry definition = LOD_ENTRIES[*category];
    definition.minDistance = 0.0f;
    definition.maxDistance = 30.0f;
    definition.max_index_used = 2;
    const float unitCubeScale = 1.732f / glm::length(vec3(1.0f));
    definition.dist_map[0] = 0.0f;
    definition.dist_map[1] = 5.0f * unitCubeScale;
    definition.dist_map[2] = 10.0f * unitCubeScale;
    const auto checkModels = [&](int first, int second, bool gpu) {
        const int levels[] = { first, second };
        size_t primitive = 0;
        for (ModelIndex index = object->index; index.isValid();) {
            ASSERT_LT(primitive, meshes.size());
            GPUModel* model = store.getGPUModel(object, index);
            if (levels[primitive] >= 0) EXPECT_EQ(model->meshNumber, meshes[primitive].meshIndex[levels[primitive]]);
            EXPECT_EQ((model->flags & PBRShader::MODEL_RENDER_FLAG_DISABLE) != 0, levels[primitive] < 0);
            EXPECT_EQ((model->flags & PBRShader::MODEL_RENDER_FLAG_GPU_LOD) != 0, gpu);
            index = model->next;
            ++primitive;
        }
        EXPECT_EQ(primitive, meshes.size());
    };
    auto result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(0.0f), true);
    ASSERT_EQ(result.primitives.size(), 2u);
    EXPECT_TRUE(result.error.empty());
    ASSERT_TRUE(result.primitives[0].distance);
    ASSERT_TRUE(result.primitives[1].distance);
    ASSERT_TRUE(result.primitives[1].scaledDistance);
    EXPECT_FLOAT_EQ(*result.primitives[0].distance, 0.0f);
    EXPECT_FLOAT_EQ(*result.primitives[1].distance, 10.0f);
    EXPECT_FLOAT_EQ(*result.primitives[1].scaledDistance, 10.0f * unitCubeScale);
    EXPECT_EQ(result.primitives[0].level, 0);
    EXPECT_EQ(result.primitives[1].level, 2);
    checkModels(0, 2, false);
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(5.0f, 0.0f, 0.0f), true);
    EXPECT_EQ(result.primitives[0].level, 1);
    EXPECT_EQ(result.primitives[1].level, 1);
    checkModels(1, 1, false);
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(5.0f, 0.0f, 0.0f), true);
    EXPECT_FALSE(result.changed);
    definition.dist_map[1] = 6.0f;
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(5.0f, 0.0f, 0.0f), true);
    checkModels(0, 0, false);
    definition.dist_map[1] = 5.0f * unitCubeScale;
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(10.0f, 0.0f, 0.0f), true);
    checkModels(2, 0, false);
    definition.minDistance = 1.0f;
    definition.maxDistance = 8.0f;
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(5.0f, 0.0f, 0.0f), true);
    checkModels(1, 1, false);
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(0.0f), true);
    checkModels(-1, -1, false);
    definition.minDistance = 0.0f;
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(0.0f), true);
    EXPECT_EQ(result.primitives[0].level, 0);
    EXPECT_EQ(result.primitives[1].level, -1);
    checkModels(0, -1, false);
    definition.maxDistance = 30.0f;
    auto incomplete = meshes;
    incomplete[1].meshIndex[2] = MeshInfoIndex::invalid();
    result = updateLodEditorSimulation(store, memory, *object, incomplete, &definition, vec3(0.0f), true);
    EXPECT_TRUE(result.primitives[0].error.empty());
    EXPECT_FALSE(result.primitives[1].error.empty());
    checkModels(0, -1, false);
    result = updateLodEditorSimulation(store, memory, *object, meshes, nullptr, vec3(0.0f), true);
    EXPECT_FALSE(result.error.empty());
    checkModels(-1, -1, false);
    LodEntry invalid = definition;
    invalid.max_index_used = 10;
    result = updateLodEditorSimulation(store, memory, *object, meshes, &invalid, vec3(0.0f), true);
    EXPECT_FALSE(result.error.empty());
    checkModels(-1, -1, false);
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(0.0f), false);
    EXPECT_TRUE(result.error.empty());
    EXPECT_TRUE(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD));
    checkModels(0, 0, true);
    definition.dist_map[2] = 12.0f;
    object->pos = vec3(1.0f, 2.0f, 0.0f);
    object->rot = vec3(0.0f, 0.0f, glm::half_pi<float>());
    object->scale = vec3(2.0f);
    updateLodEditorObjectTransform(store, memory, *object);
    result = updateLodEditorSimulation(store, memory, *object, meshes, &definition, vec3(1.0f, 2.0f, 0.0f), true);
    EXPECT_FALSE(object->flags.hasFlag(MeshFlags::MESH_TYPE_LOD));
    ASSERT_TRUE(result.primitives[0].distance);
    ASSERT_TRUE(result.primitives[1].distance);
    EXPECT_NEAR(*result.primitives[0].distance, 0.0f, 0.001f);
    EXPECT_NEAR(*result.primitives[1].distance, 20.0f, 0.001f);
    ASSERT_TRUE(result.primitives[1].scaledDistance);
    EXPECT_NEAR(*result.primitives[1].scaledDistance, 10.0f * unitCubeScale, 0.001f);
    EXPECT_EQ(result.primitives[0].level, 0);
    EXPECT_EQ(result.primitives[1].level, 1);
    checkModels(0, 1, false);
    store.validate();

    MeshFile shortFile = *file;
    for (auto& primitive : shortFile.lodInfos[0]) {
        for (int level = 2; level < 10; ++level) primitive.meshIndex[level] = MeshInfoIndex::invalid();
    }
    EXPECT_FALSE(lodEditorCompatibleCategory(shortFile, meshes[0].meshIndex[0]));
    EXPECT_EQ(replaceLodEditorObject(store, memory, shortFile, meshes[0].meshIndex[0], LOD_CATEGORY_UNUSED, false), nullptr);
    EXPECT_EQ(store.getMovingSceneObjectCount(), 1u);
    object = replaceLodEditorObject(store, memory, shortFile, meshes[0].meshIndex[0], LOD_CATEGORY_UNUSED, true);
    ASSERT_NE(object, nullptr);
    definition.max_index_used = 1;
    result = updateLodEditorSimulation(store, memory, *object, shortFile.lodInfos[0], &definition, vec3(5.0f, 0.0f, 0.0f), true);
    EXPECT_EQ(result.primitives[0].level, 1);
    EXPECT_EQ(result.primitives[1].level, 1);
    EXPECT_TRUE(result.error.empty());
    checkModels(1, 1, false);

    GPUMeshInfo* firstRoot = store.getGPUMeshInfo(meshes[0].meshIndex[0]);
    GPUMeshInfo* secondRoot = store.getGPUMeshInfo(meshes[1].meshIndex[0]);
    firstRoot->baseTransform = mat4(1.0f);
    secondRoot->baseTransform = mat4(1.0f);
    firstRoot->boundingBox.min = vec3(-0.5f);
    firstRoot->boundingBox.max = vec3(0.5f);
    secondRoot->boundingBox.min = vec3(-1.0f);
    secondRoot->boundingBox.max = vec3(1.0f);
    definition.dist_map[1] = 7.5f;
    result = updateLodEditorSimulation(store, memory, *object, shortFile.lodInfos[0], &definition, vec3(10.0f, 0.0f, 0.0f), true);
    ASSERT_TRUE(result.primitives[0].scaledDistance);
    ASSERT_TRUE(result.primitives[1].scaledDistance);
    EXPECT_NEAR(*result.primitives[0].scaledDistance, 10.0f * unitCubeScale, 0.0001f);
    EXPECT_NEAR(*result.primitives[1].scaledDistance, 5.0f * unitCubeScale, 0.0001f);
    checkModels(1, 0, false);
    secondRoot->boundingBox.max = secondRoot->boundingBox.min;
    result = updateLodEditorSimulation(store, memory, *object, shortFile.lodInfos[0], &definition, vec3(10.0f, 0.0f, 0.0f), true);
    EXPECT_TRUE(result.primitives[1].distance);
    EXPECT_FALSE(result.primitives[1].scaledDistance);
    EXPECT_FALSE(result.primitives[1].error.empty());
    checkModels(1, -1, false);
    result = updateLodEditorSimulation(store, memory, *object, shortFile.lodInfos[0], &definition, vec3(10.0f, 0.0f, 0.0f), false);
    EXPECT_FALSE(result.primitives[1].error.empty());
    checkModels(0, 0, true);

    firstRoot->boundingBox.min = vec3(-1.0f, -2.0f, -3.0f);
    firstRoot->boundingBox.max = vec3(1.0f, 2.0f, 3.0f);
    firstRoot->baseTransform = translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)) * scale(mat4(1.0f), vec3(2.0f, 1.0f, 1.0f));
    object->pos = vec3(4.0f, 5.0f, 6.0f);
    object->rot = vec3(0.0f, 0.0f, glm::half_pi<float>());
    object->scale = vec3(1.0f, 2.0f, 1.0f);
    definition.dist_map[1] = 1.5f;
    result = updateLodEditorSimulation(store, memory, *object, shortFile.lodInfos[0], &definition, vec3(4.0f, 7.0f, 16.0f), true);
    ASSERT_TRUE(result.primitives[0].distance);
    ASSERT_TRUE(result.primitives[0].scaledDistance);
    EXPECT_NEAR(*result.primitives[0].distance, 10.0f, 0.0001f);
    EXPECT_NEAR(*result.primitives[0].scaledDistance, 10.0f * 1.732f / std::sqrt(116.0f), 0.0001f);
    EXPECT_EQ(result.primitives[0].level, 1);
    checkModels(1, -1, false);
}

// test LOD definitions and handling
TEST_F(GLTFParserTest, LOD_Global_Definitions) {
    MStore& mstore = engine->mstore;
    TextureStore& tstore = engine->textureStore;

    const LodEntry& lod = LOD_ENTRIES[0];
    EXPECT_EQ(lod.category, 0);
    int lodIndex = calculateLODIndex(lod.category, 0.0f);
    EXPECT_EQ(lodIndex, 0) << "LOD index for category 0 at distance 0.0 should be 0";
    int lodIndexFar = calculateLODIndex(lod.category, 10000.0f);
    EXPECT_EQ(lodIndexFar, -1) << "LOD index for category 0 at distance 10000.0 should be -1";
    // test lod index calculations: (see common_cpp_shader.h for details)
    EXPECT_EQ(9, calculateLODIndex(0, 150.0f));
    EXPECT_EQ(8, calculateLODIndex(0, 149.0f));
    EXPECT_EQ(0, calculateLODIndex(0, 0.4f));

    EXPECT_EQ(-1, calculateLODIndex(1, 72.0f));
    EXPECT_EQ(1, calculateLODIndex(2, 75.0f));
}

// test LOD Parsing
TEST_F(GLTFParserTest, LOD_Parsing) {
    MStore& mstore = engine->mstore;
    TextureStore& tstore = engine->textureStore;

    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    MeshFile* meshFile = engine->mstore.loadMesh("test_multi_prim_lod.gltf", "multi", flags);
    ASSERT_EQ(meshFile->mainMeshes.size(), 20);
    ASSERT_EQ(meshFile->allMeshes.size(), 30);
    // get first lod mesh (Cylinder) and check its LOD structure:
    MeshFileEntry& entry = meshFile->mainMeshes[0];
    GPUMeshInfo* meshInfo = const_cast<GPUMeshInfo*>(mstore.getGPUMeshInfo(entry.meshIndex));
    MeshInfoMetadata* metadata = mstore.getMeshMetadata(entry.meshIndex);
    ASSERT_NE(meshInfo, nullptr);
    ASSERT_NE(metadata, nullptr);
    for (auto& entry : meshFile->mainMeshes) {
        GPUMeshInfo* mi = const_cast<GPUMeshInfo*>(mstore.getGPUMeshInfo(entry.meshIndex));
        MeshInfoMetadata* md = mstore.getMeshMetadata(entry.meshIndex);
        LodMeshInfoMetadata* lodInfo = meshFile->getLodInfoByMeshIndex(entry.meshIndex);
        ASSERT_NE(lodInfo, nullptr);
        //ASSERT_NE(md->lodInfo, nullptr);
    }
    // make sure LODs were gathered:
    ASSERT_TRUE(meshFile->lodInfos.size() > 0) << "Mesh file should have LOD info";
    // we should have 10 LODs for all 3 primitives:
    LodMeshInfoMetadata* lodInfo = meshFile->getLodInfo(0, 0); // Tree trunk
    for (int i = 0; i < 10; ++i) {
        EXPECT_NE(lodInfo->meshIndex[i], MeshInfoIndex::invalid());
    }
    lodInfo = meshFile->getLodInfo(0, 1); // Tree foliage
    for (int i = 0; i < 10; ++i) {
        EXPECT_NE(lodInfo->meshIndex[i], MeshInfoIndex::invalid());
    }
    lodInfo = meshFile->getLodInfo(1, 0); // Sphere
    for (int i = 0; i < 10; ++i) {
        EXPECT_NE(lodInfo->meshIndex[i], MeshInfoIndex::invalid());
    }
}

// Test 2: Single mesh with LOD levels (10 LODs)
TEST_F(GLTF_OLD, SingleMesh_WithLODs) {
    // This test requires a GLTF file with 10 LOD levels
    // Expected file: "mesh_with_lods.gltf" in data_test/mesh/
    // TODO: Create test file with 10 LOD meshes named mesh_lod_0 through mesh_lod_9

    // Placeholder for now - will need actual GLTF file
    // engine->meshStore.loadMeshLod("mesh_with_lods.gltf", "TestLOD");

    Log("Test requires GLTF file: mesh_with_lods.gltf with 10 LOD levels\n");
    Log("File should contain allMeshes: mesh_lod_0, mesh_lod_1, ... mesh_lod_9\n");

    // Once file exists, uncomment:
    /*
    auto* coll = engine->meshStore.meshCollectionStore.getMeshCollectionByIndex(0);
    validateCollection(coll, "TestLOD");
    validateLODStructure(coll, 10);

    // Verify each LOD mesh
    for (int i = 0; i < 10; i++) {
        MeshInfo* lod = coll->getMeshInfo(i, 0);
        ASSERT_NE(lod, nullptr) << "LOD level " << i << " should exist";
        EXPECT_TRUE(lod->isLodMesh());
        EXPECT_EQ(lod->gltfMeshIndex, i);
    }
    */
}

// Test 3: Single mesh with multiple primitives (e.g., tree with trunk + foliage)
TEST_F(GLTF_OLD, SingleMesh_MultiplePrimitives) {
    // This test requires a GLTF file with one mesh containing multiple primitives
    // Expected file: "tree_primitives.gltf" with 1 mesh having 2 primitives
    // Primitive 0: trunk, Primitive 1: foliage

    Log("Test requires GLTF file: tree_primitives.gltf\n");
    Log("File should contain 1 mesh with 2 primitives (trunk and foliage)\n");

    // Once file exists, uncomment:
    /*
    engine->meshStore.loadMesh("tree_primitives.gltf", "TreePrimitives");

    auto* coll = engine->meshStore.meshCollectionStore.getMeshCollectionByIndex(0);
    validateCollection(coll, "TreePrimitives");

    // Should have 2 MeshInfo objects (one per primitive)
    EXPECT_EQ(coll->meshCount(), 2);

    // Get first primitive (trunk)
    MeshInfo* trunk = engine->meshStore.getMesh("TreePrimitives");
    validateMeshInfo(trunk, "TreePrimitives", 0);
    EXPECT_FALSE(trunk->isAdditionalPrimitive());

    // Get second primitive (foliage)
    MeshInfo* foliage = coll->getMeshInfoAt(1);
    validateMeshInfo(foliage, "TreePrimitives.0#1", 1);
    EXPECT_TRUE(foliage->isAdditionalPrimitive());

    // Verify primitive chaining
    validatePrimitiveChain(trunk, 2);
    */
}

// Test 4: Multiple meshes with LODs and multiple primitives (complex case)
TEST_F(GLTF_OLD, Complex_LODsAndPrimitives) {
    // This test requires a complex GLTF file:
    // - 10 LOD levels (mesh_lod_0 through mesh_lod_9)
    // - Each LOD mesh has 2 primitives (trunk + foliage)
    // Expected file: "tree_lod_primitives.gltf"

    Log("Test requires GLTF file: tree_lod_primitives.gltf\n");
    Log("File should contain 10 allMeshes (LODs), each with 2 primitives\n");

    // Once file exists, uncomment:
    /*
    engine->meshStore.loadMeshLod("tree_lod_primitives.gltf", "ComplexTree");

    auto* coll = engine->meshStore.meshCollectionStore.getMeshCollectionByIndex(0);
    validateCollection(coll, "ComplexTree");
    validateLODStructure(coll, 10);

    // Should have 20 MeshInfo objects (10 LODs × 2 primitives)
    EXPECT_EQ(coll->meshCount(), 20);

    // Verify structure for each LOD
    for (int lod = 0; lod < 10; lod++) {
        // Get trunk (first primitive)
        MeshInfo* trunk = coll->getMeshInfo(lod, 0);
        ASSERT_NE(trunk, nullptr) << "Trunk for LOD " << lod << " should exist";
        EXPECT_TRUE(trunk->isLodMesh());
        EXPECT_EQ(trunk->gltfMeshIndex, lod);
        EXPECT_FALSE(trunk->isAdditionalPrimitive());

        // Get foliage (second primitive)
        MeshInfo* foliage = coll->getMeshInfo(lod, 1);
        ASSERT_NE(foliage, nullptr) << "Foliage for LOD " << lod << " should exist";
        EXPECT_TRUE(foliage->isLodMesh());
        EXPECT_TRUE(foliage->isAdditionalPrimitive());

        // Verify primitive chaining for this LOD
        validatePrimitiveChain(trunk, 2);
    }
    */
}

// Test 5: Verify primitive map correctness
TEST_F(GLTF_OLD, PrimitiveMap_Validation) {
    // This validates the LodPrimitiveMap structure after parsing
    // Using generated mesh for now

    engine->meshStore.loadMeshCylinder("MapTest",
        MeshFlagsCollection(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER));

    auto* coll = engine->meshStore.meshCollectionStore.getMeshCollectionByIndex(0);
    ASSERT_NE(coll, nullptr);

    // For single mesh, map should show 1 major mesh, 0 primitives
    EXPECT_EQ(coll->primMap.getMajorMeshCount(), 0); // Not yet filled

    coll->fillPrimitiveMap();
    // After filling, check structure
    coll->logLodMeshes();
}

// Test 6: Boundary case - Empty GLTF file
TEST_F(GLTF_OLD, EmptyFile_GracefulFailure) {
    // Test error handling with empty or invalid GLTF
    Log("Test for empty/invalid GLTF file handling\n");

    // TODO: Test with intentionally broken GLTF files
    // Should fail gracefully without crashing
}

// Test 7: Multiple separate meshes (not LODs, just different objects)
TEST_F(GLTF_OLD, MultipleSeparateMeshes) {
    // This test requires a GLTF file with multiple independent meshes
    // Expected file: "multiple_objects.gltf" with 3 different meshes
    // e.g., cube, sphere, cylinder in one file

    Log("Test requires GLTF file: multiple_objects.gltf\n");
    Log("File should contain 3 separate allMeshes (not LODs or primitives)\n");

    // Once file exists, uncomment:
    /*
    engine->meshStore.loadMesh("multiple_objects.gltf", "MultipleObjects");

    auto* coll = engine->meshStore.meshCollectionStore.getMeshCollectionByIndex(0);
    validateCollection(coll, "MultipleObjects");

    // Should have 3 MeshInfo objects
    EXPECT_EQ(coll->meshCount(), 3);

    // Verify each mesh is independent (no LOD, no primitive chaining)
    for (int i = 0; i < 3; i++) {
        MeshInfo* mesh = coll->getMeshInfoAt(i);
        ASSERT_NE(mesh, nullptr);
        EXPECT_EQ(mesh->gltfMeshIndex, i);
        EXPECT_FALSE(mesh->isLodMesh());
        EXPECT_EQ(mesh->gltfNextPrimitiveIndex, -1);
    }
    */
}
