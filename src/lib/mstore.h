// new mesh store

#pragma once
struct MInfo {
	int index;
	int lodLevel; // LOD level of this mesh
	MeshFlagsCollection flags; // flags for this mesh
    bool available = false; // whether the mesh is available (loaded)
};

class MStore : public EngineParticipant {
public:
	void init();
    void setLimits(size_t maxMeshes) {
        this->maxMeshes = maxMeshes;
    }
    // load all meshes from glTF file. If already loaded, return pointer to existing MeshFile.
    MeshFile* loadMesh(std::string filename, std::string id, MeshFlagsCollection flags = MeshFlagsCollection());
    // don't use id string - will auto generate one from MeshFile index. If already loaded, return pointer to existing MeshFile.
    MeshFile* loadMesh(std::string filename, MeshFlagsCollection flags = MeshFlagsCollection());
    // check pre-existing id or filename, return pointer to MeshFile if found, nullptr if not found 
    MeshFile* checkMeshFile(std::string filename, std::string);

    // get mesh file a mesh is loaded from:
    MeshFile* getMeshFileForMesh(MeshInfoIndex meshIndex) {
        MeshInfoMetadata* meshInfo = getMeshMetadata(meshIndex);
        MeshFile* meshFile = &meshFiles[meshInfo->meshFileIndex];
        return meshFile;
    }

    int32_t loadedMeshFileCount() const {
        return static_cast<int32_t>(meshFiles.size());
    }

    std::vector<MeshFile> getMeshFiles() const {
        return meshFiles;
    }

    int32_t findMeshFileIndexByID(std::string id) const {
        auto it = meshFileIDs.find(id);
        if (it != meshFileIDs.end()) {
            int index = it->second;
            if (index >= 0 && index < meshFiles.size()) {
                return index;
            }
        }
        return -1;
    }
    int32_t getMeshFileIndexByID(std::string id) const {
        int index = findMeshFileIndexByID(id);
        if (index >= 0) {
            return index;
        }
        Error("MStore::getMeshFileIndexByID: Mesh file ID not found:");
        return -1; // keep compiler happy
    }
    MeshFile* getMeshFileByID(std::string id) {
                return &meshFiles[getMeshFileIndexByID(id)];
    }
    GPUMeshInfo* getGPUMeshInfo(MeshInfoIndex index) ;
    MeshInfoMetadata* getMeshMetadata(MeshInfoIndex index);
    // get first GPUModel - either from stationary or moving model array, depending on SceneObject flags
    GPUModel* getGPUModel(SceneObject* obj);
    // get GPUModel with given index - either from stationary or moving model array, depending on SceneObject flags
    GPUModel* getGPUModel(SceneObject* obj, ModelIndex index);
    // try to find the right model for a given mesh index in the scene object. Returns nullptr if not found.
    ModelIndex getModelIndexForMesh(SceneObject* obj, MeshInfoIndex meshIndex);
    std::string getGPUModelString(SceneObject* obj);
    int getUsedStationaryModelCount() const;
    int getUsedMovingModelCount() const;
    //GPUModel* getGPUMovingModel(int32_t index);
    GPUModelParam* getGPUModelParam(ModelIndex index);
    SceneObject* getSceneObject(int32_t index);
    SceneObject* getMovingSceneObject(int32_t index);
    GPUMaterial* getGPUMaterial(MaterialIndex index);
    GPUFrameParam* getGPUFrameParam(int32_t index);
    GPULodInfo* getGPULodInfo(LodIndex index);
    void getFileInfosForMesh(MeshInfoIndex meshIndex, MeshFile& meshFile, MeshFileEntry& meshFileEntry);
    // upload all meshes during init phase, called from PBRShader
    void uploadAllMeshes();

    // after parsing glTF file, this function will iterate through all meshes and materials and put them
    // into global buffers. All local indices will be converted to global indices.
    void addToGlobalBuffers(const std::vector<GPUMeshInfo>& gpuMeshInfos, const std::vector<MeshInfoMetadata>& gpuMeshMetadata,
                            const std::vector<GPUMaterial>& gpuMaterialInfos, const std::vector<MaterialMetadata>& gpuMaterialMetadata);
    // get the glTF parser instance
    glTF* getGLTF() { return &gltf; }

	glTF gltf;

