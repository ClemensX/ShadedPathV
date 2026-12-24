
#include "mainheader.h"
#include "test.h"
#include "../app/IncomingIntersection.h"
#include "miniaudio/miniaudio.h"
//#include <gtest/gtest.h>


using namespace std;
using namespace glm;

// run single test manually in console, to see output:
// .\out\build\x64-debug\src\test\my_test.exe --gtest_filter=Environment.FLOAT_PRECISION

// we need to change working directory for all non-trivial engine tests.
// Especially for tests that check log files.
// each test runs in a sub folder with it's name, e.g. build\src\test\Debug\Logs"
// Implementation of WorkingDirectoryTest
void WorkingDirectoryTest::SetUp() {
    const ::testing::TestInfo* test_info = ::testing::UnitTest::GetInstance()->current_test_info();
    std::string test_name = test_info->name();
    original_path = std::filesystem::current_path();
    test_directory = test_name;
    if (!std::filesystem::exists(test_directory)) {
        std::filesystem::create_directories(test_directory);
    }
    std::filesystem::current_path(test_directory);
}

void WorkingDirectoryTest::TearDown() {
    std::filesystem::current_path(original_path);
}

class UtilTest : public WorkingDirectoryTest {};
class EngineTest : public WorkingDirectoryTest {};
class EngineImageConsumer : public WorkingDirectoryTest {};
class MeshletTest : public WorkingDirectoryTest {};
class MeshStoreTestDynamic : public WorkingDirectoryTest {};

extern ma_engine sound_engine;

TEST_F(EngineTest, NonSpatialEffectsIgnoreListenerAndPreserveDefaults) {
    ma_engine_config config = ma_engine_config_init();
    config.noDevice = MA_TRUE;
    config.channels = 2;
    config.sampleRate = 48000;
    ASSERT_EQ(ma_engine_init(&config, &sound_engine), MA_SUCCESS);

    std::vector<float> samples(48000, 0.1f);
    ma_audio_buffer source;
    ma_audio_buffer_config sourceConfig = ma_audio_buffer_config_init(ma_format_f32, 1, samples.size(), samples.data(), nullptr);
    ASSERT_EQ(ma_audio_buffer_init(&sourceConfig, &source), MA_SUCCESS);
    {
        ShadedPathEngine engine;
        minimalEngineInitialization(&engine, 50, "test_samples");
        ma_sound* effect = new ma_sound;
        ASSERT_EQ(ma_sound_init_from_data_source(&sound_engine, &source, 0, nullptr, effect), MA_SUCCESS);
        engine.sound.sounds["effect"].masound = effect;
        engine.sound.enabled = true;
        engine.sound.playSound("effect", EFFECT, 1.0f, 0, SoundSpatialization::NonSpatial);
        ASSERT_FALSE(ma_sound_is_spatialization_enabled(effect));
        EXPECT_FLOAT_EQ(ma_sound_get_volume(effect), 1.0f);

        std::vector<float> first(256);
        std::vector<float> second(256);
        ma_engine_listener_set_position(&sound_engine, 0, 100.0f, 20.0f, -300.0f);
        ma_engine_listener_set_direction(&sound_engine, 0, 1.0f, 0.0f, 0.0f);
        ASSERT_EQ(ma_engine_read_pcm_frames(&sound_engine, first.data(), 128, nullptr), MA_SUCCESS);
        ma_engine_listener_set_position(&sound_engine, 0, -200.0f, 0.0f, 100.0f);
        ma_engine_listener_set_direction(&sound_engine, 0, 0.0f, 0.0f, 1.0f);
        ASSERT_EQ(ma_engine_read_pcm_frames(&sound_engine, second.data(), 128, nullptr), MA_SUCCESS);
        EXPECT_GT(first.back(), 0.0f);
        for (size_t i = 2; i < first.size(); ++i) EXPECT_NEAR(first[i], second[i], 1e-6f);
        EXPECT_NEAR(second[254], second[255], 1e-6f);

        engine.sound.playSound("effect", EFFECT);
        EXPECT_TRUE(ma_sound_is_spatialization_enabled(effect));
        engine.sound.playSound("effect", EFFECT, 1.0f, 0, SoundSpatialization::NonSpatial);
        EXPECT_FALSE(ma_sound_is_spatialization_enabled(effect));
        engine.sound.playSound("effect", MUSIC);
        EXPECT_FALSE(ma_sound_is_spatialization_enabled(effect));
    }
    ma_audio_buffer_uninit(&source);
}

TEST(IncomingIntersection, SegmentBoundsAndEntry) {
    BoundingBox box;
    box.min = vec3(-1.0f);
    box.max = vec3(1.0f);
    auto entry = incomingSegmentBoxEntry(vec3(-2.0f, 0.0f, 0.0f), vec3(2.0f, 0.0f, 0.0f), box);
    ASSERT_TRUE(entry);
    EXPECT_FLOAT_EQ(*entry, 0.25f);
    entry = incomingSegmentBoxEntry(vec3(0.0f), vec3(2.0f, 0.0f, 0.0f), box);
    ASSERT_TRUE(entry);
    EXPECT_FLOAT_EQ(*entry, 0.0f);
    EXPECT_FALSE(incomingSegmentBoxEntry(vec3(-2.0f, 2.0f, 0.0f), vec3(2.0f, 2.0f, 0.0f), box));
    EXPECT_FALSE(incomingSegmentBoxEntry(vec3(-3.0f, 0.0f, 0.0f), vec3(-2.0f, 0.0f, 0.0f), box));
}

TEST(CameraPositioner, SceneObjectFollowsCameraOrientation) {
    const vec3 cameraPos(2.0f, 3.0f, 4.0f);
    CameraPositioner_FirstPerson firstPerson;
    firstPerson.init(nullptr, cameraPos, cameraPos + vec3(1.0f, 0.4f, -1.0f), vec3(0.0f, 1.0f, 0.0f));

    CameraPositioner_HMD hmd;
    hmd.setPosition(cameraPos);
    const quat hmdOrientation = quat(vec3(0.3f, -0.5f, 0.2f));
    hmd.update(0, vec3(0.0f), hmdOrientation, mat4(1.0f), mat4(1.0f), mat4(1.0f));

    CameraPositionerInterface* positioners[] = { &firstPerson, &hmd };
    const quat cameraRotations[] = { conjugate(firstPerson.getOrientation()), hmdOrientation };
    const vec3 deltaPos(0.2f, -0.3f, 0.7f);
    const vec3 deltas[] = { vec3(0.0f), vec3(0.4f, -0.3f, 0.2f) };
    for (int i = 0; i < 2; ++i) {
        for (const vec3& delta : deltas) {
            SceneObject object{};
            vec3 finalPosition;
            Movement movement;
            positioners[i]->moveObjectToCameraSpace(&object, deltaPos, delta, &finalPosition, &movement);

            const vec3 expectedPos = cameraPos + cameraRotations[i] * vec3(deltaPos.x, deltaPos.y, -deltaPos.z);
            const mat3 expectedRotation = mat3_cast(cameraRotations[i] * quat(delta));
            const mat3 actualRotation = mat3_cast(quat(object.rot));
            for (int axis = 0; axis < 3; ++axis) {
                EXPECT_NEAR(object.pos[axis], expectedPos[axis], 1e-5f);
                EXPECT_NEAR(finalPosition[axis], expectedPos[axis], 1e-5f);
                for (int row = 0; row < 3; ++row) {
                    EXPECT_NEAR(actualRotation[axis][row], expectedRotation[axis][row], 1e-5f);
                }
            }
        }
    }
}

