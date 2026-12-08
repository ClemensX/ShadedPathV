#include "mainheader.h"
#include "AppSupport.h"
#include "LODEditor.h"
#include "LODEditorObjectSelection.h"
#include <random>

using namespace std;
using namespace glm;

LODEditorDisplayParams::LODEditorDisplayParams()
{
    for (const LodCategoryDef& category : LOD_CATEGORIES) {
        LODEditorLodDefinition definition{ category.id, string(category.name), nullopt };
        for (const LodEntry& entry : LOD_ENTRIES) {
            if (entry.category == category.id) {
                definition.distances = entry;
                break;
            }
        }
        lodDefinitions.push_back(std::move(definition));
    }
}

void LODEditor::run(ContinuationInfo* cont)
{
    Log("LODEditor started" << endl);
    {
        AppSupport::setEngine(engine);
        auto& shaders = engine->shaders;
        engine->appname = "LODEditor";
        // camera initialization
        initCamera(vec3(0, 0, 10), vec3(0.0f, 0.0f, -10.0f), vec3(0.0f, 1.0f, 0.0f));
        // camera initialization, like gltf sample viewer
        //initCamera(vec3(-0.1f, -0.5f, -2.6f), vec3(0.08f, 0.16f, 0.98f), vec3(0.0f, 1.0f, 0.0f));
        Movement mv;
        //camera->setConstantSpeed(mv.runSpeedMS * 8);
        camera->setConstantSpeed(mv.runSpeedMS);
        // engine configuration
        enableEventsAndModes();
        engine->gameTime.init(GameTime::GAMEDAY_REALTIME);

        // uncomment to use test_samples folder instead of regular asset folder
        assetFolderName = "test_samples";
        
        engine->files.findAssetFolder(assetFolderName);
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
        shaders.initActiveShaders();
        // init app rendering:
        init();
        engine->eventLoop();
    }
    Log("LODEditor ended" << endl);
}

void LODEditor::init()
{
    engine->textureStore.generateBRDFLUT();

    // 2 square km world size
    world.setWorldSize(2048.0f, 382.0f, 2048.0f);
    // Grid with 1m squares, floor on -10m, ceiling on 372m

    ls.color = vec3(1.0f);
    ls.position = vec3(75.0f, 90.5f, -20.0f);

    // new
    //engine->shaders.pbrShader.fillStandardFrameParams(frameParam);
    engine->shaders.pbrShader.changeLightSource(frameParam, ls.color, ls.position);
    frameParam.intensity = 1.0f; // adjust sun light intensity
    engine->shaders.pbrShader.setFrameParam(frameParam, 0);

    // old
    engine->shaders.pbrShader.changeLightSource(ls.color, ls.position);
    engine->shaders.pbrShader.initialUpload(true);

    // window creation
    prepareWindowOutput("LOD Editor");
    engine->presentation.startUI();

    // uncomment next block to enable zero cross display
    //LineShader::addZeroCross(lines);

    //engine->shaders.lineShader.addFixedGlobalLines(lines);
    engine->shaders.lineShader.uploadFixedGlobalLines();
}

void LODEditor::mainThreadHook()
{
}