    // to render an object using meshlets we need:
    // 1. meshlet desc buffer, most important: get global index start for each meshlet
    // 2. global index buffer, which contains indices into the global vertex buffer
    // 3. local index buffer, byte buffer which maps local meshlet vertex index to global index buffer: byte val + global index start is the index where the actual vertex is found
    void calculateMeshlets(GPUMeshInfo* m, uint32_t meshlet_flags, uint32_t vertexLimit = GLEXT_MESHLET_VERTEX_COUNT, uint32_t primitiveLimit = GLEXT_MESHLET_PRIMITIVE_COUNT);

    // objects

    // add a new object to the scene, returns pointer to SceneObject. The mesh_index is the index of the mesh in the global mesh buffer.
    // for moving objects, the MeshFlagsCollection should have the RENDER_TYPE_MOVING flag set.
    // for LOD objects (MeshFlags::MESH_TYPE_LOD) we need to set LOD category. If not passed as parameter we try to get it from material if preset there
    SceneObject* addObject(MeshInfoIndex mesh_index, glm::vec3 pos, MeshFlagsCollection flags = MeshFlagsCollection(), int lodCategory = LOD_CATEGORY_UNUSED);

    // Remove scene objects and reset their model buffers; previously returned object pointers become invalid.
    void clearSceneObjects();

    // apply transform to all models of an object:
    void prepareGPUModels(SceneObject* obj, glm::mat4& baseTransform);

    // Meshlets

    // write meshlet data for all meshes of an MeshFile to <filename>.meshlet, return true if successful
    bool writeMeshletStorageFile(MeshFile* mfile);
    // load meshlet data for all meshes of a collection from file, return true if successful, error if #items and #meshlet data sets do not match
    bool loadMeshletStorageFile(MeshFile* mfile);
    // check meshlet data is available for all meshes of a MeshFile, return true if successful
    bool checkMeshletDataAvailable(MeshFile* mfile);

    // Util methods
    // Generate and register a grid mesh with the given id
    void loadMeshGrid(std::string id, MeshFlagsCollection flags = MeshFlagsCollection(), std::string baseColorTextureId = "", int gridSize = 9, float scale = 1.0f);
    // Generate and register a cylinder mesh with the given id
    void loadMeshCylinder(std::string id, MeshFlagsCollection flags = MeshFlagsCollection(), std::string baseColorTextureId = "", bool produceCrack = false, int segments = 16, int heightDivs = 8, float radius = 1.0f, float height = 2.0f);	// get sorted object list (sorted by type)
    // for on-the-fly generated meshes we need to create internal GPU mesh structures from verts and indices
    MeshInfoIndex createMeshFromVertsAndIndices(std::string id, std::vector<PBRShader::Vertex>& verts, std::vector<uint32_t>& indices, MeshFlagsCollection flags = MeshFlagsCollection(), std::string baseColorTextureId = "");

    // get scene object bounding box in world coords
    void getBoundingBoxWorld(SceneObject* obj, BoundingBox& box);
    // return the mesh bounding box from raw mesh data. No transforms applied. Will never change after initial calculation.
    void getBoundingBox(BoundingBox& box, GPUMeshInfo& meshInfo);
    bool checkBoundingBoxPlausibility(MeshInfoIndex meshIndex);
    void logVertex(const PBRShader::Vertex& v);
    void logTriangleFromGlTF(int num, GPUMeshInfo* mesh);
    // apply fixed colors to all vertices of one meshlet (useful for debugging)
    // may not be totally correct if some vertices are shared between meshlets (color value will be overwritten)
    void applyDebugMeshletColorsToVertices(GPUMeshInfo* mesh);
    // apply same color to all triangles of the meshlets (useful for debugging)
    // this simply marks the meshlet with a debug flag, the actual color is applied in the shader
    void applyDebugMeshletColorsToMeshlets(GPUMeshInfo* mesh);
    void logMeshletStats(GPUMeshInfo* mesh);