TEST(MeshletBounds, VisibleTriangleAtLeftFrustumPlane) {
    BoundingBox objectBounds;
    objectBounds.min = glm::vec3(-1.0f);
    objectBounds.max = glm::vec3(1.0f);

    const glm::vec3 triangle[] = {
        { -0.001f, 0.0f, 0.5f },
        { -0.0015f, 0.1f, 0.5f },
        { -0.05f, 0.0f, 0.4f }
    };
    BoundingBox meshletBounds;
    meshletBounds.min = glm::vec3(-0.05f, 0.0f, 0.4f);
    meshletBounds.max = glm::vec3(-0.001f, 0.1f, 0.5f);

    const uint64_t packed = Util::packBoundingBox48(meshletBounds, objectBounds);
    BoundingBox decoded;
    Util::unpackBoundingBox48(packed, decoded, objectBounds);

    glm::mat4 mvp(1.0f);
    mvp[3][0] = -0.998f;
    const glm::vec4 visibleVertex = mvp * glm::vec4(triangle[0], 1.0f);
    ASSERT_GE(visibleVertex.x, -visibleVertex.w);
    ASSERT_LE(visibleVertex.x, visibleVertex.w);
    ASSERT_LE(std::abs(visibleVertex.y), visibleVertex.w);
    ASSERT_GE(visibleVertex.z, 0.0f);
    ASSERT_LE(visibleVertex.z, visibleVertex.w);

    EXPECT_GE(decoded.max.x, triangle[0].x) << "Packed meshlet bounds exclude a visible vertex";
    // With this translation, max.x is the corner closest to the left clip plane.
    const glm::vec4 closestCorner = mvp * glm::vec4(decoded.max.x, decoded.max.y, decoded.max.z, 1.0f);
    EXPECT_GE(closestCorner.x, -closestCorner.w) << "The mesh shader rejects the entire visible meshlet";
}

TEST(MeshletBounds, PackedBoundsEncloseMinMaxAndFlatAxes) {
    const glm::vec3 sceneMin(-1.0f, 4.0f, -2.0f);
    const glm::vec3 sceneMax(1.0f, 4.0f, 2.0f);
    const glm::vec3 min(-0.997f, 4.0f, -0.001f);
    const glm::vec3 max(-0.001f, 4.0f, 1.997f);
    const uint64_t packed = Util::packBoundingBox48(min, max, sceneMin, sceneMax);
    glm::vec3 decodedMin, decodedMax;
    Util::unpackBoundingBox48(packed, sceneMin, sceneMax, decodedMin, decodedMax);

    for (int axis = 0; axis < 3; ++axis) {
        EXPECT_LE(decodedMin[axis], min[axis]) << "axis " << axis;
        EXPECT_GE(decodedMax[axis], max[axis]) << "axis " << axis;
    }
    EXPECT_EQ(decodedMin.y, 4.0f);
    EXPECT_EQ(decodedMax.y, 4.0f);
}

TEST(MeshletBounds, DecodingPreservesEndpointsAndLargeRanges) {
    const glm::vec3 sceneMin(-1.0e20f, -3.0e38f, 0.0f);
    const glm::vec3 sceneMax(1.0f, 3.0e38f, 0.0f);
    const glm::vec3 min(-1.0e20f, -1.0e38f, 0.0f);
    const glm::vec3 max(1.0f, 1.0e38f, 0.0f);
    const uint64_t packed = Util::packBoundingBox48(min, max, sceneMin, sceneMax);
    glm::vec3 decodedMin, decodedMax;
    Util::unpackBoundingBox48(packed, sceneMin, sceneMax, decodedMin, decodedMax);

    for (int axis = 0; axis < 3; ++axis) {
        EXPECT_TRUE(std::isfinite(decodedMin[axis]));
        EXPECT_TRUE(std::isfinite(decodedMax[axis]));
        EXPECT_LE(decodedMin[axis], min[axis]) << "axis " << axis;
        EXPECT_GE(decodedMax[axis], max[axis]) << "axis " << axis;
    }
}

// Shared helper function - REMOVED 'static' keyword
void minimalEngineInitialization(ShadedPathEngine* engine, int maxMeshes, std::string assetFolderName) {
    engine->files.findAssetFolder(assetFolderName);
    engine->setMaxTextures(50);
    engine->setMaxCollections(15);
    engine->overrideCPUCores(4);
    if (maxMeshes > 0) {
        engine->setMaxMeshes(maxMeshes);
    }
    engine->initGlobal();
    engine->shaders.addShader(engine->shaders.simpleShader);
    engine->shaders.addShader(engine->shaders.pbrShader);
    engine->shaders.initActiveShaders();
    engine->textureStore.generateBRDFLUT();
}

TEST(Environment, GLM) {
    glm::mat4 m1;
    glm::vec4 vec;
    auto test = m1 * vec;

    // m1 is not initialized - we expect arbitrary values:
    EXPECT_NE(m1[0].x, 1.0f);

    // initialize with Identity:
    glm::mat4 m2(1.0f);
    EXPECT_EQ(m2[0].x, 1.0f);

    // mutltiply vec with Identity and check for equality
    glm::vec4 v2(1.0f);
    auto vm = m2 * v2;
    EXPECT_EQ(v2.x, 1.0f);
    EXPECT_EQ(vm.x, 1.0f);

    // check matrix equality (don't do this for a matrix with arbitrary float values
    EXPECT_EQ(glm::mat4(1.f), m2);
    EXPECT_TRUE(true);
}

TEST(Environment, FLOAT_PRECISION) {
    std::cout << "Minimum value for int: " << std::numeric_limits<int>::min() << '\n';
    std::cout << "sizeof float: " << sizeof(float) << '\n';
    std::cout << "Minimum value for float: " << std::numeric_limits<float>::min() << '\n';
    std::cout << "sizeof double: " << sizeof(double) << '\n';
    std::cout << "Minimum value for double: " << std::numeric_limits<double>::min() << '\n';
    double d = 1.0;
    glm::mat4 m((float)d);
    std::cout << "sizeof matrix single element: " << sizeof(m[0].x) << '\n';

    // Vulkan is single precision, make sure of it:
    EXPECT_EQ(4, sizeof(float));
    EXPECT_EQ(8, sizeof(double));
    EXPECT_EQ(4, sizeof(m[0].x));

    // we need to make sure of some size assumptions in the engine:
    std::cout << "sizeof int: " << sizeof(int) << '\n';
    std::cout << "sizeof int32_t: " << sizeof(int32_t) << '\n';
    std::cout << "sizeof int64_t: " << sizeof(int64_t) << '\n';
    EXPECT_EQ(4, sizeof(int));
    EXPECT_EQ(4, sizeof(int32_t));
    EXPECT_EQ(8, sizeof(int64_t));

}