void LODEditor::prepareFrame(FrameResources* fr)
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

    // check for UI actions:
    if (displayParams.loadNewEnvCube) {
        displayParams.loadNewEnvCube = false;
        loadNewEnvCube(displayParams.newEnvCubeFileName);
    }
    if (displayParams.loadNewMeshFile) {
        displayParams.loadNewMeshFile = false;
        loadNewMeshFile(displayParams.newMeshFileName);
    }
    if (displayParams.requestedLodMesh) {
        const MeshInfoIndex mesh = *displayParams.requestedLodMesh;
        displayParams.requestedLodMesh.reset();
        selectLodObject(displayParams.requestedLodFile, mesh);
    }
    if (displayParams.lodObject != nullptr && displayParams.lodObjectKey) {
        const auto selected = displayParams.lodObjectCategories.find(*displayParams.lodObjectKey);
        const LodEntry* definition = nullptr;
        optional<int> category;
        if (selected != displayParams.lodObjectCategories.end() && selected->second < displayParams.lodDefinitions.size()) {
            const auto& assigned = displayParams.lodDefinitions[selected->second];
            category = assigned.id;
            if (assigned.distances) definition = &*assigned.distances;
        }
        auto& memory = engine->globalRendering.gpuMemory;
        const auto gpuCategory = updateLodEditorGpuCategory(engine->mstore, memory, *displayParams.lodObject,
            displayParams.lodObjectMeshes, category);
        if (!displayParams.simulateLod && !gpuCategory.error.empty()) {
            displayParams.simulateLod = true;
            ErrorTimed(gpuCategory.error + " Switched to simulation.");
        }
        auto result = updateLodEditorSimulation(engine->mstore, memory, *displayParams.lodObject,
            displayParams.lodObjectMeshes, definition, camera->getPosition(), displayParams.simulateLod);
        displayParams.lodPrimitiveResults = std::move(result.primitives);
        displayParams.lodSimulationError = std::move(result.error);
        if (gpuCategory.changed || result.changed) memory.flushBuffer(BufferType::ModelsMoving);
    }
    if (displayParams.showSunBeams && !displayParams.sunBeamsInitialized) {
        displayParams.sunBeamsInitialized = true;
        initSunRays();
    }

    if (displayParams.showSunBeams) {
        advanceSunRays(deltaSeconds, sunRayBox);
    }

    engine->shaders.lineShader.clearLocalLines(tr);

    engine->mstore.debugGraphics(tr, displayParams.showBoundingBoxes, displayParams.showMeshVertices, displayParams.showNormals, displayParams.showMeshletBoundingBoxes,
        displayParams.meshVertexColor, displayParams.normalColor, displayParams.boundingBoxColor, displayParams.normalLineLength);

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

    // lines
    LineShader::UniformBufferObject lubo{};
    LineShader::UniformBufferObject lubo2{};
    lubo.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
    lubo2.model = glm::mat4(1.0f); // identity matrix, empty parameter list is EMPTY matrix (all 0)!!
    applyViewProjection(lubo.view, lubo.proj, lubo2.view, lubo2.proj);
    // dynamic lines:
    if (displayParams.showSunBeams && !sunRays.empty()) {
        engine->shaders.lineShader.addOneTime(sunRays, tr);
    }
    engine->shaders.lineShader.prepareAddLines(tr);
    engine->shaders.lineShader.uploadToGPU(tr, lubo, lubo2);

    postUpdatePerFrame(tr);
    //camera->log();
    engine->shaders.clearShader.addCommandBuffers(fr, &fr->drawResults[0]); // put clear shader first
}

// draw from multiple threads
void LODEditor::drawFrame(FrameResources* fr, int topic, DrawResult* drawResult)
{
    if (topic == 0) {
        engine->shaders.cubeShader.addCommandBuffers(fr, drawResult);
        engine->shaders.lineShader.addCommandBuffers(fr, drawResult);
        engine->shaders.pbrShader.addCommandBuffers(fr, drawResult);
    }
}

void LODEditor::postFrame(FrameResources* fr)
{
    engine->shaders.endShader.addCommandBuffers(fr, fr->getLatestCommandBufferArray());
}

void LODEditor::processImage(FrameResources* fr)
{
    present(fr);
}

bool LODEditor::shouldClose()
{
    return shouldStopEngine;
}

void LODEditor::handleInput(InputState& inputState)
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
            //doRotation = !doRotation;
        }
    }
    AppSupport::handleInput(inputState);
}

