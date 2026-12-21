#include "mainheader.h"
#include "AppSupport.h"
#include "incoming.h"

using namespace std;
using namespace glm;

namespace {

bool intersectsSegmentBoundingBox(const glm::vec3& start, const glm::vec3& end, const BoundingBox& box)
{
    const glm::vec3 direction = end - start;
    float tMin = 0.0f;
    float tMax = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 1e-6f) {
            if (start[axis] < box.min[axis] || start[axis] > box.max[axis]) {
                return false;
            }
            continue;
        }
        float t1 = (box.min[axis] - start[axis]) / direction[axis];
        float t2 = (box.max[axis] - start[axis]) / direction[axis];
        if (t1 > t2) std::swap(t1, t2);
        tMin = std::max(tMin, t1);
        tMax = std::min(tMax, t2);
        if (tMin > tMax) return false;
    }
    return true;
}

}

void Incoming::run(ContinuationInfo* cont)
{
    Log("Incoming started" << endl);
    {
        AppSupport::setEngine(engine);
        auto& shaders = engine->shaders;
        // camera initialization
        vec3 camStart(5.38f, 58.7576f, 5.30f);
        initCamera(camStart, vec3(0.0f, 50.0f, -100.0f), vec3(0.0f, 1.0f, 0.0f));
        setMaxSpeed(15.0f);
        Movement mv;
        mv.walkSpeedMS *= 100; // get really fast walking speed for debug
        camera->resetSpeed(mv);

        if (enableIntersectTest) {
            intersectTestLine.color = Colors::Red;
            intersectTestLine.start = camStart + vec3(0.5f, -0.3f, 0.0f);
            intersectTestLine.end = camStart + vec3(0.5f, -0.3f, -1.0f);
        }

        // engine configuration
        enableEventsAndModes();
        engine->gameTime.init(GameTime::GAMEDAY_REALTIME);
        engine->files.findAssetFolder("data");
        //engine->setFrameCountLimit(1000);
        setHighBackbufferResolution();
        camera->saveProjectionParams(glm::radians(45.0f), engine->getAspect(), 0.10f, 2000.0f);

        // add shaders used in this app
        shaders
            .addShader(shaders.clearShader)
            .addShader(shaders.cubeShader)
            .addShader(shaders.pbrShader)
            ;
        if (enableUI) shaders.addShader(shaders.uiShader);
        if (enableLines) shaders.addShader(shaders.lineShader);
        // init shaders, e.g. one-time uploads before rendering cycle starts go here
        shaders.initActiveShaders();

        // init app rendering:
        init();
        eventLoop();
    }
    Log("incoming ended" << endl);
}

void Incoming::addRandomRock(RockInfo ri, std::vector<SceneObject*>& rockList)
{
    MeshFile* rockMeshFile = engine->mstore.getMeshFileByID("Rocks");

    // Generate a random number between 0 and 9
    int randomValue = rand() % 10;
    MeshInfoIndex rockMeshIndex = rockMeshFile->mainMeshes[randomValue].meshIndex;

    MeshFlagsCollection meshFlags = MeshFlagsCollection(MeshFlags::RENDER_TYPE_MOVING);
    SceneObject* rock = engine->mstore.addObject(rockMeshIndex, ri.pos, meshFlags);
    rock->scale = ri.scale;
    mat4 baseTransform(1.0f);
    engine->mstore.updateMovingModelParams(rock);
    engine->mstore.prepareGPUModels(rock, baseTransform);
    rockList.push_back(rock);
}

