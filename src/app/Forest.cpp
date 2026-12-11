#include "mainheader.h"
#include "AppSupport.h"
#include "Forest.h"

using namespace std;
using namespace glm;

void Forest::run(ContinuationInfo* cont)
{
    Log("Forest started" << endl);
    {
        AppSupport::setEngine(engine);
        auto& shaders = engine->shaders;
        engine->appname = "Forest";
        // camera initialization
        initCamera(glm::vec3(-0.040809f, 14.445347f, 2.82217f), glm::vec3(5.0f, 14.5f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        Movement mv;
        //camera->setConstantSpeed(mv.fallSpeedMS);
        camera->setConstantSpeed(mv.runSpeedMS);
        //camera->setConstantSpeed(mv.walkSpeedMS);
        // engine configuration
        enableEventsAndModes();
        engine->gameTime.init(GameTime::GAMEDAY_REALTIME);
        engine->files.findAssetFolder("data");
        setHighBackbufferResolution();
        camera->saveProjectionParams(glm::radians(45.0f), engine->getAspect(), 0.01f, 5000.0f);

        // add shaders used in this app
        shaders
            .addShader(shaders.clearShader)
            .addShader(shaders.cubeShader)
            .addShader(shaders.pbrShader)
            .addShader(shaders.lineShader)
            ;
        // init shaders, e.g. one-time uploads before rendering cycle starts go here
        //shaders.pbrShader.setWireframe();
        shaders.initActiveShaders();

        // init app rendering:
        init();
        engine->eventLoop();
    }
    Log("Forest ended" << endl);
}

void Forest::init() {
    engine->sound.init(false);
    engine->textureStore.generateBRDFLUT();
    engine->ui.setRenderFlags(UIRender_FPS | UIRender_CameraPosDir);
    engine->ui.setCameraForTracking(camera);

    engine->objectStore.loadWorldCreatorInstances("forestv5_InstanceInfo.json");
    //engine->objectStore.loadWorldCreatorInstances("ObjectTest_InstanceInfo.json");
    //engine->objectStore.loadWorldCreatorInstances("forest_InstanceInfo.json");
    MeshFlagsCollection meshFlags;
    //meshFlags.setFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER);
    //meshFlags.setFlag(MeshFlags::MESHLET_DEBUG_COLORS);
    //meshFlags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    MStore& mstore = engine->mstore;

    MeshFile* loaded = mstore.loadMesh("forestv2_cmp.glb", "LogoBox", meshFlags);
    //engine->meshStore.loadMesh("forestv2HD_cmp.glb", "LogoBox", meshFlags);
    //engine->meshStore.loadMesh("terrain_forest_small_cmp.glb", "LogoBox", meshFlags);
    //engine->meshStore.loadMesh("ObjectTest_cmp.glb", "LogoBox", meshFlags);
    //engine->meshStore.loadMesh("terrain_forest_cmp.glb", "LogoBox", meshFlags);// alterObjectCoords = true;

    assert(loaded->allMeshes.size() == 1);
    MeshInfoIndex infoIndex = loaded->allMeshes[0].meshIndex;
    terrainMeta = mstore.getMeshMetadata(infoIndex);
    SceneObject* terrainObject = engine->mstore.addObject(infoIndex, glm::vec3(0.0f), meshFlags);
    mat4 baseTransform = mat4(1.0); // use unmodified base transform from gltf
    mstore.prepareGPUModels(terrainObject, baseTransform);

    meshFlags.setFlag(MeshFlags::MESH_TYPE_LOD);
    engine->objectStore.createGroup("group");
    //object = engine->objectStore.addObject("group", "LogoBox", vec3(0.0f, 14.38f * 2.5f, 0.0f));
    //object = engine->objectStore.addObject("group", "LogoBox", vec3(0.0f, 13.3f, 0.0f));

    if (false) {
        engine->meshStore.loadMesh("Grass_C_lod_cmp.glb", "Grass_C", meshFlags);
        engine->meshStore.getMesh("Grass_C")->material.lod_category = LOD_CATEGORY_SMALL_GRASS;

        engine->meshStore.loadMesh("Grass_B_lod_cmp.glb", "Grass_B", meshFlags);
        engine->meshStore.getMesh("Grass_B")->material.lod_category = LOD_CATEGORY_SMALL_GRASS;

        engine->meshStore.loadMesh("DropSeed_C_lod_cmp.glb", "DropSeed_C", meshFlags);
        engine->meshStore.getMesh("DropSeed_C")->material.lod_category = LOD_CATEGORY_SMALL_GRASS;

        engine->meshStore.loadMesh("DropSeed_B_lod_cmp.glb", "DropSeed_B", meshFlags);
        engine->meshStore.getMesh("DropSeed_B")->material.lod_category = LOD_CATEGORY_SMALL_GRASS;

        engine->meshStore.loadMesh("Bush_A_lod_cmp.glb", "Bush_A", meshFlags);
        engine->meshStore.getMesh("Bush_A")->material.lod_category = LOD_CATEGORY_SMALL_GRASS;

        engine->meshStore.loadMesh("Bush_B_lod_cmp.glb", "Bush_A_1", meshFlags);
        engine->meshStore.getMesh("Bush_A_1")->material.lod_category = LOD_CATEGORY_SMALL_GRASS;

        engine->meshStore.loadMesh("Acacia_B_lod_cmp.glb", "Acacia_B", meshFlags);
        engine->meshStore.getMesh("Acacia_B")->material.lod_category = LOD_CATEGORY_GENERAL;

        engine->meshStore.loadMesh("Acacia_A_lod_cmp.glb", "Acacia_A", meshFlags);
        engine->meshStore.getMesh("Acacia_A")->material.lod_category = LOD_CATEGORY_GENERAL;

        engine->meshStore.loadMesh("Rock_B_lod_cmp.glb", "Rock_A", meshFlags);
        engine->meshStore.getMesh("Rock_A")->material.lod_category = LOD_CATEGORY_SIMPLE_STONE;

        engine->meshStore.loadMesh("Rock_C_lod_cmp.glb", "Rock_C", meshFlags);
        engine->meshStore.getMesh("Rock_C")->material.lod_category = LOD_CATEGORY_SIMPLE_STONE;

        engine->meshStore.loadMesh("smallrock_B_lod_cmp.glb", "SmallRock_B", meshFlags);
        engine->meshStore.getMesh("SmallRock_B")->material.lod_category = LOD_CATEGORY_GENERAL;

        engine->meshStore.loadMesh("smallrock_C_lod_cmp.glb", "SmallRock_C", meshFlags);
        engine->meshStore.getMesh("SmallRock_C")->material.lod_category = LOD_CATEGORY_GENERAL;
    } else if (false) {
        engine->meshStore.loadMesh("Acacia_A_lod_cmp.glb", "Acacia_A", meshFlags);
        engine->meshStore.getMesh("Acacia_A")->material.lod_category = LOD_CATEGORY_GENERAL;

        engine->meshStore.loadMesh("Rock_B_lod_cmp.glb", "Rock_A", meshFlags);
        engine->meshStore.getMesh("Rock_A")->material.lod_category = LOD_CATEGORY_SIMPLE_STONE;
        //engine->meshStore.loadMesh("smallrock_B_lod_cmp.glb", "SmallRock_B", meshFlags);
        //engine->meshStore.getMesh("SmallRock_B")->material.lod_category = LOD_CATEGORY_GENERAL;
    } else {
        // new 
        mstore.loadMesh("Acacia_A_lod.glb", "Acacia_A", meshFlags);
        MeshFile* meshFile = mstore.getMeshFileByID("Acacia_A");
        MeshInfoIndex meshIndex = meshFile->mainMeshes[0].meshIndex;
        GPUMeshInfo* gpuMeshInfo = mstore.getGPUMeshInfo(meshIndex);
        GPUMaterial* gpuMaterial = mstore.getGPUMaterial(gpuMeshInfo->material);
        gpuMaterial->lod_category = LOD_CATEGORY_GENERAL;
    }


    //engine->meshStore.loadMesh("box1_cmp.glb", "Flora_1", meshFlags);
    engine->objectStore.createGroup("flora");
    auto wc = engine->objectStore.getWorldCreator();
    //string* limitBiomeName = new string("Acacia_A");
    string* limitBiomeName = nullptr;
    //limitBiomeName = new string("DropSeed_B");
    for (const auto& biomeObject : wc->biomeObjects) {
        if (limitBiomeName != nullptr && biomeObject.Name != *limitBiomeName) {
            continue;
        }
        MeshFile* meshFile = nullptr;

        // check if we have loaded this asset, skip otherwise:
        //MeshInfo* mesh = engine->meshStore.getMesh(biomeObject.Name);
        int index = mstore.findMeshFileIndexByID(biomeObject.Name);
        if (index >= 0) {
            meshFile = mstore.getMeshFileByID(biomeObject.Name);
        }

        if (meshFile == nullptr) {
            Log("WARNING: Skipping biome object " << wc->getPathInstanceName(biomeObject) << " as mesh not loaded" << endl);
            continue;
        }
        const auto& merged = biomeObject.MergedParsedTile;
        if (merged.has_value()) {
            for (const auto& instance : merged->instances) {
                float y = instance.t.y / 1024.0f;
                // check height within margin around 0.017788842

                if (epsilonEqual(y, (float)0.017788842, 0.0000001f)) {
                    static int count = 0;
                    Log("YEAHHHHHHHH! " << ++count << " " << y << endl);
                }

                // position
                ////vec3 pos = vec3(256.0f - instance.t.x, 2.5f * instance.t.y, instance.t.z - 256.0f);
                //vec3 pos = vec3(-1.0f * (instance.t.z - 256.0f), 2.5f * instance.t.y, -1.0f * (256.0f - instance.t.x));
                //pos.x = pos.x * -1.0f + 256;
                //// stretch terrain in y direction
                //float ystretch = (pos.y / 2.5f) - 14.3864f;
                //ystretch *= 10.0f;
                //pos.y = 2.5 * (ystretch + 14.3864f);

                vec3 pos = vec3(instance.t.x, instance.t.y, -instance.t.z);
                //Log("Instance position: " << pos.x << " " << pos.y << " " << pos.z << std::endl);

                // rotation
                // convert quaternion to euler angles:
                vec4 q = vec4(instance.q.x, instance.q.z, instance.q.y, instance.q.w);
                //Log("Instance rotation: " << q.x << " " << q.y << " " << q.z << " " << q.w << std::endl);
                quat quatRotation(q.w, q.x, q.y, q.z); // glm uses
                vec3 rotation = glm::eulerAngles(quatRotation);
                rotation.y -= PI_half; // rotate 180 degrees around y-axis to match GLB orientation

                float angle;
                //MathHelper::getAxisAngleFromQuaternion(quatRotation, rotation, angle);

                MeshInfoIndex meshIndex = meshFile->mainMeshes[0].meshIndex;
                GPUMeshInfo* gpuMeshInfo = mstore.getGPUMeshInfo(meshIndex);
                GPUMaterial* gpuMaterial = mstore.getGPUMaterial(gpuMeshInfo->material);
                SceneObject* object = mstore.addObject(meshIndex, pos, meshFlags);
                mat4 baseTransform = mat4(1.0); // use unmodified base transform from gltf
                object->rot = rotation;

                ////auto obj = engine->objectStore.addObject("flora", biomeObject.Name, pos);
                ////obj->rot() = rotation;
                ////obj->useGpuLod = true;

                //float scale = instance.s.x; // uniform scale
                //obj->scale() = vec3((100000.0f * scale) - 0.5f);
                //obj->scale() = vec3(10.0f * biomeObject.Info.ModelScale * scale);
                //obj->enableDebugGraphics = true;

                // WC instance scale (uniform)
                const float instanceScale = instance.s.x;

                // WC layer ModelScale
                const float modelScale = biomeObject.Info.ModelScale;

                // Determine normalization factor so largest axis becomes 1.0 (if your GLBs are already normalized, this becomes ~1.0)
                BoundingBox meshBB{};
                mstore.getBoundingBox(meshBB, *gpuMeshInfo);
                //mesh->getBoundingBox(meshBB); // local/model-space bounds of the mesh
                const glm::vec3 bbSize = meshBB.max - meshBB.min;
                const float largestAxis = std::max(bbSize.x, std::max(bbSize.y, bbSize.z));
                const float normalizeFactor = (largestAxis > 0.0f) ? (1.0f / largestAxis) : 1.0f;

                // Final uniform scale = normalization * WC ModelScale * per-instance scale
                const float finalScale = normalizeFactor * modelScale * instanceScale;
                //obj->scale() = glm::vec3(finalScale * 1024.0f);
                object->scale = glm::vec3(finalScale * 1024.0f);


                engine->mstore.prepareGPUModels(object, baseTransform);
            }
        }
    }

    Log("INFO: Total objects created: " << engine->objectStore.getSortedList().size() << std::endl);

    //object->enableDebugGraphics = false;
    if (alterObjectCoords) {
        // turn upside down
        //object->rot() = vec3(PI_half, 0.0, 0.0f);
    }
    BoundingBox box;
    mstore.getBoundingBoxWorld(terrainObject, box);
    Log(" object max values: " << box.max.x << " " << box.max.y << " " << box.max.z << std::endl);

    // 2 square km world size
    world.setWorldSize(2048.0f, 382.0f, 2048.0f);
    bool generateCubemaps = true;
    // transform terrain to world size
    //engine->textureStore.loadTexture("nebula.ktx2", "skyboxTexture");
    engine->textureStore.loadTexture("sky.ktx2", "skyboxTexture");
    if (generateCubemaps) {
        // generating cubemaps makes shader debugPrintf failing, so we load pre-generated cubemaps
        engine->textureStore.generateCubemaps("skyboxTexture");
    } else {
        engine->textureStore.loadTexture("irradiance.ktx2", engine->textureStore.IRRADIANCE_TEXTURE_ID);
        engine->textureStore.loadTexture("prefilter.ktx2", engine->textureStore.PREFILTEREDENV_TEXTURE_ID);
    }

    engine->shaders.cubeShader.setSkybox("skyboxTexture");
    engine->shaders.cubeShader.setFarPlane(2000.0f);

    PBRShader::LightSource ls;
    ls.color = vec3(1.0f);
    ls.position = vec3(75.0f, 30.5f, -40.0f);

    GPUFrameParam frameParam;
    engine->shaders.pbrShader.fillStandardFrameParams(frameParam);
    engine->shaders.pbrShader.changeLightSource(frameParam, ls.color, ls.position);
    frameParam.intensity = 10.0f; // adjust sun light intensity
    engine->shaders.pbrShader.setFrameParam(frameParam, 0);
    //engine->mstore.debugStationaryModels();

    engine->shaders.pbrShader.changeLightSource(ls.color, ls.position);
    engine->shaders.pbrShader.initialUpload(true);

    gatherUIDetails();

    // window creation
    prepareWindowOutput("Forest");
    engine->presentation.startUI();

    // load and play music
    engine->sound.openSoundFile(Sound::SHADED_PATH_JINGLE_FILE, Sound::SHADED_PATH_JINGLE);
    engine->sound.playSound(Sound::SHADED_PATH_JINGLE, SoundCategory::MUSIC);
    engine->sound.openSoundFile("loading_music.ogg", "BACKGROUND_MUSIC", true);
    engine->sound.playSound("BACKGROUND_MUSIC", SoundCategory::MUSIC, 0.2f, 5000);

    vector<LineDef> lines;
    engine->shaders.lineShader.addZeroCross(lines);
    engine->shaders.lineShader.addFixedGlobalLines(lines);
    engine->shaders.lineShader.uploadFixedGlobalLines();
}

void Forest::mainThreadHook()
{
}

// prepare drawing, guaranteed single thread
void Forest::prepareFrame(FrameResources* fr)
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

    if (spinningBox == false && seconds > 4.0f) {
        spinningBox = true; // start spinning the logo after 4s
        spinTimeSeconds = seconds;
    }
    if (seconds > 20.0f) {
        //object->enabled = false;
    }
    engine->shaders.lineShader.clearLocalLines(tr);
    engine->mstore.debugGraphics(tr, true, false, false, false);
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
    //pubo.baseColor = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);

    // be sure to add cam pos to UBO for PBR shader!!!
    applyViewProjection(pubo.view, pubo.proj, pubo2.view, pubo2.proj, &pubo.camPos, &pubo2.camPos);
    //Log("Camera position: " << pubo.camPos.x << " " << pubo.camPos.y << " " << pubo.camPos.z << endl); // Camera position: -0.0386716 0.2 0.51695

    engine->shaders.pbrShader.uploadToGPU(tr, pubo, pubo2);

    // we only need to update dynamic model UBOs for first few frames, afterwards they remain static
    if (false && tr.frameNum < 4) {
        for (auto& wo : engine->objectStore.getSortedList()) {
            //Log(" adapt object " << obj.get()->objectNum << endl);
            //WorldObject *wo = obj.get();
            PBRShader::DynamicModelUBO* buf = engine->objectStore.startWorking(tr, wo);
            //PBRShader::DynamicModelUBO* buf = engine->shaders.pbrShader.getAccessToModel(tr, wo->objectNum);
            // standard model matrix
            mat4 modeltransform;
            wo->calculateStandardModelTransform(modeltransform);
            buf->model = modeltransform;
            buf->params[0].intensity = 2.0f; // adjust sun light intensity
            //if (wo->objectNum == 1) {
            //    Log(" object 1 pos: " << wo->pos().x << " " << wo->pos().y << " " << wo->pos().z << endl);
            //    Log("   bb in buf: " << buf->boundingBox.min.x << " " << buf->boundingBox.min.y << " " << buf->boundingBox.min.z << " - "
            //        << buf->boundingBox.max.x << " " << buf->boundingBox.max.y << " " << buf->boundingBox.max.z << endl);
            //}
            //buf->boundingBox = wo->perFrameBB;

            //if (!object->enabled)   buf->disableRendering();
            if (wo->enableDebugGraphics) engine->meshStore.debugGraphics(wo, tr, modeltransform, true, false, false, false);
            engine->objectStore.stopWorking(tr, wo);
            // debug info for one obect:
            UINT debugObject = 42;
            if (wo->objectNum == debugObject) {
                wo->prettyPrint();
            }
        }
        engine->shaders.pbrShader.copyStagingDynamicUBO(tr);
    }

    // lines
    engine->shaders.lineShader.prepareAddLines(tr);
    LineShader::UniformBufferObject lubo{};
    LineShader::UniformBufferObject lubo2{};
    lubo.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
    lubo2.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
    applyViewProjection(lubo.view, lubo.proj, lubo2.view, lubo2.proj);
    engine->shaders.lineShader.uploadToGPU(tr, lubo, lubo2);

    postUpdatePerFrame(tr);
    engine->shaders.clearShader.addCommandBuffers(fr, &fr->drawResults[0]); // put clear shader first
}

// draw from multiple threads
void Forest::drawFrame(FrameResources* fr, int topic, DrawResult* drawResult)
{
    if (topic == 0) {
        //engine->shaders.lineShader.addCommandBuffers(fr, drawResult);
        engine->shaders.cubeShader.addCommandBuffers(fr, drawResult);
        if (engine->sound.enabled) {
            engine->sound.Update(camera);
        }
        // draw lines
        engine->shaders.lineShader.addCommandBuffers(fr, drawResult);
    }
    else if (topic == 1) {
        engine->shaders.pbrShader.addCommandBuffers(fr, drawResult);
        //Log("Forest::drawFrame: PBR shader command buffers added" << endl);
    }
}

void Forest::postFrame(FrameResources* fr)
{
    engine->shaders.endShader.addCommandBuffers(fr, fr->getLatestCommandBufferArray());
}

void Forest::processImage(FrameResources* fr)
{
    present(fr);
}

bool Forest::shouldClose()
{
    return shouldStopEngine;
}

void Forest::handleInput(InputState& inputState)
{
    if (inputState.windowClosed != nullptr) {
        inputState.windowClosed = nullptr;
        shouldStopEngine = true;
    }
    auto key = inputState.key;
    auto action = inputState.action;
    auto mods = inputState.mods;
    // spacebar to stop animation
    if (inputState.keyEvent) {
        if (key == GLFW_KEY_SPACE && action == GLFW_RELEASE) {
            doRotation = !doRotation;
        }
    }
    AppSupport::handleInput(inputState);
}

void Forest::buildCustomUI() {
    ImGui::Text("Total Objects: %d", totalObjects);
    if (ImGui::CollapsingHeader("Details", ImGuiTreeNodeFlags_None))
    {
        for ( auto& d : details) {
            //ImGui::Checkbox((d.name + " (" + to_string(d.count) + ")").c_str(), &d.enabled);
            ImGui::Text("%s: %d", d.name.c_str(), d.count);
        }
    }

}

void Forest::gatherUIDetails()
{
    details.clear();
    totalObjects = 0;
    for (const auto& biomeObject : engine->objectStore.getWorldCreator()->biomeObjects) {
        MeshInfo* mesh = engine->meshStore.getMesh(biomeObject.Name);
        if (mesh == nullptr) {
            continue;
        }
        const auto& merged = biomeObject.MergedParsedTile;
        if (merged.has_value()) {
            int count = merged->instances.size();
            totalObjects += count;
            Details d;
            d.name = biomeObject.Name;
            d.count = count;
            details.push_back(d);
        }
    }
}