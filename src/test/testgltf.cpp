
#include "mainheader.h"
#include "test.h"
#include "TextureAnalyzer.h"
#include "../app/LODEditorObjectSelection.h"
#include "../app/IncomingIntersection.h"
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

TEST_F(GLTFParserTest, IncomingHitUsesMeshTransformAndNearestEntry) {
    MStore& store = engine->mstore;
    MeshFile* file = store.loadMesh("cube_single.gltf", "IncomingHitTest");
    ASSERT_NE(file, nullptr);
    ASSERT_FALSE(file->mainMeshes.empty());
    const MeshInfoIndex meshIndex = file->mainMeshes[0].meshIndex;
    GPUMeshInfo* mesh = store.getGPUMeshInfo(meshIndex);
    mesh->boundingBox.min = vec3(-0.5f);
    mesh->boundingBox.max = vec3(0.5f);
    mesh->baseTransform = translate(mat4(1.0f), vec3(4.0f, 0.0f, 0.0f));
    store.getMeshMetadata(meshIndex)->boundingBoxAlreadySet = true;

    MeshFlagsCollection flags(MeshFlags::RENDER_TYPE_MOVING);
    SceneObject* farther = store.addObject(meshIndex, vec3(1.0f, 0.0f, 0.0f), flags);
    SceneObject* nearer = store.addObject(meshIndex, vec3(6.0f, 0.0f, 0.0f), flags);
    SceneObject* missed = store.addObject(meshIndex, vec3(0.0f, 8.0f, 0.0f), flags);
    ASSERT_NE(farther, nullptr);
    ASSERT_NE(nearer, nullptr);
    ASSERT_NE(missed, nullptr);
    nearer->rot = vec3(0.0f, 0.0f, glm::pi<float>());
    const vec3 start(0.0f);
    const vec3 end(20.0f, 0.0f, 0.0f);
    const auto hit = incomingObjectHit(store, *nearer, start, end);
    ASSERT_TRUE(hit);
    EXPECT_NEAR(*hit, 1.5f / 20.0f, 1e-5f);
    EXPECT_FALSE(incomingObjectHit(store, *missed, start, end));
    std::vector<SceneObject*> objects{ farther, missed, nearer };
    EXPECT_EQ(incomingNearestHit(store, objects, start, end), nearer);
    nearer->pos = vec3(10.0f, 0.0f, 0.0f);
    nearer->scale = vec3(2.0f, 0.5f, 1.0f);
    const auto scaledHit = incomingObjectHit(store, *nearer, start, end);
    ASSERT_TRUE(scaledHit);
    EXPECT_NEAR(*scaledHit, 1.0f / 20.0f, 1e-5f);
    nearer->flags.setFlag(MeshFlags::RENDER_DISABLE);
    EXPECT_EQ(incomingNearestHit(store, objects, start, end), farther);

    missed->rot = vec3(0.0f, 0.0f, glm::quarter_pi<float>());
    const float offset = 4.0f / std::sqrt(2.0f);
    missed->pos = vec3(-offset, -offset, 0.0f);
    EXPECT_FALSE(incomingObjectHit(store, *missed, vec3(0.6f, 0.6f, -2.0f), vec3(0.6f, 0.6f, 2.0f)));
    EXPECT_TRUE(incomingObjectHit(store, *missed, vec3(0.0f, 0.0f, -2.0f), vec3(0.0f, 0.0f, 2.0f)));
}

TEST_F(GLTFParserTest, IncomingHitChecksEveryPrimitive) {
    MStore& store = engine->mstore;
    MeshFile* file = store.loadMesh("tree_primitives.gltf", "IncomingPrimitiveTest");
    ASSERT_NE(file, nullptr);
    ASSERT_EQ(file->allMeshes.size(), 2u);
    for (size_t i = 0; i < file->allMeshes.size(); ++i) {
        const MeshInfoIndex index = file->allMeshes[i].meshIndex;
        GPUMeshInfo* mesh = store.getGPUMeshInfo(index);
        mesh->boundingBox.min = vec3(-0.5f);
        mesh->boundingBox.max = vec3(0.5f);
        mesh->baseTransform = translate(mat4(1.0f), i == 0 ? vec3(0.0f, 10.0f, 0.0f) : vec3(8.0f, 0.0f, 0.0f));
        store.getMeshMetadata(index)->boundingBoxAlreadySet = true;
    }
    MeshFlagsCollection flags(MeshFlags::RENDER_TYPE_MOVING);
    SceneObject* object = store.addObject(file->mainMeshes[0].meshIndex, vec3(0.0f), flags);
    ASSERT_NE(object, nullptr);
    ASSERT_TRUE(store.getGPUModel(object)->next.isValid());
    const auto hit = incomingObjectHit(store, *object, vec3(0.0f), vec3(20.0f, 0.0f, 0.0f));
    ASSERT_TRUE(hit);
    EXPECT_NEAR(*hit, 7.5f / 20.0f, 1e-5f);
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