void Incoming::addRandomRockFormations(RockWave waveName, std::vector<SceneObject*>& rockList)
{
    // define start pos, then add rocks to left, right and on top
    vec3 pos(0.0f, 70.0f, -80.0);
    float xDist = 20.0f;
    float zDist = 20.0f;
    float yDist = 20.0f;

    // Seed the random number generator
    std::srand(314); // any value will do - but we want to have same rand every time for consistent graphics

    RockInfo ri;
    ri.scale = vec3(100.0f);
    int factorX, factorY, factorZ;
    if (waveName == RockWave::Cube) {
        // do 5x5x5 cube of rocks
        factorX = factorY = factorZ = 1;
        for (int x = -2; x <= 2; x++) {
            for (int y = 0; y <= 4; y++) {
                for (int z = -4; z <= 0; z++) {
                    ri.pos = pos + vec3(x * xDist * factorX, y * yDist * factorY, z * zDist * factorZ);
                    addRandomRock(ri, rockList);
                }
            }
        }   
    }
}

void Incoming::init() {
    engine->sound.init();
    bool debugObjects = true; // false to disable all helper objects
    float aspectRatio = engine->getAspect();

    // 2 square km world size
    //world.setWorldSize(2048.0f, 382.0f, 2048.0f);
    world.setWorldSize(1024.0f, 382.0f, 1024.0f);
    engine->setWorld(&world);

    origin.pos = vec3(4.97f, 57.39f, -3.9);
    origin.rot = vec3(0.0f);
    origin.scale = vec3(1.0f);


    MeshFlagsCollection meshFlags = MeshFlagsCollection(MeshFlags::MESH_TYPE_NO_TEXTURES);
    //meshFlags.setFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER);
    MeshFile* loaded = engine->mstore.loadMesh("incoming/valley_Mesh_0.5.glb", "WorldBaseTerrain", meshFlags);
    assert(loaded->allMeshes.size() == 1);
    MeshInfoIndex terrainMeshIndex = loaded->allMeshes[0].meshIndex;
    MeshInfoIndex knifeMeshIndex = MeshInfoIndex::invalid();
    MeshInfoIndex bottleMeshIndex = MeshInfoIndex::invalid();
    MeshInfoIndex box1MeshIndex = MeshInfoIndex::invalid();
    MeshInfoIndex box10MeshIndex = MeshInfoIndex::invalid();
    MeshInfoIndex box100MeshIndex = MeshInfoIndex::invalid();
    MeshFlagsCollection debugMeshFlags = MeshFlagsCollection(MeshFlags::RENDER_TYPE_MOVING);
    if (debugObjects) {
        knifeMeshIndex = engine->mstore.loadMesh("small_knife_dagger2/scene.gltf", "Knife", debugMeshFlags)->mainMeshes[0].meshIndex;
        box1MeshIndex = engine->mstore.loadMesh("box1_cmp.glb", "Box1", debugMeshFlags)->mainMeshes[0].meshIndex;
        box10MeshIndex = engine->mstore.loadMesh("box10_cmp.glb", "Box10", debugMeshFlags)->mainMeshes[0].meshIndex;
        box100MeshIndex = engine->mstore.loadMesh("box100_cmp.glb", "Box100", debugMeshFlags)->mainMeshes[0].meshIndex;
        bottleMeshIndex = engine->mstore.loadMesh("WaterBottle_cmp.glb", "WaterBottle", debugMeshFlags)->mainMeshes[0].meshIndex;
    }

    // terrain (has to be first object in world)
    SceneObject* terrain = engine->mstore.addObject(terrainMeshIndex, glm::vec3(0.3f, 0.0f, 0.0f), meshFlags);

    // rocks
    meshFlags = MeshFlagsCollection(MeshFlags::RENDER_TYPE_MOVING);
    MeshFile* rockMeshFile = engine->mstore.loadMesh("rocks_multi_cmp.glb", "Rocks", meshFlags);
    assert(rockMeshFile->mainMeshes.size() == 10);
    addRandomRockFormations(RockWave::Cube, rockObjects);

    // weapon
    meshFlags = MeshFlagsCollection(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER);
    //meshFlags.setFlag(MeshFlags::MESH_TYPE_LOD);
    meshFlags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    //meshFlags.setFlag(MeshFlags::RENDER_DISABLE);
    // non-LOD mesh for gun
    loaded = engine->mstore.loadMesh("cyberpunk_pistol.glb", "Gun", meshFlags);
    MeshInfoIndex meshIndex = loaded->mainMeshes[0].meshIndex;
    vec3 gunPos = origin.pos + vec3(-0.5899999737739563f, 0.25f, 0.029999999329447746f);
    gun = engine->mstore.addObject(meshIndex, gunPos, meshFlags);
    gun->rot = origin.rot + vec3(-1.5099999904632568f, 0.0f, -4.96999979019165f);
    gun->scale = vec3(origin.scale.x * 4.03f);
    //gun->flags.setFlag(MeshFlags::RENDER_DISABLE);
    worldObject = gun;
    mat4 baseTransform = mat4(1.0); // use unmodified base transform from gltf
    engine->mstore.updateMovingModelParams(gun);
    engine->mstore.prepareGPUModels(gun, baseTransform);

    if (debugObjects) {
        mat4 debugBaseTransform(1.0f);
        auto addDebugObject = [&](MeshInfoIndex meshIndex, SceneObject& rel) {
            SceneObject* object = engine->mstore.addObject(meshIndex, origin.pos + rel.pos, debugMeshFlags);
            object->rot = origin.rot + rel.rot;
            object->scale = origin.scale * rel.scale;
            engine->mstore.updateMovingModelParams(object);
            engine->mstore.prepareGPUModels(object, debugBaseTransform);
            return object;
        };
        SceneObject rel;
        rel.scale = vec3(1.0f);
        rel.pos = vec3(-0.30000001192092896f, 1.0099999904632568f, 0.30000001192092896f);
        rel.rot = vec3(-0.949999988079071f, -0.07999999821186066f, -0.019999999552965164f);
        addDebugObject(knifeMeshIndex, rel);
        rel.pos = vec3(0.23999999463558197f, 1.1299999952316284f, -0.1599999964237213f);
        rel.rot = vec3(0.0f);
        addDebugObject(bottleMeshIndex, rel);
        rel.pos = vec3(0.0f);
        addDebugObject(box1MeshIndex, rel);
        rel.pos = vec3(-15.57332f, 0.0f, 3.70005f);
        addDebugObject(box10MeshIndex, rel);
        rel.pos = vec3(120.57332f, 0.0f, 3.70005f);
        addDebugObject(box100MeshIndex, rel);
    }
    engine->mstore.prepareGPUModels(terrain, baseTransform);
    world.transformToWorld(terrain, engine->mstore);
    engine->mstore.prepareGPUModels(terrain, baseTransform);
    auto p = hmdPositioner.getPosition();

    // heightmap
    engine->textureStore.loadTexture("flat.ktx2", "heightmap", TextureType::TEXTURE_TYPE_HEIGHT,
        TextureFlags::KEEP_DATA_BUFFER | TextureFlags::ORIENTATION_RAW_START_WITH_XMAX_ZMAX);
    auto texHeightmap = engine->textureStore.getTexture("heightmap");
    world.setHeightmap(texHeightmap);
    unsigned int texIndexHeightmap = texHeightmap->index;
    world.prepareUltimateHeightmap(terrain, engine->mstore);
    world.paths.init(&world, &world.ultHeightInfo);
    // switch to walking mode:
    fpPositioner.setModeWalking();
    hmdPositioner.setModeWalking();
    Log("Camera set to walking mode.\n")

    // skybox
    engine->textureStore.loadTexture("cube_sky.ktx2", "skyboxTexture");
    engine->textureStore.generateBRDFLUT();
    // generating cubemaps makes shader debugPrintf failing, so we load pre-generated cubemaps
    //engine->textureStore.generateCubemaps("skyboxTexture");
    engine->textureStore.loadTexture("irradiance.ktx2", engine->textureStore.IRRADIANCE_TEXTURE_ID);
    engine->textureStore.loadTexture("prefilter.ktx2", engine->textureStore.PREFILTEREDENV_TEXTURE_ID);
    engine->shaders.cubeShader.setSkybox("skyboxTexture");
    engine->shaders.cubeShader.setFarPlane(2000.0f);


    engine->shaders.clearShader.setClearColor(vec4(0.1f, 0.1f, 0.9f, 1.0f));
    PBRShader::LightSource ls;
    ls.color = vec3(1.0f);
    ls.position = vec3(75.0f, 30.5f, -40.0f);

    GPUFrameParam frameParam;
    engine->shaders.pbrShader.fillStandardFrameParams(frameParam);
    engine->shaders.pbrShader.changeLightSource(frameParam, ls.color, ls.position);
    frameParam.intensity = 0.7f; // adjust sun light intensity
    frameParam.scaleIBLAmbient = 1.0f; // adjust ambient light intensity
    engine->shaders.pbrShader.setFrameParam(frameParam, 0);
    engine->shaders.pbrShader.initialUpload(true);
    if (enableLines) {
        // debug lines
        vector<LineDef> lines;
        engine->shaders.lineShader.addCross(lines, gun->pos, vec4(1.0f, 1.0f, 0.0f, 1.0f));
        engine->shaders.lineShader.addFixedGlobalLines(lines);
        // Grid with 100m squares, floor on -10m, ceiling on 372m
        Grid* grid = world.createWorldGrid(100.0f, 0.0f);
        engine->shaders.lineShader.addFixedGlobalLines(grid->lines);
        engine->shaders.lineShader.uploadFixedGlobalLines();
    }
    // load and play music
    engine->sound.openSoundFile("inc_background.ogg", "BACKGROUND_MUSIC", true);
    engine->sound.playSound("BACKGROUND_MUSIC", SoundCategory::MUSIC, 0.8f, 100);
    // load sound effects
    engine->sound.openSoundFile("lock_and_load_big_gun.ogg", "LOAD_GUN");
    engine->sound.openSoundFile("announce_under_attack.ogg", "ANNOUNCE_UNDER_ATTACK");
    engine->sound.openSoundFile("single_gun_shot_two.ogg", "SHOOT_GUN");

    // add sound to object
    if (engine->isSoundEnabled()) {
        engine->sound.addSceneObject(gun);
        //engine->sound.changeSound(gun, "BACKGROUND_MUSIC");
        //engine->sound.setSoundRolloff("BACKGROUND_MUSIC", 0.1f);
    }

    game.addGamePhase(PhaseIntro, "Intro");
    game.addGamePhase(PhasePrepare, "Pickup Weapon");
    game.addGamePhase(PhasePhase1, "Phase One");
    game.addGamePhase(PhasePhase2, "Phase Two");
    game.addGamePhase(PhasePhase3, "Phase Three");
    game.addGamePhase(PhaseEnd, "The End");
    game.addGamePhase(PhaseEndTitles, "Titles");

    game.setPhase(PhasePrepare);

    // start with holding weapon
    //holdWeapon = true;
    //game.setPhase(PhasePhase1);

    if (game.isGamePhase(PhasePrepare)) {
        engine->sound.playSound("ANNOUNCE_UNDER_ATTACK", SoundCategory::EFFECT, 200.0f, 4000);
    }
    prepareWindowOutput("Incoming");
    engine->presentation.startUI();
}