TEST(Environment, GLFW) {
    EXPECT_EQ(GLFW_TRUE, glfwInit());
    glfwTerminate();
}

TEST(Environment, Vulkan) {
    uint32_t extensionCount = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);

    std::cout << extensionCount << " Vulkan extensions supported\n";
    // very rough validation: more than 10 extensions expected
    EXPECT_GT((int)extensionCount, 10);
}

TEST_F(UtilTest, Logs) {
    // should log into /ShadedPathTest/spe_run.log
    LogFile("Hi, Shaded Path Engine\n");

    // log to debug console and append to spe_run.log (depending on LOGFILE defined or not):
    Log("Hi, Shaded Path Engine!\n");
}

TEST_F(EngineTest, Initialization) {
    {
        ShadedPathEngine engine;
        //engine.setFrameCountLimit(10);
        //engine.setBackBufferResolution(ShadedPathEngine::Resolution::Small);
        //engine.setFramesInFlight(2);
        engine.setSingleThreadMode(true);

        // engine initialization
        engine.initGlobal();
        engine.createImage("debugName");
        //engine.init("Test");
    }
    Log("Test end. (Should appear after destructor log)\n");
    LogfileScanner log;
    EXPECT_GT(log.searchForLine("Engine destructor"), -1);
    EXPECT_GT(log.searchForLine("Test end."), -1);
    //Log(" found in logfile: " << log.searchForLine("Engine destructor") << endl);
    EXPECT_TRUE(log.assertLineBefore("Engine destructor", "Test end."));
}

TEST_F(EngineTest, DirectImageManipulation) {
    {
        ShadedPathEngine engine;
        //engine.setFrameCountLimit(10);
        //engine.setBackBufferResolution(ShadedPathEngine::Resolution::Small);
        //engine.setFramesInFlight(2);
        engine.setSingleThreadMode(true);

        // engine initialization
        engine.initGlobal();
        auto gpui = engine.createImage("Test Image");
        DirectImage di(&engine);
        GPUImage directImage;
        engine.globalRendering.createDumpImage(directImage);
        di.openForCPUWriteAccess(gpui, &directImage);
        engine.util.writeRawImageTestData(directImage, 0);
        di.closeCPUWriteAccess(gpui, &directImage);
        di.dumpToFile(gpui);

        di.openForCPUWriteAccess(gpui, &directImage);
        engine.util.writeRawImageTestData(directImage, 1);
        di.closeCPUWriteAccess(gpui, &directImage);
        di.dumpToFile(gpui);

        engine.globalRendering.destroyImage(&directImage);
    }
    Log("Test end. (Should appear after destructor log)\n");
    LogfileScanner log;
    EXPECT_GT(log.searchForLine("Engine destructor"), -1);
    EXPECT_GT(log.searchForLine("Test end."), -1);
    //Log(" found in logfile: " << log.searchForLine("Engine destructor") << endl);
    EXPECT_TRUE(log.assertLineBefore("Engine destructor", "Test end."));
}

TEST_F(EngineTest, Headless) {
    {
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        engine->initGlobal();
        class TestApp : public ShadedPathApplication
        {
        public:
            void prepareFrame(FrameResources* fi) override {
                Log("prepareFrame " << fi->frameNum << endl);
                if (fi->frameNum >= 10) {
                    shouldStopEngine = true;
                }
                lastFrameNum = fi->frameNum;
            };
            void drawFrame(FrameResources* fi, int topic, DrawResult* drawResult) override {
                Log("drawFrame " << fi->frameNum << endl);
                directImage.rendered = false;
                engine->util.writeRawImageTestData(directImage, 0);
                directImage.rendered = true;
                fi->renderedImage = &directImage;
            };
            void run(ContinuationInfo* cont) override {
                Log("TestApp started\n");
                Log(" run thread: ");
                engine->log_current_thread();
                di.setEngine(engine);
                gpui = engine->createImage("Test Image");
                engine->globalRendering.createDumpImage(directImage);
                di.openForCPUWriteAccess(gpui, &directImage);
                engine->shaders.initActiveShaders();

                engine->eventLoop();

                // cleanup
                di.closeCPUWriteAccess(gpui, &directImage);
                engine->globalRendering.destroyImage(&directImage);

            };
            bool shouldClose() override {
                return shouldStopEngine;
            }
            long lastFrameNum = 0;
        private:
            bool shouldStopEngine = false;
            DirectImage di;
            GPUImage* gpui = nullptr;
            GPUImage directImage;

        //    void drawFrame(ThreadResources& tr) override {
        //        engine->shaders.submitFrame(tr);
        //    };
        //    void handleInput(InputState& inputState) override {
        //    };
        };
        TestApp testApp;
        //ShaderState shaderState;
        //engine->files.findAssetFolder("data");
        //engine->setFrameCountLimit(10);
        //engine->setBackBufferResolution(ShadedPathEngine::Resolution::Small);
        //engine->setFramesInFlight(2);
        //engine->setThreadModeSingle();
        engine->registerApp((ShadedPathApplication*)&testApp);
        engine->app->run();
        //engine->init("Test");
        //engine->textureStore.generateBRDFLUT();
        //engine->shaders.addShader(engine->shaders.simpleShader);
        //engine->shaders.initActiveShaders();

        //engine->prepareDrawing();
        //engine->drawFrame();
        EXPECT_TRUE(engine->app);
        EXPECT_EQ(10, testApp.lastFrameNum);
    }
    Log("Test end. (Should appear after destructor log)\n");
}

