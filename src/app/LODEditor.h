#pragma once

#include "LODEditorLodDefinitions.h"
#include "LODEditorObjectSelection.h"

struct LODEditorObjectParams
{
    std::string name;
    std::string meshFile;
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 rotation = glm::vec3(0.0f);
    glm::vec3 scale = glm::vec3(1.0f);
};

struct LODEditorDisplayParams
{
    LODEditorDisplayParams();

    std::string statusError;
    double statusErrorUntil = 0.0;
    double statusErrorDuration = 10.0; // seconds

    bool showSunBeams = false;
    bool sunBeamsInitialized = false;

    int selectedLoadedMeshFileLine = -1;
    std::optional<MeshInfoIndex> requestedLodMesh;
    int requestedLodFile = -1;

    // environment cube handling:
    bool showEnvCubeDialog = false;
    std::vector<std::string> files;
    std::string filePattern = "";
    int selectedLine = -1;
    // results:
    bool loadNewEnvCube = false; // signal to load new file
    std::string newEnvCubeFileName; // name of new file to load

    // mesh file dialog handling:
    bool showAddMeshFileDialog = false;
    bool loadNewMeshFile = false;
    std::string newMeshFileName;

    // LOD definition edits are editor-only and are not saved.
    SceneObject* lodObject = nullptr;
    std::optional<std::pair<bool, int>> lodObjectKey; // moving flag and scene object index
    std::vector<LodMeshInfoMetadata> lodObjectMeshes;
    std::string lodObjectName;
    std::vector<LodEditorPrimitiveResult> lodPrimitiveResults;
    std::string lodSimulationError;
    bool simulateLod = true;
    bool gpuLodCompatible = false;
    bool showLodObjectDialog = false;
    bool showLodDefinitionsWindow = false;
    std::vector<LODEditorLodDefinition> lodDefinitions;
    size_t selectedLodDefinition = 0;
    std::map<std::pair<bool, int>, size_t> lodObjectCategories;

    // debug graphics UI params:
    bool showBoundingBoxes = false;
    bool showMeshletBoundingBoxes = false;
    bool showNormals = false;
    bool showMeshVertices = false;
    float normalLineLength = 0.25f;
    glm::vec4 meshVertexColor = glm::vec4(1.0f, 0.2f, 0.2f, 1.0f);
    glm::vec4 normalColor = glm::vec4(0.2f, 1.0f, 0.2f, 1.0f);
    glm::vec4 boundingBoxColor = glm::vec4(1.0f, 1.0f, 0.2f, 1.0f);
};

// Display Logo. May be used while big game loads in the background
class LODEditor : public ShadedPathApplication, public AppSupport
{
public:
    void run(ContinuationInfo* cont) override;
    // called from main thread
    void init();
    void mainThreadHook() override;
    // prepare drawing, guaranteed single thread
    void prepareFrame(FrameResources* fi) override;
    // draw from multiple threads
    void drawFrame(FrameResources* fi, int topic, DrawResult* drawResult) override;
    // present or dump to file
    void postFrame(FrameResources* fi) override;
    // process finished frame
    void processImage(FrameResources* fi) override;
    bool shouldClose() override;
    void handleInput(InputState& inputState) override;
    void buildCustomUI() override;
private:
    std::string assetFolderName = "data";
    World world;
    bool shouldStopEngine = false;
    LODEditorDisplayParams displayParams;
    void loadNewEnvCube(std::string textureFileName);
    GPUFrameParam frameParam;
    void loadNewMeshFile(std::string meshFilePathName);
    void selectLodObject(int meshFileIndex, MeshInfoIndex meshIndex);
    void showLodObjectDialog();
    void initSunRays();
    PBRShader::LightSource ls;
    // after changing meshes, objects or env cube we must re-init the PBR graphics.
    // This is NOT something you do in regular gameplay, because it will pause frame rendering until all is updated
    void reInitPBRGraphics(bool redoCommandBuffers);

    // --- Sun ray data ---
    std::vector<LineDef> sunRays;
    glm::vec3 sunRayDirection = glm::vec3(0.0f, -1.0f, 0.0f);
    glm::vec4 sunRayColor = glm::vec4(1.0f);
    float sunRayLength = 25.0f;
    float sunRaySpeed = 8.0f;
    BoundingBox sunRayBox{};
    // --- Sun ray simulation ---
    void setupSunRays(const glm::vec3& sunDirection, int numberRays, float rayLength, float raySpeed, const glm::vec4& rayColor);
    void advanceSunRays(float deltaSeconds, const BoundingBox& simulationBox);
    LineDef createRandomSunRay(const BoundingBox& box) const;
    static bool isInsideBox(const glm::vec3& p, const BoundingBox& box);
    void ErrorTimed(const std::string& msg) {
        displayParams.statusError = msg;
        displayParams.statusErrorUntil = ImGui::GetTime() + displayParams.statusErrorDuration;
    }
};