void LODEditor::buildCustomUI() {
    if (!displayParams.statusError.empty()) {
        if (ImGui::GetTime() < displayParams.statusErrorUntil) {
            ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f),
                "%s", displayParams.statusError.c_str());
        }
        else {
            displayParams.statusError.clear();
        }
    }
    if (ImGui::Button("Environment Cube Settings")) {
        displayParams.showEnvCubeDialog = true;
        ImGui::OpenPopup("EnvCubeSettings");
    }
    if (ImGui::BeginPopupModal("EnvCubeSettings", &displayParams.showEnvCubeDialog)) {
        // load file list from data folder
        engine->files.findAssetFolder(assetFolderName); // maybe let the user change asset folder name?
        filesystem::path textureFolder = engine->files.getAssetFolderPath() / engine->files.TEXTURE_PATH;
        //displayParams.filePattern = ".ktx2";
        displayParams.filePattern = "";
        displayParams.files = Util::getFilesMatchingPattern(textureFolder, displayParams.filePattern);
        ImGui::Text("Data folder: %s", textureFolder.string().c_str());
        ImGui::Text("Choose a file:");
        ImGui::Separator();

        for (int i = 0; i < displayParams.files.size(); ++i) {
            if (ImGui::Selectable(displayParams.files[i].c_str(), displayParams.selectedLine == i)) {
                displayParams.selectedLine = i;
                displayParams.showEnvCubeDialog = false; // Close after selection
                displayParams.loadNewEnvCube = true;
                displayParams.newEnvCubeFileName = (textureFolder / displayParams.files[i]).string();
                ImGui::CloseCurrentPopup();
            }
        }

        if (ImGui::Button("Cancel")) {
            displayParams.showEnvCubeDialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_None))
    {
        auto p = camera->getPosition();
        auto l = camera->getLookAt();
        ImGui::Separator();
        ImGui::Text("Camera Position: (%.1f,%.1f,%.1f)", p.x, p.y, p.z);
        ImGui::Text("Camera Direction: (%.2f,%.2f,%.2f)", l.x, l.y, l.z);
    }
    ImGui::Separator();
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing();

    if (ImGui::CollapsingHeader("Object Pos/Rot/Scale", ImGuiTreeNodeFlags_None)) {
        SceneObject* object = displayParams.lodObject;
        if (object == nullptr) {
            ImGui::TextUnformatted("Select a LOD object to edit its transform.");
        }
        else {
            bool changed = ImGui::DragFloat3("Position##lodObject", &object->pos.x, 0.01f);
            changed |= ImGui::DragFloat3("Rotation##lodObject", &object->rot.x, 0.01f);
            float scale = object->scale.x;
            if (ImGui::DragFloat("Scale##lodObject", &scale, 0.01f, 0.001f, 1000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp)) {
                object->scale = vec3(scale);
                changed = true;
            }
            if (changed) {
                auto& memory = engine->globalRendering.gpuMemory;
                updateLodEditorObjectTransform(engine->mstore, memory, *object);
                memory.flushBuffer(BufferType::ModelsMoving);
                memory.flushBuffer(BufferType::ModelsParam);
            }
        }
    }

    if (ImGui::CollapsingHeader("LOD", ImGuiTreeNodeFlags_None)) {
        vector<size_t> sortedLodDefinitions;
        for (size_t i = 0; i < displayParams.lodDefinitions.size(); ++i) {
            sortedLodDefinitions.push_back(i);
        }
        const auto sortLodDefinitions = [&]() {
            std::stable_sort(sortedLodDefinitions.begin(), sortedLodDefinitions.end(), [&](size_t a, size_t b) {
                return displayParams.lodDefinitions[a].id < displayParams.lodDefinitions[b].id;
            });
        };
        sortLodDefinitions();

        ImGui::TextWrapped("Definition edits are not saved; simulation uses the assigned editable definition. GPU selection uses built-in definitions.");
        if (ImGui::Button("Select LOD object")) {
            displayParams.showLodObjectDialog = true;
            ImGui::OpenPopup("Select LOD object");
        }
        ImGui::SameLine();
        ImGui::Checkbox("Simulate LOD", &displayParams.simulateLod);
        ImGui::SameLine();
        if (ImGui::Button("Display C++ Definitions")) {
            displayParams.showLodDefinitionsWindow = true;
        }
        if (displayParams.lodObject != nullptr && displayParams.lodObjectKey) {
            ImGui::Text("Selected: %s", displayParams.lodObjectName.c_str());
            ImGui::TextUnformatted("Distance to each LOD 0 bounding-box center (scaled to a 1m cube).");
            if (!displayParams.lodSimulationError.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "LOD preview: %s", displayParams.lodSimulationError.c_str());
            }
            for (size_t primitive = 0; primitive < displayParams.lodPrimitiveResults.size(); ++primitive) {
                const auto& status = displayParams.lodPrimitiveResults[primitive];
                if (!status.distance) {
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Primitive %zu: distance unavailable (scaled unavailable), LOD unavailable%s%s",
                        primitive, status.error.empty() ? "" : ": ", status.error.c_str());
                }
                else if (!status.scaledDistance) {
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Primitive %zu: distance %.2f (scaled unavailable), LOD unavailable: %s",
                        primitive, *status.distance, status.error.c_str());
                }
                else if (!status.error.empty()) {
                    ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Primitive %zu: distance %.2f (scaled %.2f), LOD unavailable: %s",
                        primitive, *status.distance, *status.scaledDistance, status.error.c_str());
                }
                else if (!displayParams.lodSimulationError.empty()) {
                    ImGui::Text("Primitive %zu: distance %.2f (scaled %.2f), LOD unavailable", primitive, *status.distance, *status.scaledDistance);
                }
                else if (!displayParams.simulateLod) {
                    ImGui::Text("Primitive %zu: distance %.2f (scaled %.2f), LOD GPU selected", primitive, *status.distance, *status.scaledDistance);
                }
                else if (status.level < 0) {
                    ImGui::Text("Primitive %zu: distance %.2f (scaled %.2f), LOD invisible", primitive, *status.distance, *status.scaledDistance);
                }
                else {
                    ImGui::Text("Primitive %zu: distance %.2f (scaled %.2f), LOD %d", primitive, *status.distance, *status.scaledDistance, status.level);
                }
            }
            const auto selected = displayParams.lodObjectCategories.find(*displayParams.lodObjectKey);
            size_t selectedIndex = selected == displayParams.lodObjectCategories.end()
                ? displayParams.lodDefinitions.size() : selected->second;
            const char* currentName = selectedIndex == displayParams.lodDefinitions.size()
                ? "Not set" : displayParams.lodDefinitions[selectedIndex].name.c_str();
            if (ImGui::BeginCombo("Object LOD category", currentName)) {
                for (size_t i : sortedLodDefinitions) {
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::Selectable(displayParams.lodDefinitions[i].name.c_str(), selectedIndex == i)) {
                        displayParams.lodObjectCategories[*displayParams.lodObjectKey] = i;
                        selectedIndex = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }
        else {
            ImGui::TextUnformatted("No LOD object selected.");
        }

        const bool hasLodDefinitionSelection = displayParams.selectedLodDefinition < displayParams.lodDefinitions.size();
        ImGui::BeginDisabled(!hasLodDefinitionSelection);
        if (ImGui::Button("Add LOD category")) {
            LODEditorLodDefinition definition = displayParams.lodDefinitions[displayParams.selectedLodDefinition];
            definition.name = "New category";
            displayParams.lodDefinitions.push_back(std::move(definition));
            displayParams.selectedLodDefinition = displayParams.lodDefinitions.size() - 1;
            sortedLodDefinitions.push_back(displayParams.selectedLodDefinition);
            sortLodDefinitions();
        }
        ImGui::EndDisabled();
        ImGui::TextUnformatted("LOD definitions");
        ImGui::BeginChild("LodDefinitions", ImVec2(0.0f, rowHeight * 5.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
        for (size_t i : sortedLodDefinitions) {
            const auto& definition = displayParams.lodDefinitions[i];
            ImGui::PushID(static_cast<int>(i));
            const string label = to_string(definition.id) + " - " + definition.name;
            if (ImGui::Selectable(label.c_str(), displayParams.selectedLodDefinition == i)) {
                displayParams.selectedLodDefinition = i;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();

        // details are drawn directly (no child window) so every line is visible without inner scrolling
        if (displayParams.selectedLodDefinition < displayParams.lodDefinitions.size()) {
            auto& definition = displayParams.lodDefinitions[displayParams.selectedLodDefinition];
            ImGui::Separator();
            ImGui::Text("Definition details: %s", definition.name.c_str());
            ImGui::PushID(static_cast<int>(displayParams.selectedLodDefinition));
            if (ImGui::InputInt("ID", &definition.id) && definition.distances) {
                definition.distances->category = definition.id;
            }
            char name[256]{};
            std::snprintf(name, sizeof(name), "%s", definition.name.c_str());
            if (ImGui::InputText("Name", name, IM_ARRAYSIZE(name))) {
                definition.name = name;
            }
            if (definition.distances) {
                LodEntry& distances = *definition.distances;
                ImGui::SliderInt("Maximum LOD index", &distances.max_index_used, 0, IM_ARRAYSIZE(distances.dist_map) - 1);
                ImGui::InputFloat("Minimum distance", &distances.minDistance);
                ImGui::InputFloat("Maximum distance", &distances.maxDistance);
                for (int level = 0; level < IM_ARRAYSIZE(distances.dist_map); ++level) {
                    ImGui::PushID(level);
                    ImGui::InputFloat(("LOD " + to_string(level) + " distance").c_str(), &distances.dist_map[level]);
                    ImGui::PopID();
                }
            }
            else {
                ImGui::TextUnformatted("No distance definition for this category.");
            }
            ImGui::PopID();
        }
    }
    showLodObjectDialog();
    if (displayParams.showLodDefinitionsWindow) {
        const string definitions = formatLODEditorLodDefinitions(displayParams.lodDefinitions);
        ImGui::SetNextWindowSize(ImVec2(750.0f, 500.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("C++ LOD Definitions", &displayParams.showLodDefinitionsWindow)) {
            ImGui::TextWrapped("Replace the existing LOD category defines and LOD_ENTRIES_COUNT along with the arrays. "
                "LOD_ENTRIES is indexed by category ID, so IDs must match their entry indices. "
                "Non-ASCII and punctuation characters in macro names become underscores; rename categories if macros collide.");
            if (ImGui::Button("Copy to clipboard")) {
                ImGui::SetClipboardText(definitions.c_str());
            }
            vector<char> text(definitions.begin(), definitions.end());
            text.push_back('\0');
            ImGui::InputTextMultiline("##LodCppDefinitions", text.data(), text.size(), ImVec2(-1.0f, -1.0f), ImGuiInputTextFlags_ReadOnly);
        }
        ImGui::End();
    }
}

void LODEditor::loadNewEnvCube(string textureFilePathName)
{
    filesystem::path filepath = textureFilePathName;
    string filename = filepath.filename().string();
    Log("WARNING: Loading new environment cube: " << filename << std::endl);

    engine->textureStore.freeTextureId("skyboxTexture");
    engine->textureStore.loadTexture(filename, "skyboxTexture");
    // generating cubemaps makes shader debugPrintf failing, so we load pre-generated cubemaps
    engine->textureStore.generateCubemaps("skyboxTexture");
    //engine->textureStore.freeTextureId(engine->textureStore.IRRADIANCE_TEXTURE_ID);
    //engine->textureStore.freeTextureId(engine->textureStore.PREFILTEREDENV_TEXTURE_ID);

    //engine->textureStore.loadTexture("irradiance.ktx2", engine->textureStore.IRRADIANCE_TEXTURE_ID);
    //engine->textureStore.loadTexture("prefilter.ktx2", engine->textureStore.PREFILTEREDENV_TEXTURE_ID);

    //engine->shaders.pbrShader.fillStandardFrameParams(frameParam);
    //frameParam.scaleIBLAmbient = 1.0f; // adjust ambient light intensity
    //engine->shaders.pbrShader.setFrameParam(frameParam, 0);
    //engine->globalRendering.gpuMemory.flushAllBuffers();

    reInitPBRGraphics(false);

    engine->shaders.cubeShader.setSkybox("skyboxTexture");
    engine->shaders.cubeShader.setFarPlane(2000.0f);
}

void LODEditor::reInitPBRGraphics(bool redoCommandBuffers)
{
    if (redoCommandBuffers) {
        engine->shaders.pbrShader.recreateGlobalCommandBuffers();
        engine->shaders.pbrShader.initialUpload(true);
    }
    // if we have an env cube re-init pbr parameters:
    if (engine->shaders.pbrShader.checkFrameParamsSetup()) {
        engine->shaders.pbrShader.fillStandardFrameParams(frameParam);
        frameParam.scaleIBLAmbient = 1.0f; // adjust ambient light intensity
        engine->shaders.pbrShader.setFrameParam(frameParam, 0);
        engine->globalRendering.gpuMemory.flushAllBuffers();
        // TODO: unknown why we need to re-generate cubemaps here, but without this the PBR shader does not work correctly after adding a mesh
        engine->textureStore.generateCubemaps("skyboxTexture");
    }
}

void LODEditor::loadNewMeshFile(string meshFilePathName)
{
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    MeshFile* file = engine->mstore.loadMesh(meshFilePathName, flags);
    if (file == nullptr || !file->isLod()) {
        ErrorTimed("The selected mesh file has no LOD information.");
        return;
    }
    const string id = file->id;
    const auto files = engine->mstore.getMeshFiles();
    for (size_t i = 0; i < files.size(); ++i) {
        if (files[i].id == id) {
            displayParams.selectedLoadedMeshFileLine = static_cast<int>(i);
            break;
        }
    }
    reInitPBRGraphics(true);
}

void LODEditor::selectLodObject(int meshFileIndex, MeshInfoIndex meshIndex)
{
    const auto files = engine->mstore.getMeshFiles();
    if (meshFileIndex < 0 || static_cast<size_t>(meshFileIndex) >= files.size()) {
        ErrorTimed("The selected mesh file is no longer available.");
        return;
    }
    const MeshFile& file = files[meshFileIndex];
    const auto category = lodEditorCompatibleCategory(file, meshIndex);
    if (!category && !displayParams.simulateLod) {
        ErrorTimed("This LOD set has too few levels for GPU LOD selection. Enable simulation first.");
        return;
    }

    SceneObject* object = replaceLodEditorObject(engine->mstore, engine->globalRendering.gpuMemory, file, meshIndex,
        category.value_or(LOD_CATEGORY_UNUSED), displayParams.simulateLod);
    displayParams.lodObject = object;
    displayParams.lodObjectKey.reset();
    displayParams.lodObjectCategories.clear();
    displayParams.lodObjectMeshes.clear();
    displayParams.lodObjectName.clear();
    displayParams.lodSimulationError.clear();
    displayParams.lodPrimitiveResults.clear();
    if (object == nullptr) {
        ErrorTimed("Failed to create the selected LOD object.");
        reInitPBRGraphics(true);
        return;
    }
    const MeshInfoIndex root = engine->mstore.getGPUModel(object)->meshNumber;
    for (const auto& group : file.lodInfos) {
        if (!group.empty() && group.front().meshIndex[0] == root) {
            displayParams.lodObjectMeshes = group;
            break;
        }
    }
    for (const auto& entry : file.mainMeshes) {
        if (entry.meshIndex == root) {
            displayParams.lodObjectName = entry.name;
            break;
        }
    }
    displayParams.lodObjectKey = pair<bool, int>{ true, 0 };
    for (size_t i = 0; i < displayParams.lodDefinitions.size(); ++i) {
        if (category && displayParams.lodDefinitions[i].id == *category) {
            displayParams.lodObjectCategories[*displayParams.lodObjectKey] = i;
            break;
        }
    }
    if (displayParams.lodObjectCategories.empty()) {
        for (size_t i = 0; i < displayParams.lodDefinitions.size(); ++i) {
            if (displayParams.lodDefinitions[i].distances) {
                displayParams.lodObjectCategories[*displayParams.lodObjectKey] = i;
                break;
            }
        }
    }
    reInitPBRGraphics(true);
}

void LODEditor::showLodObjectDialog()
{
    if (!ImGui::BeginPopupModal("Select LOD object", &displayParams.showLodObjectDialog)) return;
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing();
    const auto meshFiles = engine->mstore.getMeshFiles();
    ImGui::TextUnformatted("1. Select a loaded LOD mesh file:");
    ImGui::BeginChild("LodMeshFiles", ImVec2(0.0f, rowHeight * 5.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
    for (size_t i = 0; i < meshFiles.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginDisabled(meshFiles[i].lodInfos.empty());
        const string label = filesystem::path(meshFiles[i].filename).filename().string();
        if (ImGui::Selectable(label.c_str(), displayParams.selectedLoadedMeshFileLine == static_cast<int>(i))) {
            displayParams.selectedLoadedMeshFileLine = static_cast<int>(i);
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (ImGui::Button(displayParams.showAddMeshFileDialog ? "Hide available files" : "Load LOD mesh file")) {
        displayParams.showAddMeshFileDialog = !displayParams.showAddMeshFileDialog;
    }
    if (displayParams.showAddMeshFileDialog) {
        engine->files.findAssetFolder(assetFolderName);
        const filesystem::path folder = engine->files.getAssetFolderPath() / engine->files.MESH_PATH;
        const auto files = Util::getFilesMatchingPattern(folder, "");
        ImGui::TextWrapped("Select a file containing LOD meshes from %s", folder.string().c_str());
        ImGui::BeginChild("AvailableLodFiles", ImVec2(0.0f, rowHeight * 5.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
        for (size_t i = 0; i < files.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(files[i].c_str())) {
                displayParams.newMeshFileName = files[i];
                displayParams.loadNewMeshFile = true;
                displayParams.showAddMeshFileDialog = false;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    ImGui::TextUnformatted("2. Select one main object:");
    ImGui::BeginChild("LodMainObjects", ImVec2(0.0f, rowHeight * 5.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
    const int fileIndex = displayParams.selectedLoadedMeshFileLine;
    if (fileIndex >= 0 && static_cast<size_t>(fileIndex) < meshFiles.size()) {
        const auto& file = meshFiles[fileIndex];
        for (const auto& group : file.lodInfos) {
            if (group.empty() || !group.front().meshIndex[0].isValid()) continue;
            const MeshInfoIndex root = group.front().meshIndex[0];
            const auto entry = std::find_if(file.mainMeshes.begin(), file.mainMeshes.end(),
                [root](const MeshFileEntry& mesh) { return mesh.meshIndex == root; });
            if (entry == file.mainMeshes.end()) continue;
            ImGui::PushID(static_cast<int>(root.raw()));
            if (ImGui::Selectable(entry->name.c_str())) {
                displayParams.requestedLodFile = fileIndex;
                displayParams.requestedLodMesh = root;
                displayParams.showLodObjectDialog = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    if (ImGui::Button("Cancel")) {
        displayParams.showLodObjectDialog = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void LODEditor::initSunRays()
{
    sunRays.clear();
    // Sun-ray simulation box (same dimensions as world extents)
    sunRayBox.min = glm::vec3(-1024.0f, -191.0f, -1024.0f);
    sunRayBox.max = glm::vec3(1024.0f, 191.0f, 1024.0f);

    // Initial sun rays
    vec4 sunColor = vec4(ls.color, 1.0f); // warm sunlight color
    // calculate sun direction based on light source position:
    vec3 sunDirection = glm::normalize(ls.position * -1.0f);
    setupSunRays(sunDirection, 300, 35.0f, 22.0f, sunColor);
}

bool LODEditor::isInsideBox(const glm::vec3& p, const BoundingBox& box)
{
    return p.x >= box.min.x && p.x <= box.max.x &&
        p.y >= box.min.y && p.y <= box.max.y &&
        p.z >= box.min.z && p.z <= box.max.z;
}

LineDef LODEditor::createRandomSunRay(const BoundingBox& box) const
{
    static thread_local std::mt19937 rng{ std::random_device{}() };
    std::uniform_real_distribution<float> dx(box.min.x, box.max.x);
    std::uniform_real_distribution<float> dy(box.min.y, box.max.y);
    std::uniform_real_distribution<float> dz(box.min.z, box.max.z);

    glm::vec3 start(dx(rng), dy(rng), dz(rng));
    glm::vec3 end = start + sunRayDirection * sunRayLength;
    return LineDef{ start, end, sunRayColor };
}

void LODEditor::setupSunRays(const glm::vec3& sunDirection, int numberRays, float rayLength, float raySpeed, const glm::vec4& rayColor)
{
    sunRayDirection = glm::length(sunDirection) > 0.0001f ? glm::normalize(sunDirection) : glm::vec3(0.0f, -1.0f, 0.0f);
    sunRayLength = glm::max(0.01f, rayLength);
    sunRaySpeed = glm::max(0.0f, raySpeed);
    sunRayColor = rayColor;

    sunRays.clear();
    sunRays.reserve(glm::max(0, numberRays));
    for (int i = 0; i < numberRays; ++i) {
        sunRays.push_back(createRandomSunRay(sunRayBox));
    }
}

void LODEditor::advanceSunRays(float deltaSeconds, const BoundingBox& simulationBox)
{
    if (sunRays.empty() || deltaSeconds <= 0.0f) {
        return;
    }

    const glm::vec3 step = sunRayDirection * sunRaySpeed * deltaSeconds;

    for (auto& ray : sunRays) {
        ray.start += step;
        ray.end = ray.start + sunRayDirection * sunRayLength;
        ray.color = sunRayColor;

        // Respawn ray when it leaves the simulation box
        if (!isInsideBox(ray.start, simulationBox)) {
            ray = createRandomSunRay(simulationBox);
        }
    }
}