void Incoming::mainThreadHook()
{
}

// prepare drawing, guaranteed single thread
void Incoming::prepareFrame(FrameResources* fr)
{
    FrameResources& tr = *fr;
    double seconds = engine->gameTime.getTimeSeconds();
    if ((old_seconds > 0.0f && old_seconds == seconds) || old_seconds > seconds) {
        Error("APP TIME ERROR - should not happen");
        return;
    }
    double deltaSeconds = seconds - old_seconds;

    updateCameraPositioners(deltaSeconds);
    old_seconds = seconds;

    // lines
    if (enableLines) {
        LineShader::UniformBufferObject lubo{};
        LineShader::UniformBufferObject lubo2{};
        lubo.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
        lubo2.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
        applyViewProjection(lubo.view, lubo.proj, lubo2.view, lubo2.proj);
        engine->shaders.lineShader.uploadToGPU(tr, lubo, lubo2);
        engine->shaders.lineShader.clearLocalLines(tr);
        engine->mstore.debugGraphics(tr, true, false, false, false);
        if (enableIntersectTest) {
            vector<LineDef> oneTimelines;
            oneTimelines.push_back(intersectTestLine);
            engine->shaders.lineShader.addOneTime(oneTimelines, tr);
        }
    }
    // cube
    CubeShader::UniformBufferObject cubo{};
    CubeShader::UniformBufferObject cubo2{};
    cubo.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
    cubo2.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
    applyViewProjection(cubo.view, cubo.proj, cubo2.view, cubo2.proj);
    // reset view matrix to camera orientation without using camera position (prevent camera movin out of skybox)
    cubo.view = camera->getViewMatrixAtCameraPos();
    cubo2.view = camera->getViewMatrixAtCameraPos();
    engine->shaders.cubeShader.uploadToGPU(tr, cubo, cubo2);
    // pbr
    PBRShader::UniformBufferObject pubo{};
    PBRShader::UniformBufferObject pubo2{};
    mat4 modeltransform = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    pubo.model = modeltransform;
    pubo2.model = modeltransform;
    applyViewProjection(pubo.view, pubo.proj, pubo2.view, pubo2.proj, &pubo.camPos, &pubo2.camPos);
    engine->shaders.pbrShader.uploadToGPU(tr, pubo, pubo2);
    // change individual objects position:
    vector<LineDef> boundingBoxes;
    vec3 finalGunPos(1000, 1000, 1000);
    size_t objectCount = engine->mstore.getMovingSceneObjectCount();
    for (int movingObjectIndex = 0; movingObjectIndex < objectCount; ++movingObjectIndex) {
        SceneObject* wo = engine->mstore.getMovingSceneObject(movingObjectIndex);
        if (!wo->enabled()) {
            continue;
        }
        // move gun to fixed position in camera space
        if (wo == gun && holdWeapon) {
            auto* positioner = getFirstPersonCameraPositioner();
            vec3 deltaPos(0.2f, -0.28f, 0.5f);
            Movement mv;
            positioner->moveObjectToCameraSpace(wo, deltaPos, r, &finalGunPos, &mv);
            if (activePositionerIsHMD) {
                // should update gun independently from camera, will be fixed until we have hand position from VR
                auto* positioner = getHMDCameraPositioner();
                positioner->moveObjectToCameraSpace(wo, deltaPos, r, &finalGunPos, &mv);
            }

            // calc shoot line
            vec3 pos = finalGunPos;
            LineDef l;
            l.start = pos;
            float forwardLength = length(mv.forward);
            l.end = pos + mv.forward * (2000.0f / forwardLength);
            shootLine = l;
            if (enableLines) {
                // draw lines for up, right and forward vectors
                vector<LineDef> oneTimelines;
                l.color = Colors::Green;
                oneTimelines.push_back(l);
                l.color = Colors::Red;
                l.end = pos + mv.right;
                oneTimelines.push_back(l);
                l.color = Colors::Blue;
                l.end = pos + mv.up;
                oneTimelines.push_back(l);
                engine->shaders.lineShader.addOneTime(oneTimelines, tr);
            }
        }
        engine->mstore.updateMovingModelParams(wo);
        //buf->model = modeltransform;
    }
    engine->globalRendering.gpuMemory.flushBuffer(BufferType::ModelsParam);
    if (enableLines) {
        engine->shaders.lineShader.addOneTime(boundingBoxes, tr);
        engine->shaders.lineShader.prepareAddLines(tr);
    }
    // game Logic
    if (game.isGamePhase(PhasePrepare)) {
        // pickup weapon - check distance
        float dist = length(camera->getPosition() - gun->pos);//gun->distanceTo(camera->getPosition());
        //Log("Distance to weapon: " << dist << endl);
        if ( dist < pickupDistance) {
            Log("Picked up weapon" << endl);
            holdWeapon = true;
            game.setPhase(PhasePhase1);
            engine->sound.playSound("LOAD_GUN", SoundCategory::EFFECT, 300.0f);
            //engine->sound.changeSound(gun, "LOAD_GUN");
            //engine->sound.setSoundRolloff("BACKGROUND_MUSIC", 0.1f);
        }
    }
    if (processGunshot) {
        processGunshot = false;
        if (game.isGamePhase(PhasePhase1)) {
            //Log("Shot weapon" << endl);
            engine->sound.playSound("SHOOT_GUN", SoundCategory::EFFECT, 300.0f);
            SceneObject* nearestShotObject = nullptr;
            float lastDistance = 100000.0f;
            for (SceneObject* rock : rockObjects) {
                if (!rock->enabled()) continue;
                BoundingBox box;
                engine->mstore.getBoundingBoxWorld(rock, box);
                if (intersectsSegmentBoundingBox(shootLine.start, shootLine.end, box)) {
                    float distGunRock = length(rock->pos - finalGunPos);
                    if (distGunRock < lastDistance) {
                        lastDistance = distGunRock;
                        nearestShotObject = rock;
                    }
                }
            }
            if (nearestShotObject != nullptr) {
                nearestShotObject->flags.setFlag(MeshFlags::RENDER_DISABLE);
                mat4 baseTransform(1.0f);
                engine->mstore.updateMovingModelParams(nearestShotObject);
                Log("Disabling: " << nearestShotObject->index.raw() << endl);
                //engine->mstore.prepareGPUModels(nearestShotObject, baseTransform);
                //ModelIndex modelIndex = nearestShotObject->index;
                //while (modelIndex.isValid()) {
                //    GPUModel* model = engine->mstore.getGPUModel(nearestShotObject, modelIndex);
                //    ModelIndex nextModelIndex = model->next;
                //    engine->globalRendering.gpuMemory.updateElement(BufferType::Models, *model, modelIndex.raw());
                //    modelIndex = nextModelIndex;
                //}
                //engine->globalRendering.gpuMemory.flushBuffer(BufferType::Models);
                engine->globalRendering.gpuMemory.flushBuffer(BufferType::ModelsParam);
            }
        }
    }


    engine->shaders.clearShader.addCommandBuffers(fr, &fr->drawResults[0]); // put clear shader first
}