TEST_F(EngineTest, DumpTexture) {
    {
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        class TestApp : ShadedPathApplication
        {
        public:
            void prepareFrame(FrameResources* fi) override {
                Log("prepareFrame " << fi->frameNum << endl);
                if (fi->frameNum >= 10) {
                    shouldStopEngine = true;
                }
                lastFrameNum = fi->frameNum;
            };
            void drawFrame(FrameResources* fi, int topic, DrawResult* drawResult) override {
                Log("drawFrame " << fi->frameNum << endl);
                directImage.rendered = false;
                engine->util.writeRawImageTestData(directImage, 0);
                directImage.rendered = true;
                fi->renderedImage = &directImage;
            };
            void run(ContinuationInfo* cont) override {
                Log("TestApp started\n");
                Log(" run thread: ");
                engine->log_current_thread();
                di.setEngine(engine);
                gpui = engine->createImage("Test Image");
                engine->globalRendering.createDumpImage(directImage);
                di.openForCPUWriteAccess(gpui, &directImage);

                // init app
                engine->shaders.addShader(engine->shaders.simpleShader);
                engine->shaders.initActiveShaders();
                engine->textureStore.generateBRDFLUT();
                engine->textureStore.loadTexture("height.ktx2", "heightmap", TextureType::TEXTURE_TYPE_HEIGHT, TextureFlags::KEEP_DATA_BUFFER);
                unsigned int texIndexHeightmap = engine->textureStore.getTexture("heightmap")->index;

                engine->eventLoop();

                // cleanup
                di.closeCPUWriteAccess(gpui, &directImage);
                engine->globalRendering.destroyImage(&directImage);

            };
            void handleInput(InputState& inputState) override {
            };
            bool shouldClose() override {
                return shouldStopEngine;
            }
            long lastFrameNum = 0;
        private:
            bool shouldStopEngine = false;
            DirectImage di;
            GPUImage* gpui = nullptr;
            GPUImage directImage;
        };
        TestApp testApp;
        ShaderState shaderState;
        // engine initialization
        engine->files.findAssetFolder("data");
        //engine->setFrameCountLimit(10);
        engine->overrideCPUCores(4);
        //engine->setSingleThreadMode(true);
        engine->registerApp((ShadedPathApplication*)&testApp);
        engine->initGlobal();
        engine->app->run();
    }
    Log("Test end. (Should appear after destructor log)\n");
}

TEST_F(EngineTest, Alignment) {
    {
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        engine->setBackBufferResolution(ShadedPathEngine::Resolution::Small);
        //engine->enablePresentation(800, (int)(800 / 1.77f), "Vulkan Simple App");
        engine->setSingleThreadMode(true);
        // engine initialization
        engine->initGlobal();

        // test alignment method:
        EXPECT_EQ(64, engine ->globalRendering.calcConstantBufferSize(1));
        EXPECT_EQ(64, engine ->globalRendering.calcConstantBufferSize(2));
        EXPECT_EQ(256, engine->globalRendering.calcConstantBufferSize(255));
        EXPECT_EQ(256, engine->globalRendering.calcConstantBufferSize(256));
        EXPECT_EQ(320, engine->globalRendering.calcConstantBufferSize(257));
        // 120*64 == 7680
        EXPECT_EQ(7424, engine->globalRendering.calcConstantBufferSize(7423));
        EXPECT_EQ(7680, engine->globalRendering.calcConstantBufferSize(7679));
        EXPECT_EQ(7680, engine->globalRendering.calcConstantBufferSize(7680));
        EXPECT_EQ(7744, engine->globalRendering.calcConstantBufferSize(7681));
        EXPECT_EQ(7808, engine->globalRendering.calcConstantBufferSize(7781));
        EXPECT_EQ(7936, engine->globalRendering.calcConstantBufferSize(7881));
    }
    Log("Test end. (Should appear after destructor log)\n");
}

TEST(Timer, Average) {
    ThemedTimer::getInstance()->create("AVG", 10);
    auto td = ThemedTimer::getInstance()->test_add("AVG", 3);
    EXPECT_EQ(1, td->calls);
    EXPECT_EQ(3, td->averageTimeBetweenMicroS);
    ThemedTimer::getInstance()->test_add("AVG", 5);
    EXPECT_EQ(4, td->averageTimeBetweenMicroS);
    ThemedTimer::getInstance()->test_add("AVG", 7);
    EXPECT_EQ(5, td->averageTimeBetweenMicroS);
}

TEST(Timer, FPS) {
    ThemedTimer::getInstance()->create("FPS", 10);
    auto td = ThemedTimer::getInstance()->test_add("FPS");
    // first call does not count for FPS:
    EXPECT_EQ(0, td->calls);
    EXPECT_EQ(0, td->averageTimeBetweenMicroS);
    // sleep half a second
    this_thread::sleep_for(chrono::milliseconds(500));
    ThemedTimer::getInstance()->test_add("FPS");
    double fps = ThemedTimer::getInstance()->getFPS("FPS");
    // 2 time points .5s apart should be around 2 fps
    EXPECT_NEAR(2.0f, fps, 0.1f);

    this_thread::sleep_for(chrono::milliseconds(1500));
    ThemedTimer::getInstance()->test_add("FPS");
    fps = ThemedTimer::getInstance()->getFPS("FPS");
    // 3rd time point again 500ms apart
    EXPECT_NEAR(1.0f, fps, 0.1f);

    this_thread::sleep_for(chrono::milliseconds(100));
    ThemedTimer::getInstance()->test_add("FPS");
    this_thread::sleep_for(chrono::milliseconds(100));
    ThemedTimer::getInstance()->test_add("FPS");
    fps = ThemedTimer::getInstance()->getFPS("FPS");
    EXPECT_NEAR(1.82f, fps, 0.1f);
}

TEST(Spatial, Heightmap) {
    int heightmap_points_side = 1024 + 1;
    int heightmap_segments_side = heightmap_points_side - 1;
    // create heigthmap with heightmap_points_side points on each side:
    ASSERT_NO_THROW(Spatial2D heightmap(heightmap_points_side));
    ASSERT_THROW(Spatial2D heightmap(heightmap_segments_side), std::out_of_range);
    ASSERT_THROW(Spatial2D heightmap(heightmap_points_side-4), std::out_of_range);
    Spatial2D heightmap0(heightmap_points_side);
    EXPECT_EQ(heightmap_points_side * heightmap_points_side, heightmap0.size());
    // set height of three points at center
    int half = heightmap_segments_side / 2;
    heightmap0.setHeight(half, half, 0.0f);
    heightmap0.setHeight(half - 1, half, 0.2f);
    heightmap0.setHeight(half, half - 1, 0.3f);
    EXPECT_FALSE(heightmap0.isAllPointsSet());
    vector<LineDef> lines;
    heightmap0.getLines(lines);
    ASSERT_EQ(2, lines.size());

    Spatial2D heightmap(heightmap_points_side);
    int lastPos = heightmap_segments_side;
    // down left and right corner
    heightmap.setHeight(0, 0, 0.0f);
    heightmap.setHeight(lastPos, 0, 100.0f);
    // top left and right corner
    heightmap.setHeight(0, lastPos, 10.0f);
    heightmap.setHeight(lastPos, lastPos, 50.0f);
    // do one iteration
    heightmap.diamondSquare(0.0f, 0.0f, 0);
    lines.clear();
    heightmap.getLines(lines);
    EXPECT_EQ(4, lines.size());
    // all steps:
    heightmap.diamondSquare(10.0f, 0.99f);
    vector<vec3> plist;
    heightmap.getPoints(plist);
    // we should have a height point in all line/row crossings
    //EXPECT_EQ((4096 * 2 + 1)*(4096 * 2 + 1), plist.size());
    EXPECT_TRUE(heightmap.isAllPointsSet());
}

