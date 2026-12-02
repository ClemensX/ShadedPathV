#include "mainheader.h"
#include "AppSupport.h"
#include "SceneEditor.h"
#include <random>

using namespace std;
using namespace glm;

SceneEditorDisplayParams::SceneEditorDisplayParams()
{
    for (const LodCategoryDef& category : LOD_CATEGORIES) {
        SceneEditorLodDefinition definition{ category.id, string(category.name), nullopt };
        for (const LodEntry& entry : LOD_ENTRIES) {
            if (entry.category == category.id) {
                definition.distances = entry;
                break;
            }
        }
        lodDefinitions.push_back(std::move(definition));
    }
}

void SceneEditor::run(ContinuationInfo* cont)
{
    Log("SceneEditor started" << endl);
    {
        AppSupport::setEngine(engine);
        auto& shaders = engine->shaders;
        engine->appname = "SceneEditor";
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
    Log("SceneEditor ended" << endl);
}

void SceneEditor::init()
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
    prepareWindowOutput("Scene Editor");
    engine->presentation.startUI();

    // uncomment next block to enable zero cross display
    //LineShader::addZeroCross(lines);

    //engine->shaders.lineShader.addFixedGlobalLines(lines);
    engine->shaders.lineShader.uploadFixedGlobalLines();
}

void SceneEditor::mainThreadHook()
{
}

void SceneEditor::prepareFrame(FrameResources* fr)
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
    if (displayParams.reuploadStationaryObjects) {
        displayParams.reuploadStationaryObjects = false;
        redoAllStationaryObjects();
    }
    if (displayParams.saveSceneRequested) {
        displayParams.saveSceneRequested = false;
        saveSceneToFile(displayParams.sceneFileName);
    }
    if (displayParams.loadSceneRequested) {
        displayParams.loadSceneRequested = false;
        loadSceneFromFile(displayParams.sceneFileName);
    }
    if (displayParams.reuploadStationaryObjects) {
        displayParams.reuploadStationaryObjects = false;
        redoAllStationaryObjects();
    }
    if (displayParams.showSunBeams && !displayParams.sunBeamsInitialized) {
        displayParams.sunBeamsInitialized = true;
        initSunRays();
    }

    if (displayParams.showSunBeams) {
        advanceSunRays(deltaSeconds, sunRayBox);
    }

    if (displayParams.addStationaryObjectToScene) {
        displayParams.addStationaryObjectToScene = false;
        addObjectToScene(displayParams.selectedLoadedMeshFileLine, false);
    }

    if (displayParams.addMovingObjectToScene) {
        displayParams.addMovingObjectToScene = false;
        addObjectToScene(displayParams.selectedLoadedMeshFileLine, true);
    }
    refreshLodObject();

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
void SceneEditor::drawFrame(FrameResources* fr, int topic, DrawResult* drawResult)
{
    if (topic == 0) {
        engine->shaders.cubeShader.addCommandBuffers(fr, drawResult);
        engine->shaders.lineShader.addCommandBuffers(fr, drawResult);
        engine->shaders.pbrShader.addCommandBuffers(fr, drawResult);
    }
}

void SceneEditor::postFrame(FrameResources* fr)
{
    engine->shaders.endShader.addCommandBuffers(fr, fr->getLatestCommandBufferArray());
}

void SceneEditor::processImage(FrameResources* fr)
{
    present(fr);
}

bool SceneEditor::shouldClose()
{
    return shouldStopEngine;
}

void SceneEditor::handleInput(InputState& inputState)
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