// draw from multiple threads
void Incoming::drawFrame(FrameResources* fr, int topic, DrawResult* drawResult)
{
    if (topic == 0) {
        engine->shaders.lineShader.addCommandBuffers(fr, drawResult);
        engine->shaders.cubeShader.addCommandBuffers(fr, drawResult);
        if (engine->sound.enabled) {
            engine->sound.Update(camera);
        }
    }
    else if (topic == 1) {
        engine->shaders.pbrShader.addCommandBuffers(fr, drawResult);
    }
}

void Incoming::postFrame(FrameResources* fr)
{
    engine->shaders.endShader.addCommandBuffers(fr, fr->getLatestCommandBufferArray());
}

void Incoming::processImage(FrameResources* fr)
{
    present(fr);
}

bool Incoming::shouldClose()
{
    return shouldStopEngine;
}

void Incoming::handleInput(InputState& inputState)
{
    if (inputState.windowClosed != nullptr) {
        inputState.windowClosed = nullptr;
        shouldStopEngine = true;
    }
    auto key = inputState.key;
    auto action = inputState.action;
    auto mods = inputState.mods;
    // disable F key
    if (inputState.keyEvent) {
        if (key == GLFW_KEY_F && action == GLFW_RELEASE) {
            return;
        }
    }
    AppSupport::handleInput(inputState);
    if (inputState.mouseButtonEvent && inputState.pressedLeft) {
        //Log("SHOOT!" << endl);
        processGunshot = true;
    }
    if (inputState.keyEvent) {
        //Log("key pressed: " << inputState.key << endl);
        const bool press = action != GLFW_RELEASE;
        float alterRadians = 0.1 / 4.0;
        bool shift = mods & GLFW_MOD_SHIFT;
        //handleKeyInputTurnWeapon(shift, mods, key);
        handleKeyInputIntersectTest(shift, mods, key);
    }
}