TEST(Threads, BasicTasks) {
    ThreadGroup threadGroup(4); // Create a thread pool with 4 threads

    auto future1 = threadGroup.asyncSubmit([] {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        Log("Task 1 completed" << std::endl);
        });

    auto future2 = threadGroup.asyncSubmit([] {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        Log("Task 2 completed" << std::endl);
        });

    future1.get();
    future2.get();
    Log("Active threads: " << threadGroup.getActiveThreadCount() << std::endl);
    EXPECT_EQ(1, 1);
}

TEST_F(EngineImageConsumer, Dump) {
    {
        ShadedPathEngine my_engine;
        my_engine
            .setEnableLines(true)
            .setDebugWindowPosition(true)
            .setEnableUI(true)
            .setEnableSound(true)
            .setVR(false)
            //.setSingleThreadMode(true)
            .overrideCPUCores(4)
            .configureParallelAppDrawCalls(2)
        ;

        static ShadedPathEngine* engine = &my_engine;
        engine->initGlobal();
        class TestApp : public ShadedPathApplication
        {
        public:
            void prepareFrame(FrameResources* fi) override {
                if (fi->frameNum >= 10) {
                    shouldStopEngine = true;
                }
            };
            // drawFrame is called for each topic in parallel!! Beware!
            void drawFrame(FrameResources* fi, int topic, DrawResult* drawResult) override {
                if (topic == 0) {
                    directImage.rendered = false;
                    engine->util.writeRawImageTestData(directImage, 0);
                    directImage.rendered = true;
                    fi->renderedImage = &directImage;
                }
            };
            void run(ContinuationInfo* cont) override {
                di.setEngine(engine);
                gpui = engine->createImage("Test Image");
                engine->globalRendering.createDumpImage(directImage);
                di.openForCPUWriteAccess(gpui, &directImage);

                engine->shaders.initActiveShaders();
                engine->eventLoop();

                // cleanup
                di.closeCPUWriteAccess(gpui, &directImage);
                engine->globalRendering.destroyImage(&directImage);
            };
            bool shouldClose() override {
                return shouldStopEngine;
            }
        private:
            bool shouldStopEngine = false;
            DirectImage di;
            GPUImage* gpui = nullptr;
            GPUImage directImage;

        };
        TestApp testApp;
        engine->registerApp((ShadedPathApplication*)&testApp);
        ImageConsumerDump imageConsumerDump(engine);
        imageConsumerDump.configureFramesToDump(false, {4L, 7L});
        engine->setImageConsumer(&imageConsumerDump);
        engine->app->run();
        EXPECT_TRUE(engine->app);
    }
    Log("Test end. (Should appear after destructor log)\n");
    LogfileScanner log;
    // we should not get warnings about missing image consumer as we have set one:
    EXPECT_EQ(log.searchForLine("WARNING: No image consumer set, defaulting to discarding image"), -1);
    // TODO: check that dumping and drawing is done in parallel
    // TODO: check for dumped images
}

TEST(CommandBufferIterator, Count) {
    FrameResources fi;
    //for (auto& commandBuffer : fi) {
    //    // should not enter here
    //    EXPECT_TRUE(false);
    //}
    // simple cases
    EXPECT_EQ(0, fi.countCommandBuffers());
    DrawResult dr1, dr2;

    // init all command buffers to nullptr
    for (auto& commandBuffer : dr1.commandBuffers) {
        commandBuffer = nullptr;
    }
    for (auto& commandBuffer : dr2.commandBuffers) {
        commandBuffer = nullptr;
    }

    // 1 draw result with 1 command buffer
    dr1.commandBuffers[0] = (VkCommandBuffer)0xcaffee;
    fi.drawResults.push_back(dr1);
    EXPECT_EQ(1, fi.countCommandBuffers());
    fi.drawResults.pop_back(); // remove dr1

    // 1 draw result with 2 command buffers
    dr1.commandBuffers[1] = (VkCommandBuffer)0xcaffee;
    fi.drawResults.push_back(dr1);
    EXPECT_EQ(2, fi.countCommandBuffers());
    fi.drawResults.pop_back(); // remove dr1

    // 1 draw result with 3 command buffers, but with nullptr in between
    // nullptr means and of list and should stop iterating
    dr1.commandBuffers[3] = (VkCommandBuffer)0xcaffee;
    fi.drawResults.push_back(dr1);
    EXPECT_EQ(2, fi.countCommandBuffers());
    fi.drawResults.pop_back(); // remove dr1

    // 2 draw result with 3 command buffers each, but first list has nullptr in between
    fi.drawResults.push_back(dr1);
    dr2.commandBuffers[0] = (VkCommandBuffer)0x0042;
    dr2.commandBuffers[1] = (VkCommandBuffer)0x0042;
    dr2.commandBuffers[2] = (VkCommandBuffer)0x0042;
    fi.drawResults.push_back(dr2);
    EXPECT_EQ(5, fi.countCommandBuffers());
    fi.drawResults.pop_back(); // remove dr2
    fi.drawResults.pop_back(); // remove dr1

    // multiple draw results
}

