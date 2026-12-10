#include "mainheader.h"
#include "AppSupport.h"
#include "Loader.h"

using namespace std;
using namespace glm;

void Loader::run(ContinuationInfo* cont)
{
    Log("Loader started" << endl);
    {
        AppSupport::setEngine(engine);
        auto& shaders = engine->shaders;
        engine->appname = "Loader";
        // camera initialization
        //initCamera(glm::vec3([-0.0386716 0.57298 1.71695]), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        //initCamera(glm::vec3(-0.0386716f, 0.5f, 1.71695f), glm::vec3(0.0f, 0.5f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        //initCamera(glm::vec3(-0.0386716f, 0.2f, 0.51695f), glm::vec3(0.0f, 0.5f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        //initCamera(glm::vec3(-2.10783f, 0.56567f, -0.129275f), glm::vec3(0.0f, 0.5f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        // dolphin debug:
        //initCamera(glm::vec3(-0.204694f, 0.198027f, 0.220922f), glm::vec3(0.0f, 0.5f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        // camera for damaged helmet video recording:
        //vec3 cameraPosition(-0.640809f, - 0.445347f, 2.82217f);
        // camera for acacia tree: -5.60122 5.41301 50.4716 
        vec3 cameraPosition(1.60122f, 5.41301f, 16.4716f);
        initCamera(cameraPosition, glm::vec3(0.0f, 0.5f, -1.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        Movement mv;
        //camera->setConstantSpeed(mv.fallSpeedMS);
        camera->setConstantSpeed(mv.runSpeedMS*8);
        //camera->setConstantSpeed(mv.walkSpeedMS);

        // engine configuration
        enableEventsAndModes();
        engine->gameTime.init(GameTime::GAMEDAY_REALTIME);
        if (runWithStandardAssets) {
            engine->files.findAssetFolder("test_samples");
        } else {
            engine->files.findAssetFolder("data");
        }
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
    Log("Loader ended" << endl);
}

void Loader::init() {
    engine->sound.init(false);

    engine->textureStore.generateBRDFLUT();

    MeshFlagsCollection meshFlags;
    //meshFlags.setFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER);
    //meshFlags.setFlag(MeshFlags::MESHLET_DEBUG_COLORS);
    //meshFlags.setFlag(MeshFlags::MESHLET_GENERATE);
    //engine->meshStore.loadMesh("loadingbox_cmp.glb", "LogoBox", MeshFlagsCollection(MeshFlags::MESH_TYPE_NO_TEXTURES));
    //engine->meshStore.loadMesh("loadingbox_cmp.glb", "LogoBox"); //useGpuLod = false;
    
    //engine->meshStore.loadMesh("granite_rock_lod_cmp.glb", "LogoBox", meshFlags); useGpuLod = true;
    //engine->meshStore.loadMesh("granite_rock_auto_lod_cmp.glb", "LogoBox", meshFlags); alterObjectCoords = true;
    //engine->meshStore.loadMesh("granite_rock_06_cmp.glb", "LogoBox", meshFlags); alterObjectCoords = true;
    //engine->meshStore.loadMesh("DamagedHelmet.glb", "LogoBox", meshFlags); alterObjectCoords = false; useGpuLod = false;
    //engine->meshStore.loadMesh("DamagedHelmet_cmp.glb", "LogoBox", MeshFlagsCollection(MeshFlags::MESHLET_DEBUG_COLORS)); alterObjectCoords = true;  useDefaultNormalLineLength = false;
    //engine->meshStore.loadMesh("DamagedHelmet_cmp.glb", "LogoBox"); alterObjectCoords = true;  useDefaultNormalLineLength = false;

    //engine->meshStore.loadMesh("WaterBottle_cmp.glb", "LogoBox"); alterObjectCoords = false;
    //engine->meshStore.loadMesh("mirror_cmp.glb", "LogoBox"); alterObjectCoords = false;
    //engine->meshStore.loadMesh("SimpleMaterial.gltf", "LogoBox");
    //engine->meshStore.loadMesh("desert3_cmp.glb", "LogoBox"); alterObjectCoords = false;
    //engine->meshStore.loadMesh("desert_cmp.glb", "LogoBox"); alterObjectCoords = false;
    //engine->meshStore.loadMesh("output.glb", "LogoBox"); alterObjectCoords = false;
    //engine->meshStore.loadMesh("cc_facial_exp_cmp.glb", "LogoBox"); alterObjectCoords = false;

    //engine->meshStore.loadMesh("delfini6.glb", "LogoBox", MeshFlagsCollection(MeshFlags::MESH_TYPE_NO_TEXTURES)); alterObjectCoords = false;
    //engine->meshStore.loadMesh("delfini6.glb", "LogoBox", MeshFlagsCollection(MeshFlags::MESHLET_DEBUG_COLORS)); alterObjectCoords = false;
    //engine->meshStore.loadMesh("delfini6.glb", "LogoBox"); alterObjectCoords = false;

    //engine->meshStore.loadMesh("delfini6.glb", "LogoBox"); alterObjectCoords = false;
    //engine->meshStore.loadMesh("delfini7.glb", "LogoBox", MeshFlagsCollection(MeshFlags::MESHLET_DEBUG_COLORS)); alterObjectCoords = false;
    //engine->meshStore.loadMesh("delfini7.glb", "LogoBox"); alterObjectCoords = false;

    // Acacia_B_cmp.glb
    //engine->meshStore.loadMeshLod("Acacia_B_lod_cmp.glb", "LogoBox", meshFlags); useGpuLod = true;
    //engine->meshStore.loadMeshLod("Acacia_B_cmp.glb", "LogoBox", meshFlags);

    meshFlags.setFlag(MeshFlags::MESH_TYPE_FLIP_WINDING_ORDER);
    meshFlags.setFlag(MeshFlags::MESHLET_DEBUG_COLORS);
    // we don't have meshlet file for test meshes - regenrate the meshlet data:
    meshFlags.setFlag(MeshFlags::MESHLET_GENERATE);
    //engine->meshStore.loadMeshCylinder("LogoBox", meshFlags, engine->textureStore.BRDFLUT_TEXTURE_ID, true); alterObjectCoords = false;
    //engine->meshStore.loadMeshGrid("LogoBox", meshFlags, engine->textureStore.BRDFLUT_TEXTURE_ID); alterObjectCoords = false;

    if (false) {
        engine->objectStore.createGroup("group");
        //object = engine->objectStore.addObject("group", "LogoBox", vec3(-0.5f, -1.0f, -1.0f));
        object = engine->objectStore.addObject("group", "LogoBox", vec3(-0.2f, 0.2f, 0.2f));
        //object = engine->objectStore.addObject("group", "LogoBox.2", vec3(-0.2f, 0.2f, 0.2f)); // cc_facial body legs

        //engine->meshStore.loadMesh("DamagedHelmet_cmp.glb", "newid");
        //engine->objectStore.addObject("group", "newid", vec3(+0.5f, 0.2f, 0.2f));

        object->enableDebugGraphics = false;
        if (alterObjectCoords) {
            // turn upside down
            object->rot() = vec3(PI_half, 0.0, 0.0f);
        }
        BoundingBox box;
        object->getBoundingBoxWorld(box, mat4(1.0f));
        Log(" object max values: " << box.max.x << " " << box.max.y << " " << box.max.z << std::endl);
        if (true) {
            // scale to have 1m cube diameter for LOD 0 object:
            //float diameter = length(box.max - box.min);
            //float scale = 1.732f / diameter;
            float scale = 1.0f;
            object->scale() = vec3(scale);
            object->enabled = true;
            object->useGpuLod = useGpuLod;
            object->enableDebugGraphics = false;
        }
    }

    // use new mstore:
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    MStore& mstore = engine->mstore;
    //mstore.loadMeshCylinder("Mesh", flags);
    //mstore.loadMesh("multiple_objects.gltf", "Mesh", flags);
    //engine->mstore.loadMesh("tree_primitives.gltf", "Mesh", flags);
    //engine->mstore.loadMesh("cube_single.gltf", "SingleMesh", flags);
    //engine->mstore.loadMesh("DamagedHelmet_cmp.glb", "SingleMesh", flags);
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    //engine->mstore.loadMesh("test_multi_prim_lod.gltf", "Mesh", flags);
    //engine->mstore.loadMesh("tree_lod_primitives.gltf", "Mesh", flags);
    engine->mstore.loadMesh("Acacia_A_lod.glb", "Mesh", flags);
    int meshNum = 0;
    MeshFile* loaded = mstore.getMeshFileByID("Mesh"); // ensure we can retrieve the mesh file by ID
    //MeshInfoIndex meshIndex = loaded->byName("Sphere").meshIndex;
    MeshInfoIndex meshIndex = loaded->mainMeshes[meshNum].meshIndex;
    auto meshInfo = mstore.getGPUMeshInfo(meshIndex);
    const auto meshMetadata = mstore.getMeshMetadata(meshIndex);
    Log("Loaded from mesh file: " << loaded->id << ", mesh index: " << loaded->allMeshes[meshNum].meshIndex.asSize() << ", global mesh index: " << static_cast<uint32_t>(meshInfo->index) << ", material index: " << meshInfo->material.asSize() << std::endl);
    Log("Mesh metadata: vertices " << meshMetadata->vertices.size() << " indices: " << meshMetadata->indices.size() << std::endl);
    Log("Mesh meshlets: " << meshMetadata->meshletsForMesh.meshlets.size() << std::endl);

    // test GPUMeshInfo fields: (inaccessible, debug test in mstore...)
    //meshInfo->meshletOffset = 42;

    // add mesh vertices to line shader for debug display:
    vector<LineDef> lines;
    //Util::drawMeshAsLines(lines, meshMetadata->vertices, meshMetadata->indices, Colors::Yellow);

    // setting the material lod_category is not enough without updating the GPU material buffer
    //GPUMaterial* mat = engine->mstore.getGPUMaterial(meshInfo->material);
    //mat->lod_category = LOD_CATEGORY_SMALL_GRASS;

    SceneObject* object = engine->mstore.addObject(meshInfo->index, vec3(0.0f, 0.0f, 0.0f), flags, LOD_CATEGORY_GENERAL);
    //SceneObject* object2 = engine->mstore.addObject(meshInfo->index, vec3(20.1f, 0.2f, 0.3f));
    // disable first object:
    //object->flags.setFlag(MeshFlags::RENDER_DISABLE);

    if (alterObjectCoords) {
        // turn upside down
        object->rot = vec3(PI_half, 0.0, 0.0f);
    }
    object->scale = vec3(1.0f);
    //object->pos = vec3(object->pos.x-3, object->pos.y, object->pos.z);
    //object2->flags.setFlag(MeshFlags::MESHLET_DEBUG_COLORS);
    mat4 baseTransform = mat4(1.0); // use unmodified base transform from gltf
    GPUModel* gpuModel = engine->mstore.getGPUModel(object);
    //GPUModel* gpuModel2 = engine->mstore.getGPUModel(object2->index);
    //gpuModel2->material_lod_category = 42;

    mstore.updateMovingModelParams(object);
    engine->mstore.prepareGPUModels(object, baseTransform);
    //object2->prepareGPUModel(gpuModel2, baseTransform);

    // debug info material:
    Util::debugMaterial(&engine->mstore, meshInfo->material);

    GPUMeshInfo* gpuMeshInfo = engine->mstore.getGPUMeshInfo(gpuModel->meshNumber);


    // 2 square km world size
    world.setWorldSize(2048.0f, 382.0f, 2048.0f);
    // Grid with 1m squares, floor on -10m, ceiling on 372m

    // load skybox cube texture and generate cubemaps
    //engine->textureStore.loadTexture("nebula.ktx2", "skyboxTexture");
    if (runWithStandardAssets) {
        engine->textureStore.loadTexture("debug_arrows.ktx2", "skyboxTexture");
    }
    else {
        engine->textureStore.loadTexture("sky.ktx2", "skyboxTexture");
    }
    //engine->textureStore.loadTexture("papermill.ktx2", "skyboxTexture");
    //engine->textureStore.loadTexture("arches_pinetree_high.ktx2", "skyboxTexture");
    // generating cubemaps makes shader debugPrintf failing, so we load pre-generated cubemaps
    //engine->textureStore.generateCubemaps("skyboxTexture");
    engine->textureStore.loadTexture("irradiance.ktx2", engine->textureStore.IRRADIANCE_TEXTURE_ID);
    engine->textureStore.loadTexture("prefilter.ktx2", engine->textureStore.PREFILTEREDENV_TEXTURE_ID);

    if (secondTestObject) {
        engine->meshStore.loadMesh("loadingbox_cmp.glb", "LogoBox2");
        WorldObject* o2 = engine->objectStore.addObject("group", "LogoBox2", vec3(-10.2f, 0.2f, 0.2f));
        o2->enabled = true;
        o2->useGpuLod = false;
        o2->enableDebugGraphics = true;

        engine->meshStore.loadMesh("Acacia_B_lod_cmp.glb", "Tree3");
        o2 = engine->objectStore.addObject("group", "Tree3", vec3(-12.2f, 0.2f, -4.2f));
        //o2 = engine->objectStore.addObject("group", "LogoBox", vec3(-32.2f, 0.5f, -40.2f));
        o2->enabled = true;
        o2->useGpuLod = true;
        o2->enableDebugGraphics = false;
    }

    engine->shaders.cubeShader.setSkybox("skyboxTexture");
    engine->shaders.cubeShader.setFarPlane(2000.0f);

    PBRShader::LightSource ls;
    ls.color = vec3(1.0f);
    ls.position = vec3(75.0f, 0.5f, -20.0f);

    // new
    GPUFrameParam frameParam;
    engine->shaders.pbrShader.fillStandardFrameParams(frameParam);
    engine->shaders.pbrShader.changeLightSource(frameParam, ls.color, ls.position);
    frameParam.intensity = 1.0f; // adjust sun light intensity
    engine->shaders.pbrShader.setFrameParam(frameParam, 0);
    engine->mstore.debugStationaryModels();

    // old
    engine->shaders.pbrShader.changeLightSource(ls.color, ls.position);
    engine->shaders.pbrShader.initialUpload(true);
    engine->util.logGPUStructuresMarkdown("gpu_structures_report.md");

    // window creation
    prepareWindowOutput("Loader");
    engine->presentation.startUI();

    // load and play music
    engine->sound.openSoundFile(Sound::SHADED_PATH_JINGLE_FILE, Sound::SHADED_PATH_JINGLE);
    engine->sound.playSound(Sound::SHADED_PATH_JINGLE, SoundCategory::MUSIC);
    engine->sound.openSoundFile("loading_music.ogg", "BACKGROUND_MUSIC", true);
    engine->sound.playSound("BACKGROUND_MUSIC", SoundCategory::MUSIC, 0.2f, 5000);

    // uncomment next block to enable zero cross display
    //LineShader::addZeroCross(lines);
    engine->shaders.lineShader.addFixedGlobalLines(lines);
    engine->shaders.lineShader.uploadFixedGlobalLines();
}

void Loader::mainThreadHook()
{
}

// prepare drawing, guaranteed single thread
void Loader::prepareFrame(FrameResources* fr)
{
    FrameResources& tr = *fr;
    double seconds = engine->gameTime.getTimeSeconds();
    if ((old_seconds > 0.0f && old_seconds == seconds) || old_seconds > seconds) {
        Error("APP TIME ERROR - should not happen");
        return;
    }
    double deltaSeconds = seconds - old_seconds;

    Movement mv;
    //camera->setConstantSpeed(mv.fallSpeedMS);
    updateCameraPositioners(deltaSeconds);
    old_seconds = seconds;

    if (spinningBox == false && seconds > 18.0f) {
        spinningBox = true; // start spinning the logo after 8s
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
    // change individual objects position:
    //auto grp = engine->objectStore.getGroup("knife_group");
    vector<LineDef> boundingBoxes;
    if (false) {
        for (auto& wo : engine->objectStore.getSortedList()) {
            //Log(" adapt object " << obj.get()->objectNum << endl);
            //WorldObject *wo = obj.get();
            //PBRShader::DynamicModelUBO* buf = engine->shaders.pbrShader.getAccessToModel(tr, wo->objectNum);
            PBRShader::DynamicModelUBO* buf = engine->objectStore.startWorking(tr, wo);
            if (spinningBox) {
                // Define a constant rotation speed (radians per second)
                double rotationSpeed = glm::radians(5.0f);
                if (!alterObjectCoords) {
                    rotationSpeed = glm::radians(15.0f);
                }

                // Calculate the rotation angle based on the elapsed time
                //float rotationAngle = rotationSpeed * (seconds - spinTimeSeconds);
                float rotationAngle = rotationSpeed * deltaSeconds;

                // Apply the rotation to the modeltransform matrix
                if (doRotation) {
                    //modeltransform = glm::rotate(wo->mesh->baseTransform, -rotationAngle, glm::vec3(0.0f, 1.0f, 0.0f));
                    //if (alterObjectCoords) {
                    //    modeltransform = glm::rotate(wo->mesh->baseTransform, -rotationAngle, glm::vec3(0.0f, 0.0f, 1.0f));
                    //}
                    object->rot().y += rotationAngle;
                }
            }
            // standard model matrix
            mat4 modeltransform;
            wo->calculateStandardModelTransform(modeltransform);
            buf->model = modeltransform;
            buf->params[0].intensity = 7.0f; // adjust sun light intensity
            if (!wo->enabled)   buf->disableRendering();

            // log object distance to camera
            //float distanceToCamera = glm::length(pos - pubo.camPos);
            //Log(" Object " << wo->objectNum << " distance to camera: " << distanceToCamera << endl);

            //buf->material.specularFactor = vec4(30.0f);
            //buf->material.workflow = 1.3f;
            //buf->material.baseColorTextureSet = 4;
            //buf->flags |= 0x1; // set flag for dicard rendering

            //engine->meshStore.debugRenderMeshlet(wo, tr, modeltransform);
            //engine->meshStore.debugRenderMeshletFromBuffers(wo, tr, modeltransform, 185);
            //engine->meshStore.debugRenderMeshletFromBuffers(wo, tr, modeltransform);

            if (useDefaultNormalLineLength) {
                //engine->meshStore.debugGraphics(wo, tr, modeltransform);
            }
            else {
                //engine->meshStore.debugGraphics(wo, tr, modeltransform, true, false, false);
            }
            if (wo->enableDebugGraphics) engine->meshStore.debugGraphics(wo, tr, modeltransform, true, true, false, true);
            engine->objectStore.stopWorking(tr, wo);
        }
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
    //camera->log();
    engine->shaders.clearShader.addCommandBuffers(fr, &fr->drawResults[0]); // put clear shader first
}

// draw from multiple threads
void Loader::drawFrame(FrameResources* fr, int topic, DrawResult* drawResult)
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
        //Log("Loader::drawFrame: PBR shader command buffers added" << endl);
    }
}

void Loader::postFrame(FrameResources* fr)
{
    engine->shaders.endShader.addCommandBuffers(fr, fr->getLatestCommandBufferArray());
}

void Loader::processImage(FrameResources* fr)
{
    present(fr);
}

bool Loader::shouldClose()
{
    return shouldStopEngine;
}

void Loader::handleInput(InputState& inputState)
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