void Incoming::buildCustomUI()
{
    ImGui::Separator();
    int sizeX = world.getWorldSize().x;
    ImGui::Text("World size [m]: %d * %d", sizeX, sizeX);
    ImGui::Separator();
    double time = ThemedTimer::getInstance()->getLatestTiming(TIMER_PART_GLOBAL_UPDATE);
    ImGui::Text("Terrain vertices total: %lu , ( %lu * %lu)", uiVerticesTotal, uiVerticesSqrt, uiVerticesSqrt);
    ImGui::Separator();
    float resolution = (float)sizeX / (float)uiVerticesSqrt;
    ImGui::Text("Terrain resolution: %f [m]", resolution);
    ImGui::Separator();
};

void Incoming::handleKeyInputTurnWeapon(bool shift, int mods, int key) {
    float alterRadians = 0.1 / 4.0;
    if (key == GLFW_KEY_X) {
        if (shift) {
            r.x -= alterRadians;
        }
        else {
            r.x += alterRadians;
        }
        Log("rot x " << r.x << endl);
    }
    if (key == GLFW_KEY_Y) {
        if (shift) {
            r.y -= alterRadians;
        }
        else {
            r.y += alterRadians;
        }
        Log("rot y " << r.y << endl);
    }
    if (key == GLFW_KEY_Z) {
        if (shift) {
            r.z -= alterRadians;
        }
        else {
            r.z += alterRadians;
        }
        Log("rot z " << r.z << endl);
    }
    if (key == GLFW_KEY_D) {
    }
    if (key == GLFW_KEY_1) {
    }
    if (key == GLFW_KEY_2) {
    }
    if (mods & GLFW_MOD_SHIFT) {
    }
    if (key == GLFW_KEY_SPACE) {
    }

}