TEST_F(MeshletTest, BasicValidity) {
    // define a cube with 8 vertices and 12 triangles
    MeshletsForMesh meshlets;
    // create 8 vertices
    std::vector<PBRShader::Vertex> vertices = {
        {glm::vec3(-1, -1, -1), glm::vec3(0, 0, -1), glm::vec2(0, 0)},
        {glm::vec3(1, -1, -1),  glm::vec3(0, 0, -1), glm::vec2(1, 0)},
        {glm::vec3(1, 1, -1),   glm::vec3(0, 0, -1), glm::vec2(1, 1)},
        {glm::vec3(-1, 1, -1),  glm::vec3(0, 0, -1), glm::vec2(0, 1)},
        {glm::vec3(-1, -1, 1),  glm::vec3(0, 0, 1),  glm::vec2(0, 0)},
        {glm::vec3(1, -1, 1),   glm::vec3(0, 0, 1),  glm::vec2(1, 0)},
        {glm::vec3(1, 1, 1),    glm::vec3(0, 0, 1),  glm::vec2(1, 1)},
        {glm::vec3(-1, 1, 1),   glm::vec3(0, 0, 1),  glm::vec2(0, 1)}
    };
    // create 12 triangles from the vertices as a vector of indices, each triangle defined by 3 vertex indices
    std::vector<uint32_t> indices = {
        0, 1, 2, 0, 2, 3, // back face
        4, 5, 6, 4, 6, 7, // front face
        0, 1, 5, 0, 5, 4, // bottom face
        1, 2, 6, 1, 6, 5, // right face
        2, 3, 7, 2, 7, 6, // top face
        3, 0, 4, 3, 4, 7 // left face
    };
    {
        MeshletIn in{ vertices, indices, 126, 7, {} };
        //MeshletOut out2{ mesh->meshletsForMesh.meshlets, mesh->outMeshletDesc, mesh->outLocalIndexPrimitivesBuffer, mesh->outGlobalIndexBuffer };
        meshlets.calculateTrianglesAndNeighbours(in);
        // test neighbour relations:
        GlobalMeshletVertex v0 = meshlets.globalVertices[0];
        GlobalMeshletTriangle t0 = meshlets.globalTriangles[0];
        // v0 should have these neighbour triangles: 0, 1, 4, 5, 10
        EXPECT_TRUE(v0.hasNeighbourTriangle(0));
        EXPECT_TRUE(v0.hasNeighbourTriangle(1));
        EXPECT_TRUE(v0.hasNeighbourTriangle(4));
        EXPECT_TRUE(v0.hasNeighbourTriangle(5));
        EXPECT_TRUE(v0.hasNeighbourTriangle(10));
        EXPECT_FALSE(v0.hasNeighbourTriangle(2));
        EXPECT_FALSE(v0.hasNeighbourTriangle(3));
        EXPECT_FALSE(v0.hasNeighbourTriangle(11));

        EXPECT_FALSE(t0.hasNeighbourTriangle(0)); // triangle does not have itself as neighbour
        // t0 should have these neighbour triangles: 1, 4, 5, 6, 7, 8, 9, 10
        EXPECT_TRUE(t0.hasNeighbourTriangle(1));
        EXPECT_TRUE(t0.hasNeighbourTriangle(4));
        EXPECT_TRUE(t0.hasNeighbourTriangle(5));
        EXPECT_TRUE(t0.hasNeighbourTriangle(6));
        EXPECT_TRUE(t0.hasNeighbourTriangle(7));
        EXPECT_TRUE(t0.hasNeighbourTriangle(8));
        EXPECT_TRUE(t0.hasNeighbourTriangle(9));
        EXPECT_TRUE(t0.hasNeighbourTriangle(10));
        EXPECT_FALSE(t0.hasNeighbourTriangle(2));
        EXPECT_FALSE(t0.hasNeighbourTriangle(3));
        EXPECT_FALSE(t0.hasNeighbourTriangle(11));

        //mesh->meshletsForMesh.applyMeshletAlgorithmSimple(in2, out2);

        // create 12 triangles for checking
        std::vector<GlobalMeshletTriangle> chkTriangles = {
            {{0, 1, 2}, {}, {}, {}}, {{0, 2, 3}, {}, {}, {}}, // back face
            {{4, 5, 6}, {}, {}, {}}, {{4, 6, 7}, {}, {}, {}}, // front face
            {{0, 1, 5}, {}, {}, {}}, {{0, 5, 4}, {}, {}, {}}, // bottom face
            {{1, 2, 6}, {}, {}, {}}, {{1, 6, 5}, {}, {}, {}}, // right face
            {{2, 3, 7}, {}, {}, {}}, {{2, 7, 6}, {}, {}, {}}, // top face
            {{3, 0, 4}, {}, {}, {}}, {{3, 4, 7}, {}, {}, {}}  // left face
        };
        EXPECT_EQ(12, meshlets.globalTriangles.size());
        for (size_t i = 0; i < chkTriangles.size(); ++i) {
            const auto& triangle = meshlets.globalTriangles[i];
            const auto& chkTriangle = chkTriangles[i];
            EXPECT_EQ(chkTriangle.indices[0], triangle.indices[0]);
            EXPECT_EQ(chkTriangle.indices[1], triangle.indices[1]);
            EXPECT_EQ(chkTriangle.indices[2], triangle.indices[2]);
            // check that all triangles are used in meshlet
            //EXPECT_TRUE(triangle.usedInMeshlet);
        }

        // test a single meshlet:
        Meshlet m(&meshlets, in.primitiveLimit, in.vertexLimit);
        EXPECT_EQ(0, m.triangles.size());
        // insert 3 triangles - should fit and fill vertex count
        for (size_t i = 0; i < 3; ++i) {
            EXPECT_TRUE(m.canInsertTriangle(meshlets.globalTriangles[i]));
            m.insertTriangle(meshlets.globalTriangles[i]);
            EXPECT_EQ(i + 1, m.triangles.size());
        }
        // the first 3 triangles should use 7 vertices:
        EXPECT_EQ(7, m.vertices.size());
        // another triangle should not fit, as it would exceed vertex limit
        EXPECT_FALSE(m.canInsertTriangle(meshlets.globalTriangles[3]));
    }
}

TEST_F(MeshletTest, ManualCreation) {
    {
        // init engine and mesh
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        minimalEngineInitialization(engine);

        MeshFlagsCollection meshFlags = MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER;
        meshFlags.setFlag(MeshFlags::MESHLET_GENERATE);
        engine->mstore.loadMeshCylinder("TestFile", meshFlags);
        MeshFile* loaded = engine->mstore.getMeshFileByID("TestFile");
        GPUMeshInfo* meshInfo = engine->mstore.getGPUMeshInfo(loaded->allMeshes[0].meshIndex);
        MeshInfoMetadata* meshInfoMeta = engine->mstore.getMeshMetadata(loaded->allMeshes[0].meshIndex);

        EXPECT_TRUE(meshInfo != nullptr && meshInfoMeta != nullptr);
        EXPECT_TRUE(meshInfoMeta->hasMeshlets());
        auto& m4m = meshInfoMeta->meshletsForMesh;

        // check that we have more triangles and vertices than fit into one single meshlet:
        EXPECT_TRUE(meshInfoMeta->vertices.size() > GLEXT_MESHLET_VERTEX_COUNT);
        EXPECT_TRUE(meshInfoMeta->indices.size() / 3 > GLEXT_MESHLET_PRIMITIVE_COUNT);
        MeshletIn in2{ meshInfoMeta->vertices, meshInfoMeta->indices, GLEXT_MESHLET_PRIMITIVE_COUNT - 1, GLEXT_MESHLET_VERTEX_COUNT, {} };
        MeshletOut out2{ m4m.meshlets, meshInfoMeta->outMeshletDesc, meshInfoMeta->outLocalIndexPrimitivesBuffer, meshInfoMeta->outGlobalIndexBuffer };
        m4m.calculateTrianglesAndNeighbours(in2);
        EXPECT_TRUE(m4m.verifyGlobalAdjacency(true));
        // check meshlet insertion limits:
        Meshlet m(&m4m, in2.primitiveLimit, in2.vertexLimit);
        for (int i = 0; i < m4m.globalTriangles.size(); ++i) {
            bool canInsert = m.canInsertTriangle(m4m.globalTriangles[i]);
            if (canInsert) {
                m.insertTriangle(m4m.globalTriangles[i]);
            }
        }
        // we should now have reached either vertex or triangle limit:
        EXPECT_TRUE(m.triangles.size() == in2.primitiveLimit || m.vertices.size() + 3 > in2.vertexLimit);
        // ... but still be below meshlet limits:
        EXPECT_TRUE(m.triangles.size() <= in2.primitiveLimit);
        EXPECT_TRUE(m.vertices.size() <= in2.vertexLimit);

        // now test simple algorithm:
        m4m.reset();
        m4m.calculateTrianglesAndNeighbours(in2);
        EXPECT_TRUE(m4m.verifyGlobalAdjacency(true));
        m4m.applyMeshletAlgorithmSimple(in2, out2);
        //EXPECT_TRUE(m4m.verifyMeshletAdjacency());
        EXPECT_TRUE(m4m.meshlets.size() == 4);
        EXPECT_TRUE(m4m.meshlets[0].isTrianglesConnected());
        EXPECT_TRUE(m4m.meshlets[1].isTrianglesConnected());
        EXPECT_FALSE(m4m.meshlets[2].isTrianglesConnected()); // known disconnection in cylinder meshlets through simple algorithm
        EXPECT_TRUE(m4m.meshlets[3].isTrianglesConnected());

        EXPECT_TRUE(m4m.meshlets[0].isVerticesConnected());
        EXPECT_TRUE(m4m.meshlets[1].isVerticesConnected());
        EXPECT_FALSE(m4m.meshlets[2].isVerticesConnected()); // known disconnection in cylinder meshlets through simple algorithm
        EXPECT_TRUE(m4m.meshlets[3].isVerticesConnected());

        // we already know of the disconnection, so the whole adjacency test should be false, too:
        EXPECT_FALSE(m4m.verifyMeshletAdjacency());
    }
}