bool SceneEditor::showFileDialog(bool& loadedNewMeshFile, bool& selectedObjectForAdding, bool showAddObjectButton)
{
    loadedNewMeshFile = false;
    selectedObjectForAdding = false;
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 listSize(0.0f, rowHeight * 10.0f);

    if (ImGui::BeginPopupModal("FileDialog", &displayParams.showFileDialog)) {
        displayParams.fileDialogWasOpen = true;
        vector<MeshFile> meshFiles = engine->mstore.getMeshFiles();
        ImGui::Text("Loaded Mesh Files: %d", static_cast<int>(meshFiles.size()));

        ImGui::BeginChild("LoadedMeshFilesList", listSize, true, ImGuiWindowFlags_HorizontalScrollbar);
        for (int i = 0; i < static_cast<int>(meshFiles.size()); ++i) {
            const MeshFile& meshFile = meshFiles[i];
            string filename = filesystem::path(meshFile.filename).filename().string();
            string label = filename + " [" + to_string(meshFile.allMeshes.size()) + "]";

            if (ImGui::Selectable(label.c_str(), displayParams.selectedLoadedMeshFileLine == i)) {
                displayParams.selectedLoadedMeshFileLine = i;
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        const bool hasMeshSelection =
            displayParams.selectedLoadedMeshFileLine >= 0 &&
            displayParams.selectedLoadedMeshFileLine < static_cast<int>(meshFiles.size());

        if (!hasMeshSelection) {
            ImGui::BeginDisabled();
        }
        if (showAddObjectButton) {
            if (ImGui::Button("Add Object")) {
                displayParams.fileDialogSelectedObjectForAddingDuringSession = true;
                displayParams.showFileDialog = false;
                ImGui::CloseCurrentPopup();
            }
        }
        if (showAddObjectButton) {
            ImGui::SameLine();
        }
        if (ImGui::Button("Save Meshlet Data")) {
            MeshFile& selected = meshFiles[displayParams.selectedLoadedMeshFileLine];
            if (engine->mstore.writeMeshletStorageFile(&selected)) {
                Log("Meshlet data saved for " << selected.filename << endl);
            }
            else {
                Log("ERROR: Failed to save meshlet data for " << selected.filename << endl);
            }
        }
        //ImGui::SameLine();
        //if (ImGui::Button("Add Moving Object")) {
        //    displayParams.addMovingObjectToScene = true;
        //    displayParams.fileDialogSelectedObjectForAddingDuringSession = true;
        //}
        if (!hasMeshSelection) {
            ImGui::EndDisabled();
        }

        ImGui::Separator();
        if (ImGui::Button(displayParams.showAddMeshFileDialog ? "Hide Add Mesh File" : "Add Mesh File")) {
            displayParams.showAddMeshFileDialog = !displayParams.showAddMeshFileDialog;
        }

        if (displayParams.showAddMeshFileDialog) {
            engine->files.findAssetFolder(assetFolderName);
            filesystem::path meshFolder = engine->files.getAssetFolderPath() / engine->files.MESH_PATH;
            displayParams.filePattern = "";
            displayParams.files = Util::getFilesMatchingPattern(meshFolder, displayParams.filePattern);

            ImGui::Text("Mesh folder: %s", meshFolder.string().c_str());
            ImGui::Text("Choose a mesh file:");
            const ImVec2 pickerSize(0.0f, rowHeight * 10.0f);

            static int selectedMeshLine = -1;
            ImGui::BeginChild("AvailableMeshFilesList", pickerSize, true, ImGuiWindowFlags_HorizontalScrollbar);
            for (int i = 0; i < static_cast<int>(displayParams.files.size()); ++i) {
                if (ImGui::Selectable(displayParams.files[i].c_str(), selectedMeshLine == i)) {
                    selectedMeshLine = i;
                    displayParams.loadNewMeshFile = true;
                    //displayParams.newMeshFileName = (meshFolder / displayParams.files[i]).string();
                    displayParams.newMeshFileName = displayParams.files[i];
                    displayParams.showAddMeshFileDialog = false;
                    displayParams.fileDialogLoadedNewMeshFileDuringSession = true;
                    displayParams.showFileDialog = false;
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndChild();
        }

        if (ImGui::Button("Cancel")) {
            displayParams.showAddMeshFileDialog = false;
            displayParams.showFileDialog = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    const bool dialogClosed = displayParams.fileDialogWasOpen && !displayParams.showFileDialog;
    if (dialogClosed) {
        loadedNewMeshFile = displayParams.fileDialogLoadedNewMeshFileDuringSession;
        selectedObjectForAdding = displayParams.fileDialogSelectedObjectForAddingDuringSession;
        displayParams.fileDialogLoadedNewMeshFileDuringSession = false;
        displayParams.fileDialogSelectedObjectForAddingDuringSession = false;
        displayParams.fileDialogWasOpen = false;
    }

    return dialogClosed;
}

void SceneEditor::buildCustomUI() {
    if (!displayParams.statusError.empty()) {
        if (ImGui::GetTime() < displayParams.statusErrorUntil) {
            ImGui::TextColored(ImVec4(1.0f, 0.2f, 0.2f, 1.0f),
                "%s", displayParams.statusError.c_str());
        }
        else {
            displayParams.statusError.clear();
        }
    }
    if (ImGui::CollapsingHeader("Display Tweaks", ImGuiTreeNodeFlags_None))
    {
        ImGui::Checkbox("Sun Beams", &displayParams.showSunBeams);

        ImGui::Separator();
        ImGui::Text("Debug Graphics");
        ImGui::Checkbox("Bounding boxes", &displayParams.showBoundingBoxes);
        ImGui::Checkbox("Mesh vertices", &displayParams.showMeshVertices);
        ImGui::Checkbox("Normals", &displayParams.showNormals);
        ImGui::Checkbox("Meshlet Bounding Boxes", &displayParams.showMeshletBoundingBoxes);
        ImGui::DragFloat("Normal line length", &displayParams.normalLineLength, 0.01f, 0.0f, 1000.0f, "%.3f");

        ImGui::ColorEdit4("Vertices color", &displayParams.meshVertexColor.x);
        ImGui::ColorEdit4("Normals color", &displayParams.normalColor.x);
        ImGui::ColorEdit4("Boxes color", &displayParams.boundingBoxColor.x);
    }
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Scenes", ImGuiTreeNodeFlags_None))
    {
        char sceneFileNameBuffer[512]{};
        std::snprintf(sceneFileNameBuffer, sizeof(sceneFileNameBuffer), "%s", displayParams.sceneFileName.c_str());
        if (ImGui::InputText("Scene Filename", sceneFileNameBuffer, IM_ARRAYSIZE(sceneFileNameBuffer))) {
            displayParams.sceneFileName = sceneFileNameBuffer;
        }

        if (ImGui::Button("Load Scene")) {
            displayParams.loadSceneRequested = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Save Scene")) {
            displayParams.saveSceneRequested = true;
        }
    }
    ImGui::Separator();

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

    static bool showAddObjectButtonInFileDialog = false;
    static bool addObjectToMovingSection = false;

    if (ImGui::Button("Mesh Files"))
    {
        displayParams.showFileDialog = true;
        displayParams.fileDialogLoadedNewMeshFileDuringSession = false;
        displayParams.fileDialogSelectedObjectForAddingDuringSession = false;
        displayParams.fileDialogWasOpen = false;
        showAddObjectButtonInFileDialog = false;
        ImGui::OpenPopup("FileDialog");
    }
    ImGui::SameLine();
    ImGui::Checkbox("LOD mode", &displayParams.lodMode);
    ImGui::SameLine();
    ImGui::BeginDisabled(!displayParams.lodMode);
    if (ImGui::Button("View Side by Side")) {
        viewLodSideBySide();
    }
    ImGui::EndDisabled();

    bool loadedNewMeshFile = false;
    bool selectedObjectForAdding = false;
    const bool fileDialogClosed = showFileDialog(loadedNewMeshFile, selectedObjectForAdding, showAddObjectButtonInFileDialog);
    if (fileDialogClosed && selectedObjectForAdding) {
        if (addObjectToMovingSection) {
            displayParams.addMovingObjectToScene = true;
        }
        else {
            displayParams.addStationaryObjectToScene = true;
        }
    }
    if (ImGui::CollapsingHeader("Stationary Objects", ImGuiTreeNodeFlags_None))
    {
        fillStationaryModels();
        if (ImGui::Button("Add Object to Stationary Objects")) {
            displayParams.showFileDialog = true;
            displayParams.fileDialogLoadedNewMeshFileDuringSession = false;
            displayParams.fileDialogSelectedObjectForAddingDuringSession = false;
            displayParams.fileDialogWasOpen = false;
            showAddObjectButtonInFileDialog = true;
            addObjectToMovingSection = false;
            ImGui::OpenPopup("FileDialog");
        }
        ImGui::Text("Choose an object:");
        const ImVec2 pickerSize(0.0f, rowHeight * 10.0f);

        static int selectedObjLine = -1;
        ImGui::BeginChild("AvailableObjectList", pickerSize, true, ImGuiWindowFlags_HorizontalScrollbar);
        for (int i = 0; i < static_cast<int>(displayParams.stationaryObjects.size()); ++i) {
            SceneObject* so = &displayParams.stationaryObjects[i];
            GPUModel* model = engine->mstore.getGPUModel(so);
            int idx = i;
            string pos = std::to_string(so->pos.x) + ", " + std::to_string(so->pos.y) + ", " + std::to_string(so->pos.z);
            MeshFile meshFile;
            MeshFileEntry meshFileEntry;

            engine->mstore.getFileInfosForMesh(model->meshNumber, meshFile, meshFileEntry);
            string line = to_string(i) + " " + meshFileEntry.name + " [" + std::to_string(meshFileEntry.meshIndex.asSize()) + "] " + pos;
            if (ImGui::Selectable(line.c_str(), selectedObjLine == i)) {
                selectedObjLine = i;
            }
        }
        ImGui::EndChild();
        // Object detail section
        if (selectedObjLine >= 0 && selectedObjLine < static_cast<int>(displayParams.stationaryObjects.size())) {
            SceneObject* so = engine->mstore.getSceneObject(selectedObjLine);
            ImGui::Separator();
            ImGui::Text("Object %d details:", selectedObjLine);

            float pos[3] = { so->pos.x, so->pos.y, so->pos.z };
            float rot[3] = { so->rot.x, so->rot.y, so->rot.z };
            float scl    = so->scale.x;

            ImGui::DragFloat3("Position", pos,  0.01f);
            so->pos = { pos[0], pos[1], pos[2] };
            ImGui::DragFloat3("Rotation", rot,  0.01f);
            so->rot = { rot[0], rot[1], rot[2] };
            ImGui::DragFloat ("Scale",    &scl, 0.01f, 0.001f, 1000.0f);
            so->scale = glm::vec3(scl);
        }

        ImGui::Separator();
        if (ImGui::Button("Re-upload Stationary Objects")) {
            displayParams.reuploadStationaryObjects = true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            ImGui::SetTooltip("Changing parameters for stationary objects requires re-uploading all stationary objects.");
        }
    }
    // Add this new section right after the existing "Stationary Objects" block:

    if (ImGui::CollapsingHeader("Moving Objects", ImGuiTreeNodeFlags_None))
    {
        fillMovingModels();
        if (ImGui::Button("Add Object to Moving Objects")) {
            displayParams.showFileDialog = true;
            displayParams.fileDialogLoadedNewMeshFileDuringSession = false;
            displayParams.fileDialogSelectedObjectForAddingDuringSession = false;
            displayParams.fileDialogWasOpen = false;
            showAddObjectButtonInFileDialog = true;
            addObjectToMovingSection = true;
            ImGui::OpenPopup("FileDialog");
        }
        ImGui::Text("Choose an object:");
        const ImVec2 pickerSize(0.0f, rowHeight * 10.0f);

        static int selectedMovingObjLine = -1;
        ImGui::BeginChild("AvailableMovingObjectList", pickerSize, true, ImGuiWindowFlags_HorizontalScrollbar);
        for (int i = 0; i < static_cast<int>(displayParams.movingObjects.size()); ++i) {
            auto* so = &displayParams.movingObjects[i];
            string pos = std::to_string(so->pos.x) + ", " + std::to_string(so->pos.y) + ", " + std::to_string(so->pos.z);
            GPUModel* model = engine->mstore.getGPUModel(so);

            MeshFile meshFile;
            MeshFileEntry meshFileEntry;
            engine->mstore.getFileInfosForMesh(model->meshNumber, meshFile, meshFileEntry);

            string line = to_string(i) + " " + meshFileEntry.name + " [" + std::to_string(meshFileEntry.meshIndex.asSize()) + "] " + pos;
            if (ImGui::Selectable(line.c_str(), selectedMovingObjLine == i)) {
                selectedMovingObjLine = i;
            }
        }
        ImGui::EndChild();

        // Object detail section (live update)
        if (selectedMovingObjLine >= 0 && selectedMovingObjLine < static_cast<int>(displayParams.movingObjects.size())) {
            SceneObject* so = engine->mstore.getMovingSceneObject(selectedMovingObjLine);
            GPUModelParam* gpuModelParam = engine->mstore.getGPUModelParam(so->index);
            ImGui::Separator();
            ImGui::Text("Moving Object %d details:", selectedMovingObjLine);

            float pos[3] = { so->pos.x, so->pos.y, so->pos.z };
            float rot[3] = { so->rot.x, so->rot.y, so->rot.z };
            float scl = so->scale.x;

            ImGui::DragFloat3("Position##moving", pos, 0.01f);
            so->pos = { pos[0], pos[1], pos[2] };

            ImGui::DragFloat3("Rotation##moving", rot, 0.01f);
            so->rot = { rot[0], rot[1], rot[2] };

            ImGui::DragFloat("Scale##moving", &scl, 0.01f, 0.001f, 1000.0f);
            so->scale = glm::vec3(scl);

            // live GPU update (no re-upload button)
            GPUModel* gpuModel = engine->mstore.getGPUModel(so);
            auto meshIndex = gpuModel->meshNumber;
            //mat4 baseTransform = engine->mstore.getGPUMeshInfo(meshIndex)->baseTransform;
            glm::mat4 base(1.0f);
            engine->mstore.prepareGPUModels(so, base);
            engine->globalRendering.gpuMemory.updateElement(BufferType::ModelsMoving, *gpuModel, so->index.raw());

            // detect change
            if (gpuModelParam->pos != so->pos || gpuModelParam->rot != so->rot || gpuModelParam->scale != so->scale) {
                //Log("change!!\n");
                engine->mstore.updateMovingModelParams(so);
                engine->globalRendering.gpuMemory.flushBuffer(BufferType::ModelsParam);
            }
            //Log("param update: pos(" << gpuModelParam->pos.x << ", " << gpuModelParam->pos.y << ", " << gpuModelParam->pos.z << "), rot(" << gpuModelParam->rot.x << ", " << gpuModelParam->rot.y << ", " << gpuModelParam->rot.z << "), scale(" << gpuModelParam->scale.z<< ")" << std::endl);

        }
    }

    ImGui::BeginDisabled(!displayParams.lodMode);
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

        ImGui::TextWrapped("Editor-only settings: changes are not saved or applied to rendering.");
        if (ImGui::Button("Select LOD object")) {
            displayParams.showLodObjectDialog = true;
            ImGui::OpenPopup("Select LOD object");
        }
        ImGui::SameLine();
        if (ImGui::Button("Display C++ Definitions")) {
            displayParams.showLodDefinitionsWindow = true;
        }
        if (displayParams.lodObject != nullptr && displayParams.lodObjectKey) {
            GPUModel* model = engine->mstore.getGPUModel(displayParams.lodObject);
            MeshFile meshFile;
            MeshFileEntry meshFileEntry;
            engine->mstore.getFileInfosForMesh(model->meshNumber, meshFile, meshFileEntry);
            ImGui::Text("Selected: %s (%s %d)", meshFileEntry.name.c_str(),
                displayParams.lodObjectKey->first ? "moving" : "stationary", displayParams.lodObjectKey->second);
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
            SceneEditorLodDefinition definition = displayParams.lodDefinitions[displayParams.selectedLodDefinition];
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
    ImGui::EndDisabled();
    if (ImGui::BeginPopupModal("Select LOD object", &displayParams.showLodObjectDialog)) {
        if (!displayParams.lodMode) {
            displayParams.showLodObjectDialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::BeginDisabled(!displayParams.lodMode);
        ImGui::TextUnformatted("Choose a scene object:");
        ImGui::BeginChild("LodObjectList", ImVec2(0.0f, rowHeight * 10.0f), true, ImGuiWindowFlags_HorizontalScrollbar);
        for (bool moving : { false, true }) {
            ImGui::TextUnformatted(moving ? "Moving objects" : "Stationary objects");
            const size_t count = moving ? engine->mstore.getMovingSceneObjectCount() : engine->mstore.getSceneObjectCount();
            ImGui::PushID(moving ? "moving" : "stationary");
            for (int i = 0; i < static_cast<int>(count); ++i) {
                SceneObject* object = moving ? engine->mstore.getMovingSceneObject(i) : engine->mstore.getSceneObject(i);
                GPUModel* model = engine->mstore.getGPUModel(object);
                MeshFile meshFile;
                MeshFileEntry meshFileEntry;
                engine->mstore.getFileInfosForMesh(model->meshNumber, meshFile, meshFileEntry);
                const string pos = to_string(object->pos.x) + ", " + to_string(object->pos.y) + ", " + to_string(object->pos.z);
                const string label = to_string(i) + " " + meshFileEntry.name + " [" + to_string(meshFileEntry.meshIndex.asSize()) + "] " + pos;
                const pair<bool, int> key{ moving, i };
                ImGui::PushID(i);
                const bool selected = displayParams.lodObjectKey && *displayParams.lodObjectKey == key;
                if (ImGui::Selectable(label.c_str(), selected)) {
                    if (!selected) {
                        changeLodObject(object, key);
                    }
                    displayParams.showLodObjectDialog = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (ImGui::Button("Cancel")) {
            displayParams.showLodObjectDialog = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }
    if (displayParams.showLodDefinitionsWindow) {
        const string definitions = formatLodDefinitions(displayParams.lodDefinitions);
        ImGui::SetNextWindowSize(ImVec2(750.0f, 500.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("C++ LOD Definitions", &displayParams.showLodDefinitionsWindow)) {
            ImGui::BeginDisabled(!displayParams.lodMode);
            ImGui::TextWrapped("Replace the existing LOD category defines and LOD_ENTRIES_COUNT along with the arrays. "
                "LOD_ENTRIES is indexed by category ID, so IDs must match their entry indices. "
                "Non-ASCII and punctuation characters in macro names become underscores; rename categories if macros collide.");
            if (ImGui::Button("Copy to clipboard")) {
                ImGui::SetClipboardText(definitions.c_str());
            }
            vector<char> text(definitions.begin(), definitions.end());
            text.push_back('\0');
            ImGui::InputTextMultiline("##LodCppDefinitions", text.data(), text.size(), ImVec2(-1.0f, -1.0f), ImGuiInputTextFlags_ReadOnly);
            ImGui::EndDisabled();
        }
        ImGui::End();
    }
}

void SceneEditor::loadNewEnvCube(string textureFilePathName)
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

void SceneEditor::reInitPBRGraphics(bool redoCommandBuffers)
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

void SceneEditor::addObjectToScene(int meshFileIndex, bool moving)
{
    vector<MeshFile> meshFiles = engine->mstore.getMeshFiles();
    if (meshFileIndex < 0 || meshFileIndex >= static_cast<int>(meshFiles.size())) {
        Error("SceneEditor::addObjectToScene: invalid mesh file selection");
        return;
    }

    const MeshFile& selectedFile = meshFiles[meshFileIndex];
    if (selectedFile.allMeshes.empty()) {
        Error("SceneEditor::addObjectToScene: selected mesh file has no allMeshes");
        return;
    }

    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    if (moving) {
        flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
    }

    // add all (major) mesh files to scene:
    for (int i = 0; i < selectedFile.mainMeshes.size(); i++) {
        const MeshInfoIndex meshIndex = selectedFile.mainMeshes[i].meshIndex;
        GPUMeshInfo* meshInfo = engine->mstore.getGPUMeshInfo(meshIndex);
        if (meshInfo == nullptr) {
            Error("SceneEditor::addObjectToScene: failed to resolve mesh info");
            return;
        }

        SceneObject* object = engine->mstore.addObject(meshInfo->index, vec3(0.0f, 0.0f, 0.0f), flags, LOD_CATEGORY_GENERAL);
        if (object == nullptr) {
            Error("SceneEditor::addObjectToScene: failed to add object");
            return;
        }

        object->flags = flags;
        object->scale = vec3(1.0f);

        mat4 baseTransform = mat4(1.0f);
        GPUModel* gpuModel = engine->mstore.getGPUModel(object);

        engine->mstore.prepareGPUModels(object, baseTransform);

        if (moving) {
            engine->globalRendering.gpuMemory.updateElement(BufferType::ModelsMoving, *gpuModel, object->index.raw());
        }
        else {
            engine->globalRendering.gpuMemory.updateElement(BufferType::Models, *gpuModel, object->index.raw());
        }

        if (moving) {
            engine->mstore.updateMovingModelParams(object);
        }
    }
    
    if (moving) {
        redoAllMovingObjects();
    } else {
        redoAllStationaryObjects();
    }
}

void SceneEditor::changeLodObject(SceneObject* object, pair<bool, int> key)
{
    // we need the LOD info from file, but individual objects should not be in LOD mode as we want to simulate LOD display by placing the different LOD meshes in the scene
    // get file from the object, check if it has LOD flag, and if so, set the displayParams.lodObject to this object
    GPUModel* gpuModel = engine->mstore.getGPUModel(object);
    MeshFile* meshFile = engine->mstore.getMeshFileForMesh(gpuModel->meshNumber);
    assert(meshFile != nullptr);
    if (!meshFile->flags.hasFlag(MeshFlags::MESH_TYPE_LOD)) {
        ErrorTimed("SceneEditor::changeLodObject: object was not loaded from a LOD mesh file");
        return;
    }
    if (!meshFile->isLod()) {
        ErrorTimed("SceneEditor::changeLodObject: mesh file of object does not have LOD info");
        return;
    }
    LodMeshInfoMetadata* lodInfo = meshFile->getLodInfoByMeshIndex(gpuModel->meshNumber);
    Log("SceneEditor::changeLodObject: selected object has LOD info: " << lodInfo->meshIndex[0].asSize() << std::endl);
    engine->mstore.debugListLodSet(lodInfo);

    displayParams.lodObjectKey = key;
    displayParams.lodObject = object;
    displayParams.firstLodMeshIndex = lodInfo->meshIndex[0];
    assert(displayParams.firstLodMeshIndex != MeshInfoIndex::invalid()); // we must have at least one mesh in the LOD set
}

void SceneEditor::viewLodSideBySide()
{
    if (displayParams.lodObject == nullptr) {
        ErrorTimed("View Side by Side: please select a LOD object first");
        return;
    }
    GPUModel* selectedModel = engine->mstore.getGPUModel(displayParams.lodObject);
    MeshFile* meshFile = engine->mstore.getMeshFileForMesh(selectedModel->meshNumber);
    if (meshFile == nullptr || !meshFile->isLod()) {
        ErrorTimed("View Side by Side: selected object has no LOD info");
        return;
    }
    LodMeshInfoMetadata* lodInfo = meshFile->getLodInfoByMeshIndex(selectedModel->meshNumber);
    if (lodInfo == nullptr || !lodInfo->meshIndex[0].isValid()) {
        ErrorTimed("View Side by Side: selected object has no LOD meshes");
        return;
    }
    const MeshInfoIndex lodMeshes[10] = {
        lodInfo->meshIndex[0], lodInfo->meshIndex[1], lodInfo->meshIndex[2], lodInfo->meshIndex[3], lodInfo->meshIndex[4],
        lodInfo->meshIndex[5], lodInfo->meshIndex[6], lodInfo->meshIndex[7], lodInfo->meshIndex[8], lodInfo->meshIndex[9] };
    // bounding box over all primitives of a LOD mesh
    auto meshBox = [&](MeshInfoIndex index, float& minX, float& maxX) {
        minX = FLT_MAX;
        maxX = -FLT_MAX;
        while (index.isValid()) {
            GPUMeshInfo* info = engine->mstore.getGPUMeshInfo(index);
            minX = std::min(minX, info->boundingBox.min.x);
            maxX = std::max(maxX, info->boundingBox.max.x);
            index = info->next;
        }
    };

    // create the preview objects, or reuse them if they already exist for this LOD set
    const bool reuse = displayParams.lodPreviewFirstMesh == lodMeshes[0] && !displayParams.lodPreviewObjects.empty();
    if (!reuse) {
        displayParams.lodPreviewObjects.clear();
        MeshFlagsCollection flags;
        flags.setFlag(MeshFlags::MESHLET_GENERATE);
        flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
        for (int i = 0; i < 10; i++) {
            if (!lodMeshes[i].isValid()) {
                displayParams.lodPreviewObjects.push_back(-1);
                continue;
            }
            SceneObject* object = engine->mstore.addObject(lodMeshes[i], vec3(0.0f), flags);
            if (object == nullptr) {
                ErrorTimed("View Side by Side: failed to create LOD object");
                displayParams.lodPreviewObjects.clear();
                return;
            }
            object->scale = vec3(1.0f);
            displayParams.lodPreviewObjects.push_back(static_cast<int>(engine->mstore.getMovingSceneObjectCount()) - 1);
        }
        displayParams.lodPreviewFirstMesh = lodMeshes[0];
    }

    // disable all other moving objects, enable the preview ones
    const size_t movingCount = engine->mstore.getMovingSceneObjectCount();
    for (size_t i = 0; i < movingCount; i++) {
        const bool isPreview = std::find(displayParams.lodPreviewObjects.begin(), displayParams.lodPreviewObjects.end(), static_cast<int>(i)) != displayParams.lodPreviewObjects.end();
        SceneObject* so = engine->mstore.getMovingSceneObject(static_cast<int>(i));
        if (isPreview) {
            so->flags.clearFlag(MeshFlags::RENDER_DISABLE);
        } else {
            so->flags.setFlag(MeshFlags::RENDER_DISABLE);
        }
        ModelIndex mi = so->index;
        while (mi.isValid()) {
            GPUModel* model = engine->mstore.getGPUModel(so, mi);
            if (isPreview) model->flags &= ~PBRShader::MODEL_RENDER_FLAG_DISABLE;
            mi = model->next;
        }
    }

    // LOD 0 is centered at x = 0, higher LODs follow along +x using their bounding box widths
    const float gapFactor = 0.0f;
    float previousRight = 0.0f;
    float previousWidth = 0.0f;
    bool first = true;
    for (int i = 0; i < 10; i++) {
        const int movingIndex = displayParams.lodPreviewObjects[i];
        if (movingIndex < 0) continue;
        float minX, maxX;
        meshBox(lodMeshes[i], minX, maxX);
        const float width = maxX - minX;
        const float localCenter = (minX + maxX) * 0.5f;
        float targetCenter = 0.0f;
        if (first) {
            first = false;
            previousRight = width * 0.5f;
        } else {
            const float gap = gapFactor * std::max(width, previousWidth);
            targetCenter = previousRight + gap + width * 0.5f;
            previousRight = targetCenter + width * 0.5f;
        }
        previousWidth = width;
        SceneObject* so = engine->mstore.getMovingSceneObject(movingIndex);
        so->pos = vec3(targetCenter - localCenter, 0.0f, 0.0f);
    }
    redoAllMovingObjects();
}

void SceneEditor::refreshLodObject()
{
    if (!displayParams.lodObjectKey) {
        displayParams.lodObject = nullptr;
        return;
    }
    const auto [moving, index] = *displayParams.lodObjectKey;
    const size_t count = moving ? engine->mstore.getMovingSceneObjectCount() : engine->mstore.getSceneObjectCount();
    if (index < 0 || static_cast<size_t>(index) >= count) {
        Error("SceneEditor::refreshLodObject: selected scene object no longer exists");
        displayParams.lodObject = nullptr;
        displayParams.lodObjectKey.reset();
        return;
    }
    displayParams.lodObject = moving ? engine->mstore.getMovingSceneObject(index) : engine->mstore.getSceneObject(index);
}

void SceneEditor::redoAllStationaryObjects()
{
    int num = engine->mstore.getSceneObjectCount();
    for (int i = 0; i < num; ++i) {
        SceneObject* so = engine->mstore.getSceneObject(i);
        GPUModel* gpuModel = engine->mstore.getGPUModel(so);
        mat4 baseTransform = mat4(1.0); // get from gltf later
        engine->mstore.prepareGPUModels(so, baseTransform);
        engine->globalRendering.gpuMemory.updateElement(BufferType::Models, *gpuModel, so->index.raw());
        //Log("Re-uploaded stationary object " << i << " at position: " << so->pos.x << ", " << so->pos.y << ", " << so->pos.z << std::endl);
    }
    reInitPBRGraphics(true);
}

void SceneEditor::redoAllMovingObjects()
{
    int num = engine->mstore.getMovingSceneObjectCount();
    for (int i = 0; i < num; ++i) {
        SceneObject* so = engine->mstore.getMovingSceneObject(i);
        GPUModel* gpuModel = engine->mstore.getGPUModel(so);
        mat4 baseTransform = mat4(1.0); // get from gltf later
        engine->mstore.prepareGPUModels(so, baseTransform);
        engine->globalRendering.gpuMemory.updateElement(BufferType::ModelsMoving, *gpuModel, so->index.raw());
        engine->mstore.updateMovingModelParams(so);
    }
    reInitPBRGraphics(true);
}

void SceneEditor::loadNewMeshFile(string meshFilePathName)
{
    MeshFlagsCollection flags;
    flags.setFlag(MeshFlags::MESHLET_GENERATE);
    if (displayParams.lodMode) {
        flags.setFlag(MeshFlags::MESH_TYPE_LOD);
    }
    engine->mstore.loadMesh(meshFilePathName, flags);
    reInitPBRGraphics(true);
}

void SceneEditor::fillStationaryModels()
{
    displayParams.stationaryObjects.clear();
    for (uint32_t i = 0; i < engine->mstore.getSceneObjectCount(); ++i) {
        SceneObject* so = engine->mstore.getSceneObject(i);
        displayParams.stationaryObjects.push_back(*so);
    }
}

void SceneEditor::fillMovingModels()
{
    displayParams.movingObjects.clear();
    for (uint32_t i = 0; i < engine->mstore.getMovingSceneObjectCount(); ++i) {
        SceneObject* so = engine->mstore.getMovingSceneObject(i);
        displayParams.movingObjects.push_back(*so);
    }
}

void SceneEditor::initSunRays()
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

bool SceneEditor::isInsideBox(const glm::vec3& p, const BoundingBox& box)
{
    return p.x >= box.min.x && p.x <= box.max.x &&
        p.y >= box.min.y && p.y <= box.max.y &&
        p.z >= box.min.z && p.z <= box.max.z;
}

LineDef SceneEditor::createRandomSunRay(const BoundingBox& box) const
{
    static thread_local std::mt19937 rng{ std::random_device{}() };
    std::uniform_real_distribution<float> dx(box.min.x, box.max.x);
    std::uniform_real_distribution<float> dy(box.min.y, box.max.y);
    std::uniform_real_distribution<float> dz(box.min.z, box.max.z);

    glm::vec3 start(dx(rng), dy(rng), dz(rng));
    glm::vec3 end = start + sunRayDirection * sunRayLength;
    return LineDef{ start, end, sunRayColor };
}

void SceneEditor::setupSunRays(const glm::vec3& sunDirection, int numberRays, float rayLength, float raySpeed, const glm::vec4& rayColor)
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

void SceneEditor::advanceSunRays(float deltaSeconds, const BoundingBox& simulationBox)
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

void SceneEditor::saveSceneToFile(const std::string& sceneFilePathName)
{
    string filePath = engine->files.findFile(sceneFilePathName, FileCategory::INSTANCE, false, true);
    std::filesystem::path outputPath(filePath);

    nlohmann::json sceneJson;
    sceneJson["objects"] = nlohmann::json::array();

    // Persist current env cube (filename only)
    sceneJson["envCube"] = std::filesystem::path(displayParams.newEnvCubeFileName).filename().string();

    auto vec3ToJson = [](const glm::vec3& v) {
        return nlohmann::json::array({ v.x, v.y, v.z });
        };

    const int stationaryCount = engine->mstore.getSceneObjectCount();
    for (uint32_t i = 0; i < stationaryCount; ++i) {
        SceneObject* so = engine->mstore.getSceneObject(i);
        GPUModel* model = engine->mstore.getGPUModel(so);

        MeshFile meshFile;
        MeshFileEntry meshFileEntry;
        engine->mstore.getFileInfosForMesh(model->meshNumber, meshFile, meshFileEntry);

        sceneJson["objects"].push_back({
            { "moving", false },
            { "meshFile", meshFile.filename },
            { "meshName", meshFileEntry.name },
            { "pos", vec3ToJson(so->pos) },
            { "rot", vec3ToJson(so->rot) },
            { "scale", so->scale.x } // uniform scale persisted as one float
            });
    }

    const int movingCount = engine->mstore.getMovingSceneObjectCount();
    for (uint32_t i = 0; i < movingCount; ++i) {
        SceneObject* so = engine->mstore.getMovingSceneObject(i);
        GPUModel* model = engine->mstore.getGPUModel(so);

        MeshFile meshFile;
        MeshFileEntry meshFileEntry;
        engine->mstore.getFileInfosForMesh(model->meshNumber, meshFile, meshFileEntry);

        sceneJson["objects"].push_back({
            { "moving", true },
            { "meshFile", meshFile.filename },
            { "meshName", meshFileEntry.name },
            { "pos", vec3ToJson(so->pos) },
            { "rot", vec3ToJson(so->rot) },
            { "scale", so->scale.x } // uniform scale persisted as one float
            });
    }

    if (!outputPath.parent_path().empty()) {
        std::error_code ec;
        std::filesystem::create_directories(outputPath.parent_path(), ec); // also ok for existing directories
        if (ec) {
            Error("SceneEditor::saveSceneToFile: failed to create directory: " + outputPath.parent_path().string());
            return;
        }
    }

    std::ofstream outFile(outputPath);
    if (!outFile.is_open()) {
        Error("SceneEditor::saveSceneToFile: failed to open file for writing: " + outputPath.string());
        return;
    }

    outFile << sceneJson.dump(2);
    Log("Scene saved: " << outputPath.string() << std::endl);
}

void SceneEditor::loadSceneFromFile(const std::string& sceneFilePathName)
{
    string filePath = engine->files.findFile(sceneFilePathName, FileCategory::INSTANCE, false, true);
    std::filesystem::path inputPath(filePath);

    std::ifstream inFile(inputPath);
    if (!inFile.is_open()) {
        Error("SceneEditor::loadSceneFromFile: failed to open file for reading: " + inputPath.string());
        return;
    }

    nlohmann::json sceneJson;
    inFile >> sceneJson;

    if (!sceneJson.contains("objects") || !sceneJson["objects"].is_array()) {
        Error("SceneEditor::loadSceneFromFile: invalid scene json format");
        return;
    }

    auto jsonToVec3 = [](const nlohmann::json& j, const char* key, const glm::vec3& fallback) -> glm::vec3 {
        if (!j.contains(key) || !j[key].is_array() || j[key].size() < 3) {
            return fallback;
        }
        return glm::vec3(j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>());
        };

    // Replace scene instead of appending:
    displayParams.lodObject = nullptr;
    displayParams.lodObjectKey.reset();
    displayParams.lodObjectCategories.clear();
    displayParams.lodPreviewObjects.clear();
    displayParams.lodPreviewFirstMesh = MeshInfoIndex::invalid();
    engine->mstore.clearSceneObjects();
    displayParams.stationaryObjects.clear();
    displayParams.movingObjects.clear();

    // Load env cube from scene if available
    const std::string envCube = sceneJson.value("envCube", "");
    if (!envCube.empty()) {
        displayParams.newEnvCubeFileName = envCube;
        loadNewEnvCube(displayParams.newEnvCubeFileName);
    }

    for (const auto& item : sceneJson["objects"]) {
        const bool moving = item.value("moving", false);
        const std::string meshFilePath = item.value("meshFile", "");
        const std::string meshName = item.value("meshName", "");

        if (meshFilePath.empty()) {
            continue;
        }

        MeshFlagsCollection flags;
        flags.setFlag(MeshFlags::MESHLET_GENERATE);
        if (moving) {
            flags.setFlag(MeshFlags::RENDER_TYPE_MOVING);
        }

        MeshFile* meshFile = engine->mstore.loadMesh(meshFilePath, flags);
        if (meshFile == nullptr || meshFile->allMeshes.empty()) {
            continue;
        }

        MeshInfoIndex meshIndex = meshFile->allMeshes[0].meshIndex;
        //for (const auto& entry : meshFile->meshes) {
        //    if (entry.name == meshName) {
        //        meshIndex = entry.meshIndex;
        //        break;
        //    }
        //}

        SceneObject* object = engine->mstore.addObject(meshIndex, glm::vec3(0.0f), flags);
        if (object == nullptr) {
            continue;
        }

        object->flags = flags;
        object->pos = jsonToVec3(item, "pos", glm::vec3(0.0f));
        object->rot = jsonToVec3(item, "rot", glm::vec3(0.0f));

        // Uniform scale: read float (with backward compatibility for old vec3 format)
        float scale = 1.0f;
        if (item.contains("scale")) {
            if (item["scale"].is_number_float() || item["scale"].is_number_integer()) {
                scale = item["scale"].get<float>();
            }
            else if (item["scale"].is_array() && item["scale"].size() >= 1) {
                scale = item["scale"][0].get<float>();
            }
        }
        object->scale = glm::vec3(scale);

        glm::mat4 baseTransform(1.0f);
        GPUModel* gpuModel = engine->mstore.getGPUModel(object);

        engine->mstore.prepareGPUModels(object, baseTransform);

        if (moving) {
            engine->globalRendering.gpuMemory.updateElement(BufferType::ModelsMoving, *gpuModel, object->index.raw());
        }
        else {
            engine->globalRendering.gpuMemory.updateElement(BufferType::Models, *gpuModel, object->index.raw());
        }
    }

    redoAllStationaryObjects();
    redoAllMovingObjects();
    Log("Scene loaded (replaced): " << inputPath.string() << std::endl);
}