    // enable debug graphics for all moving objects
    void debugGraphics(FrameResources& fr,
        bool drawBoundingBox, bool drawVertices, bool drawNormals, bool drawMeshletBoundingBoxes,
        glm::vec4 colorVertices = glm::vec4(1.0f, 0.2f, 0.2f, 1.0f), glm::vec4 colorNormal = glm::vec4(0.2f, 1.0f, 0.2f, 1.0f), glm::vec4 colorBoxes = glm::vec4(1.0f, 1.0f, 0.2f, 1.0f),
        float normalLineLength = 0.25f);
    void debugGraphicsObject(SceneObject* so, FrameResources& fr,
        bool drawBoundingBox, bool drawVertices, bool drawNormals, bool drawMeshletBoundingBoxes,
        glm::vec4 colorVertices, glm::vec4 colorNormal, glm::vec4 colorBoxes,
        float normalLineLength);
    size_t getSceneObjectCount() const {
        return sceneObjects.size();
    }
    size_t getMovingSceneObjectCount() const {
        return movingSceneObjects.size();
    }
    // should be used only in debug builds: validate some internal data structures and Error() if found
    void validate();
    void validateMeshFile(std::string fileName);
    // update all moving model params for scene object.
    void updateMovingModelParams(SceneObject* so);
    // output list of all moaded meshes
    void debugListMeshes();
    void debugListLodsOfFile(MeshFile* mfile);
    // list one LOD Set (up to 10 LODs) and all meshes in it:
    void debugListLodSet(LodMeshInfoMetadata* lodInfo);
    void debugStationaryModels();
private:
    // get stationary GPUModel (internal - users should get model via SceneObject)
    GPUModel* getGPUModel(ModelIndex index);
    // get moving GPUModel (internal - users should get model via SceneObject)
    GPUModel* getGPUMovingModel(ModelIndex index);
    size_t maxMeshes = 0; // maximum number of meshes that can be stored, set setLimits()
    std::optional<std::string> loadFile(std::string filename, std::vector<std::byte>& fileBuffer);

    // some flags may require additional work on the gltf base data, called from loadMesh()
    void handleFlags(GPUMeshInfo& meshInfo, MeshFlagsCollection flags);

    // generate or load meshlet data. will show error log message if meshlet file not found and regenerate == false
    void aquireMeshletData(MeshFile* mfile, bool regenerateMeshletData = false);

    void uploadMesh(GPUMeshInfo* mi);
    // handle gltf file info

    void checkVertexDuplication(GPUMeshInfo* mesh);
    // add a mesh file ID to find MeshFile by name
    void addMeshFileID(std::string id, int32_t index) {
        meshFileIDs[id] = index;
    }
    std::vector<MeshFile> meshFiles; // list of loaded mesh files
    std::map<std::string, int32_t> meshFileIDs; // map from mesh file ID to index in meshFiles

    // maintain a list of mesh metadata for each loaded mesh, used for CPU-side operations
    std::vector<MeshInfoMetadata> meshMetadata;
    std::vector<LodMeshInfoMetadata> lodMeshMetadata;
    void validateLods(MeshFile* mfile);
    void validateLod(LodMeshInfoMetadata& lodInfo);

    // maintain a list of scene objects. Used only on CPU-side
    std::vector<SceneObject> sceneObjects;
    std::vector<SceneObject> movingSceneObjects;
    SceneObject* addSceneObject();
    SceneObject* addMovingSceneObject();

    // no checks, directly access cpp buffer
    GPUMeshInfo* getGPUMeshInfoInternal(MeshInfoIndex index);
    // go through main meshes and determine LOD infos
    void collectLodInfosX(MeshFile* mfile);
    void collectLodInfos(MeshFile* mfile);
    void debugGraphicsPrimitive(GPUModel* model, MeshInfoMetadata* meta, FrameResources& fr,
        bool drawBoundingBox, bool drawVertices, bool drawNormals, bool drawMeshletBoundingBoxes,
        glm::vec4 colorVertices, glm::vec4 colorNormal, glm::vec4 colorBoxes,
        float normalLineLength);

    static uint32_t meshFlagsToShaderFlags(MeshFlagsCollection flags) {
        uint32_t shaderFlags = 0;
        if (flags.hasFlag(MeshFlags::MESH_TYPE_NO_TEXTURES)) {
            shaderFlags |= PBRShader::MODEL_RENDER_FLAG_USE_VERTEX_COLORS; // no textures, use vertex colors
        }
        if (flags.hasFlag(MeshFlags::MESHLET_DEBUG_COLORS)) {
            shaderFlags |= PBRShader::MODEL_RENDER_FLAG_USE_VERTEX_COLORS; // no textures, use vertex colors
        }
        if (flags.hasFlag(MeshFlags::RENDER_DISABLE)) {
            shaderFlags |= PBRShader::MODEL_RENDER_FLAG_DISABLE;
        }
        if (flags.hasFlag(MeshFlags::MESH_TYPE_LOD)) {
            shaderFlags |= PBRShader::MODEL_RENDER_FLAG_GPU_LOD;
        }
        return shaderFlags;
    }

};