TEST_F(MeshletTest, GreedyAlgorithm) {
    {
        // init engine and mesh
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        minimalEngineInitialization(engine);

        MeshFlagsCollection meshFlags = MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER;
        //meshFlags.setFlag(MeshFlags::MESHLET_GENERATE);
        engine->mstore.loadMeshCylinder("TestFile", meshFlags);
        MeshFile* loaded = engine->mstore.getMeshFileByID("TestFile");
        GPUMeshInfo* meshInfo = engine->mstore.getGPUMeshInfo(loaded->allMeshes[0].meshIndex);
        MeshInfoMetadata* meshInfoMeta = engine->mstore.getMeshMetadata(loaded->allMeshes[0].meshIndex);

        EXPECT_TRUE(meshInfo != nullptr && meshInfoMeta != nullptr);
        EXPECT_TRUE(Util::verifyMesh(meshInfoMeta->vertices, meshInfoMeta->indices));
        auto& m4m = meshInfoMeta->meshletsForMesh;

        MeshletIn in2{ meshInfoMeta->vertices, meshInfoMeta->indices, GLEXT_MESHLET_PRIMITIVE_COUNT - 1, GLEXT_MESHLET_VERTEX_COUNT, {} };
        MeshletOut out2{ m4m.meshlets, meshInfoMeta->outMeshletDesc, meshInfoMeta->outLocalIndexPrimitivesBuffer, meshInfoMeta->outGlobalIndexBuffer };
        m4m.calculateTrianglesAndNeighbours(in2);
        EXPECT_TRUE(m4m.verifyGlobalAdjacency(true));
        //m4m.reset(); // reset usedInMeshlet flags
        for (auto& v : m4m.globalVertices) {
            EXPECT_FALSE(v.usedInMeshlet); // all vertices should be unused at the start
        }
        for (auto& t : m4m.globalTriangles) {
            EXPECT_FALSE(t.usedInMeshlet); // all triangles should be unused at the start
        }
        m4m.applyMeshletAlgorithmGreedy(in2, out2, true);
        auto totalTriInMesh = meshInfoMeta->indices.size() / 3;
        auto totalTriInMeshlets = 0;
        float maxY = -std::numeric_limits<float>::max();
        for (auto& m : m4m.meshlets) {
            totalTriInMeshlets += m.triangles.size();
            // create vector of SimpleVertex for testing:
            std::vector<Util::SimpleVertex> simpleVertices;
            std::vector<uint32_t> indices;
            for (auto& v : m.vertices) {
                Util::SimpleVertex sv;
                sv.pos = meshInfoMeta->vertices[v->globalIndex].pos;
                if (sv.pos.y > maxY) {
                    maxY = sv.pos.y; // remember maximum Y value
                }
                simpleVertices.push_back(Util::SimpleVertex(sv));
            }
            for (auto& t : m.triangles) {
                indices.push_back(t.indices[0]);
                indices.push_back(t.indices[1]);
                indices.push_back(t.indices[2]);
            }
            Util::verifyMesh(simpleVertices, indices);
        }
        Log("MeshletTest: max Y value in meshlets: " << maxY << endl);
        {
            // list all tri with maxY
            for (auto& m : m4m.meshlets) {
                for (auto& t : m.triangles) {
                    auto& v = m.vertices[t.indices[0]];
                    vec3 p0 = meshInfoMeta->vertices[v->globalIndex].pos;
                    v = m.vertices[t.indices[1]];
                    vec3 p1 = meshInfoMeta->vertices[v->globalIndex].pos;
                    v = m.vertices[t.indices[2]];
                    vec3 p2 = meshInfoMeta->vertices[v->globalIndex].pos;
                    if (p0.y == maxY || p1.y == maxY || p2.y == maxY) {
                        // log triangle with max Y value
                        float triHeight = fabs(p0.y - p1.y);
                        float h2 = fabs(p0.y - p2.y);
                        triHeight = h2 > triHeight ? h2 : triHeight;

                        Log("MeshletTest: triangle with max Y value: " << p0.y << ", " << p1.y << ", " << p2.y << " height " << triHeight << endl);
                    }
                    //Log("MeshletTest: triangle with max Y value: " << t.indices[0] << ", " << t.indices[1] << ", " << t.indices[2] << endl);
                }
            }
        }
        EXPECT_EQ(totalTriInMesh, m4m.globalTriangles.size());
        EXPECT_EQ(totalTriInMesh, totalTriInMeshlets);
        EXPECT_TRUE(m4m.verifyMeshletAdjacency());
    }
}