void Incoming::handleKeyInputIntersectTest(bool shift, int mods, int key) {
    float step = 0.1 / 12.0;
    vec3 pt = intersectTestModifyStartPoint ? intersectTestLine.start : intersectTestLine.end;
    if (key == GLFW_KEY_X) {
        if (shift) {
            pt.x -= step;
        }
        else {
            pt.x += step;
        }
        Log("pt x " << pt.x << endl);
    }
    if (key == GLFW_KEY_Y) {
        if (shift) {
            pt.y -= step;
        }
        else {
            pt.y += step;
        }
        Log("pt y " << pt.y << endl);
    }
    if (key == GLFW_KEY_Z) {
        if (shift) {
            pt.z -= step;
        }
        else {
            pt.z += step;
        }
        Log("pt z " << pt.z << endl);
    }
    if (key == GLFW_KEY_D) {
    }
    if (key == GLFW_KEY_1) {
        intersectTestModifyStartPoint = true;
        Log("Modify start point" << endl);
    }
    if (key == GLFW_KEY_2) {
        intersectTestModifyStartPoint = false;
        Log("Modify end point" << endl);
    }
    if (mods & GLFW_MOD_SHIFT) {
    }
    if (key == GLFW_KEY_SPACE) {
    }

    if (intersectTestModifyStartPoint) {
        intersectTestLine.start = pt;
    } else {
        intersectTestLine.end = pt;
    }
}