TEST_F(MeshletTest, MeshletStorageFile) {
    {
        // init engine and mesh
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        minimalEngineInitialization(engine);

        // look for meshlet file and delete if found:
        // we should be in test name subfolder: MeshletStorageFile
        auto cur_path = std::filesystem::current_path();
        // test if cur_path ends with folder name 'MeshletStorageFile'
        EXPECT_TRUE(cur_path.filename() == "MeshletStorageFile");
        // if there is no data_test folder below "MeshletStorageFile", we need to create it:
        auto data_test_path = cur_path / "data_test";
        if (!std::filesystem::exists(data_test_path)) {
            std::filesystem::create_directory(data_test_path);
        }
        // if there is no "mesh" folder below data_test_path, we need to create it:
        auto mesh_path = data_test_path / "mesh";
        if (!std::filesystem::exists(mesh_path)) {
            std::filesystem::create_directory(mesh_path);
        }
        // if there is "TestObject.meshlet" file in mesh folder, we need to delete it:
        auto meshlet_path = mesh_path / "TestObject.meshlet";
        if (std::filesystem::exists(meshlet_path)) {
            std::filesystem::remove(meshlet_path);
        }

        engine->files.findAssetFolder("data_test");
        string meshFile = engine->files.findFile("TestObject.meshlet", FileCategory::MESH, false);
        EXPECT_EQ(0, meshFile.size());

        // load mesh with meshlet creation
        MeshFlagsCollection meshFlags = MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER;
        meshFlags.setFlag(MeshFlags::MESHLET_GENERATE);
        engine->mstore.loadMeshCylinder("TestObject", meshFlags);
        MeshFile* loaded = engine->mstore.getMeshFileByID("TestObject");
        GPUMeshInfo* meshInfo = engine->mstore.getGPUMeshInfo(loaded->allMeshes[0].meshIndex);
        MeshInfoMetadata* meshInfoMeta = engine->mstore.getMeshMetadata(loaded->allMeshes[0].meshIndex);
        EXPECT_FALSE(meshInfoMeta->meshletStorageFileFound);

        EXPECT_TRUE(meshInfoMeta->meshletsForMesh.meshlets.size() > 0);

        // call the write method:
        EXPECT_TRUE(engine->mstore.writeMeshletStorageFile(loaded));
        // assert that file now exists:
        EXPECT_TRUE(std::filesystem::exists(meshlet_path));
        // assert that file has size >= 16 bytes (file type identifier)
        auto fsize = std::filesystem::file_size(meshlet_path);
        EXPECT_TRUE(fsize >= 16);

        // load save file again:
        EXPECT_TRUE(engine->mstore.loadMeshletStorageFile(loaded));
        meshInfo = engine->mstore.getGPUMeshInfo(loaded->allMeshes[0].meshIndex);

        // generate 2nd mesh and compare:
        engine->mstore.loadMeshCylinder("TestObject2", meshFlags);
        MeshFile* loaded2 = engine->mstore.getMeshFileByID("TestObject2");
        MeshInfoMetadata* meshInfoMeta2 = engine->mstore.getMeshMetadata(loaded2->allMeshes[0].meshIndex);
        EXPECT_EQ(meshInfoMeta2->outMeshletDesc.size(), meshInfoMeta->outMeshletDesc.size());
        EXPECT_EQ(meshInfoMeta2->outLocalIndexPrimitivesBuffer.size(), meshInfoMeta->outLocalIndexPrimitivesBuffer.size());
        EXPECT_EQ(meshInfoMeta2->outGlobalIndexBuffer.size(), meshInfoMeta->outGlobalIndexBuffer.size());
    }
}

// test for new mstore
TEST_F(MeshletTest, MeshletStorageFile2) {
    {
        // init engine and mesh
        ShadedPathEngine my_engine;
        static ShadedPathEngine* engine = &my_engine;
        minimalEngineInitialization(engine);

        // look for meshlet file and delete if found:
        // we should be in test name subfolder: MeshletStorageFile
        auto cur_path = std::filesystem::current_path();
        // test if cur_path ends with folder name 'MeshletStorageFile'
        EXPECT_TRUE(cur_path.filename() == "MeshletStorageFile2");
        // if there is no data_test folder below "MeshletStorageFile", we need to create it:
        auto data_test_path = cur_path / "data_test";
        if (!std::filesystem::exists(data_test_path)) {
            std::filesystem::create_directory(data_test_path);
        }
        // if there is no "mesh" folder below data_test_path, we need to create it:
        auto mesh_path = data_test_path / "mesh";
        if (!std::filesystem::exists(mesh_path)) {
            std::filesystem::create_directory(mesh_path);
        }
        // if there is "TestFile.meshlet" file in mesh folder, we need to delete it:
        auto meshlet_path = mesh_path / "TestFile.meshlet";
        if (std::filesystem::exists(meshlet_path)) {
            std::filesystem::remove(meshlet_path);
        }

        engine->files.findAssetFolder("data_test");
        string meshletFile = engine->files.findFile("TestFile.meshlet", FileCategory::MESH, false);
        EXPECT_EQ(0, meshletFile.size());

        // load mesh with meshlet creation
        MeshFlagsCollection meshFlags = MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER;
        meshFlags.setFlag(MeshFlags::MESHLET_GENERATE);
        engine->mstore.loadMeshCylinder("TestFile", meshFlags);
        MeshFile* loaded = engine->mstore.getMeshFileByID("TestFile");
        GPUMeshInfo* meshInfo = engine->mstore.getGPUMeshInfo(loaded->allMeshes[0].meshIndex);
        MeshInfoMetadata* meshInfoMeta = engine->mstore.getMeshMetadata(loaded->allMeshes[0].meshIndex);
        EXPECT_FALSE(meshInfoMeta->meshletStorageFileFound);
        EXPECT_TRUE(meshInfoMeta->hasMeshlets());
        EXPECT_EQ(meshInfoMeta->name, "TestFile_mesh");

        // call the write method:
        EXPECT_TRUE(engine->mstore.writeMeshletStorageFile(loaded));
        // assert that file now exists:
        EXPECT_TRUE(std::filesystem::exists(meshlet_path));
        // assert that file has size >= 16 bytes (file type identifier)
        auto fsize = std::filesystem::file_size(meshlet_path);
        EXPECT_TRUE(fsize >= 16);

        // load save file again:
        ASSERT_TRUE(engine->mstore.loadMeshletStorageFile(loaded));

        // generate 2nd mesh and compare:
        engine->mstore.loadMeshCylinder("TestFile2", meshFlags);
        MeshFile* loaded2 = engine->mstore.getMeshFileByID("TestFile2");
        GPUMeshInfo* meshInfo2 = engine->mstore.getGPUMeshInfo(loaded2->allMeshes[0].meshIndex);
        MeshInfoMetadata* meshInfoMeta2 = engine->mstore.getMeshMetadata(loaded2->allMeshes[0].meshIndex);

        EXPECT_EQ(meshInfoMeta2->outMeshletDesc.size(), meshInfoMeta->outMeshletDesc.size());
        EXPECT_EQ(meshInfoMeta2->outLocalIndexPrimitivesBuffer.size(), meshInfoMeta->outLocalIndexPrimitivesBuffer.size());
        EXPECT_EQ(meshInfoMeta2->outGlobalIndexBuffer.size(), meshInfoMeta->outGlobalIndexBuffer.size());
    }
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    // enable single tests
    //::testing::GTEST_FLAG(filter) = "Environment.GLFW";
    //::testing::GTEST_FLAG(filter) = "engine->Headless";
    // all test but excluded one:
    //::testing::GTEST_FLAG(filter) = "-engine->Headless";
    
    return RUN_ALL_TESTS();
}