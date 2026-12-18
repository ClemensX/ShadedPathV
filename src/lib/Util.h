#pragma once

// forward declarations:
class ThreadResources;
struct LineDef;
class World;
struct GPUMeshInfo;
class MStore;

// vulkan extensions function pointers:
/* Put this somewhere in a header file and include it alongside (and after) vulkan.h: */
extern PFN_vkCmdDrawMeshTasksEXT vkCmdDrawMeshTasksEXT_;
// This #define lets you call the function the same way as if it was coming from the vulkan.h header
#define vkCmdDrawMeshTasksEXT vkCmdDrawMeshTasksEXT_

namespace Colors {
    const glm::vec4 xm{ 1.0f, 0.0f, 1.0f, 1.0f };
    const glm::vec4 White = { 1.0f, 1.0f, 1.0f, 1.0f };
    const glm::vec4 Black = { 0.0f, 0.0f, 0.0f, 1.0f };
    const glm::vec4 Red = { 1.0f, 0.0f, 0.0f, 1.0f };
    const glm::vec4 Green = { 0.0f, 1.0f, 0.0f, 1.0f };
    const glm::vec4 Blue = { 0.0f, 0.0f, 1.0f, 1.0f };
    const glm::vec4 Yellow = { 1.0f, 1.0f, 0.0f, 1.0f };
    const glm::vec4 Cyan = { 0.0f, 1.0f, 1.0f, 1.0f };
    const glm::vec4 Magenta = { 1.0f, 0.0f, 1.0f, 1.0f };

    const glm::vec4 Silver = { 0.75f, 0.75f, 0.75f, 1.0f };
    const glm::vec4 LightSteelBlue = { 0.69f, 0.77f, 0.87f, 1.0f };
};

struct BoundingBoxCorners {
    glm::vec3 corners[8];
};

class Util : public EngineParticipant
{
public:
    // GB (float) <-> Bytes (utin64_t) conversion
    static float bytesToGB(uint64_t bytes) {
        return (float)bytes / (1024.0f * 1024.0f * 1024.0f);
    }
    static uint64_t gbToBytes(float gb) {
        return (uint64_t)(gb * 1024.0f * 1024.0f * 1024.0f);
    }
    // pretty print an arbitrary byte length
    static std::string bytesToString(uint64_t bytes) {
        if (bytes < 1024) return std::to_string(bytes) + " B";
        else if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KB";
        else if (bytes < 1024 * 1024 * 1024) return std::to_string(bytes / (1024 * 1024)) + " MB";
        else return std::to_string(bytes / (1024 * 1024 * 1024)) + " GB";
    }

    // get bytes per pixel from vulkan image format
    uint32_t getBytesPerPixel(VkFormat format);
    bool isCompressedFormat(VkFormat format);

    // write simple image formats

    // write ppm image (usually screenshots), can be opened with GIMP
    // written ppm is in binary format RGB, 8 bit per channel
    void writePPM(std::string filename, const char* imagedata, uint64_t width, uint64_t height, uint64_t rowPitch, bool colorSwizzle);

    // write 32 bit float heightmap image as raw image (no header data)
    void writeHeightmapRaw(std::vector<glm::vec3> &points);

    // write to in memory image data (for debugging / testing)
    // image is in format BGRA, 8 bit per channel
    void writeRawImageTestData(GPUImage& img, int type);
    void writeRawImagePixel(GPUImage& img, int x, int y, glm::vec4 color);

    // if you construct a skybox you need to be sure the edges of the view cube are still within far plane.
    // this calculates the maximum (half) cube edge size you can use (see CubeShader)
    static float getMaxCubeViewDistanceFromFarPlane(float f) {
        return sqrt((f * f) / 3.0f);
    }
    // calculate standard model to world transform matrix from position, scale and rotation. Be careful: this does not take base mesh transform into account!
    static void calculateStandardModelTransform(glm::mat4& modelToWorld, glm::vec3 position, glm::vec3 scale, glm::vec3 rotation);
    // recalculate bounding box, call this after resizing an object, make sure to pass object BB, not from the mesh!
    static void recalculateBoundingBox(glm::mat4 toWorld, BoundingBox& box);
    // extract the 8 corner vertices from a BB
    static void extractBoundingBoxCorners(BoundingBox& box, BoundingBoxCorners& corners);
    // calculate bounding box to world coords into corners
    static void calculateBoundingBox(glm::mat4 toWorld, BoundingBox& box, BoundingBoxCorners& corners);
    static void drawBoundingBox(std::vector<LineDef>& boxes, BoundingBox& box, BoundingBoxCorners& boundingBoxCorners, glm::mat4 modelToWorld, glm::vec4 color);
    static void drawBoxFromAxes(std::vector<LineDef>& boxes, glm::vec3* axes);
    static void drawMeshAsLines(std::vector<LineDef>& lines, const std::vector<PBRVertex>& vertices, const std::vector<uint32_t>& indices, glm::vec4 color = Colors::White, glm::mat4 modelToWorld = glm::mat4(1.0f));
    static void printCStringList(std::vector<const char*>& exts) {
        for (uint32_t i = 0; i < exts.size(); i++) {
            Log("  " << exts[i] << std::endl);
        }
    };
    static void printMatrix (glm::mat4 m) {
        Log("matrix 1.row: " << m[0][0] << " " << m[0][1] << " " << m[0][2] << " " << m[0][3] << std::endl);
        Log("matrix 2.row: " << m[1][0] << " " << m[1][1] << " " << m[1][2] << " " << m[1][3] << std::endl);
        Log("matrix 3.row: " << m[2][0] << " " << m[2][1] << " " << m[2][2] << " " << m[2][3] << std::endl);
        Log("matrix 4.row: " << m[3][0] << " " << m[3][1] << " " << m[3][2] << " " << m[3][3] << std::endl);
    };
    static std::string decodeVulkanVersion(uint32_t version) {
        std::string s;
        s = s + ("") + std::to_string(VK_API_VERSION_MAJOR(version)) + "." + std::to_string(VK_API_VERSION_MINOR(version)) + "." + std::to_string(VK_API_VERSION_PATCH(version));
        return s;
    }
    static const char* decodeDeviceType(uint32_t type) {
        switch (type) {
        case 0: return "VK_PHYSICAL_DEVICE_TYPE_OTHER";
        case 1: return "INTEGRATED_GPU";
        case 2: return "DISCRETE_GPU";
        case 3: return "VIRTUAL_GPU";
        case 4: return "CPU";
        default: return "n/a";
        };
    }

    static std::string getImageFileTypeFromRawBytes(const unsigned char* bytes, size_t size);

    // debug info for MeshInfo output
    static std::string to_string(const GPUMeshInfo& info);

    Util(ShadedPathEngine* s) {
        Log("Util c'tor\n");
        engine = s;
    };

    ~Util() {};

    // create debug name by appending a number to the given name
    std::string createDebugName(const char* name, int number);

    // name vulkan objects. used to identify them in debug message from validation layer
    // general purpost method that can be used foe all object types
    void debugNameObject(uint64_t object, VkObjectType objectType, const char* name);

    // debug name command buffers
    void debugNameObjectCommandBuffer(VkCommandBuffer cbuf, const char* name) {
        debugNameObject((uint64_t)cbuf, VK_OBJECT_TYPE_COMMAND_BUFFER, name);
    }
    // debug name command buffers
    void debugNameObjectBuffer(VkBuffer buf, const char* name) {
        debugNameObject((uint64_t)buf, VK_OBJECT_TYPE_BUFFER, name);
    }
    // debug name command buffers
    void debugNameObjectDeviceMemory(VkDeviceMemory m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_DEVICE_MEMORY, name);
    }
    // debug name descriptor set layout
    void debugNameObjectDescriptorSetLayout(VkDescriptorSetLayout m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT, name);
    }
    // debug name descriptor set
    void debugNameObjectDescriptorSet(VkDescriptorSet m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_DESCRIPTOR_SET, name);
    }
    // debug name event
    void debugNameObjectEvent(VkEvent m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_EVENT, name);
    }
    // debug name fence
    void debugNameObjectFence(VkFence m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_FENCE, name);
    }
    // debug name semaphore
    void debugNameObjectSemaphore(VkSemaphore m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_SEMAPHORE, name);
    }
    // debug name shader module
    void debugNameObjectShaderModule(VkShaderModule m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_SHADER_MODULE, name);
    }
    // debug name shader module
    void debugNameObjectImage(VkImage m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_IMAGE, name);
    }
    // debug name command pool
    void debugNameObjectCommandPool(VkCommandPool m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_COMMAND_POOL, name);
    }
    // debug name command pool
    void debugNameObjectDescriptorPool(VkDescriptorPool m, const char* name) {
        debugNameObject((uint64_t)m, VK_OBJECT_TYPE_DESCRIPTOR_POOL, name);
    }
    static std::wstring string2wstring(const std::string& s) {
        std::wstringstream wss;
        wss << s.c_str();
        std::wstring wstr = wss.str();
		return wstr;
    }

    void warn(std::string msg);

    // Generate 256 diverse colors
    std::vector<glm::vec4> generateColorPalette256();
    // Helper: HSV to RGB conversion
    glm::vec3 hsv2rgb(float h, float s, float v);
    glm::vec4 getRandomColor();
    // Bit-reversal permutation for 8 bits

    // Generates a regular grid mesh (plane) with the given size and divisions.
    static void GenerateGridMesh(
        int gridSize,
        std::vector<PBRVertex>& vertices,
        std::vector<uint32_t>& indices,
        float scale = 1.0f);

    struct SimpleVertex {
        glm::vec3 pos;
    };

    // Quantize a float in [sceneMin, sceneMax] to 8 bits
    static inline uint8_t quantize(float value, float sceneMin, float sceneMax) {
        float normalized = (value - sceneMin) / (sceneMax - sceneMin);
        normalized = std::clamp(normalized, 0.0f, 1.0f);
        return static_cast<uint8_t>(normalized * 255.0f + 0.5f);
    }

    // Pack bounding box into 48 bits
    static uint64_t packBoundingBox48(BoundingBox& boxMeshlet, BoundingBox boxObject) {
        return packBoundingBox48(boxMeshlet.min, boxMeshlet.max, boxObject.min, boxObject.max);
    };

    static uint64_t packBoundingBox48(const glm::vec3& min, const glm::vec3& max,
        const glm::vec3& sceneMin, const glm::vec3& sceneMax) {
        auto quantizeBound = [](float value, float lower, float upper, bool isMin) -> uint8_t {
            if (lower == upper) return 0;
            const double normalized = (double(value) - lower) / (double(upper) - lower);
            const double scaled = std::clamp(normalized, 0.0, 1.0) * 255.0;
            // Leave an extra quantization step for floating-point dequantization error.
            const double outward = isMin ? std::floor(scaled) - 1.0 : std::ceil(scaled) + 1.0;
            return static_cast<uint8_t>(std::clamp(outward, 0.0, 255.0));
        };
        uint64_t packed = 0;
        packed |= uint64_t(quantizeBound(min.x, sceneMin.x, sceneMax.x, true)) << 0;
        packed |= uint64_t(quantizeBound(min.y, sceneMin.y, sceneMax.y, true)) << 8;
        packed |= uint64_t(quantizeBound(min.z, sceneMin.z, sceneMax.z, true)) << 16;
        packed |= uint64_t(quantizeBound(max.x, sceneMin.x, sceneMax.x, false)) << 24;
        packed |= uint64_t(quantizeBound(max.y, sceneMin.y, sceneMax.y, false)) << 32;
        packed |= uint64_t(quantizeBound(max.z, sceneMin.z, sceneMax.z, false)) << 40;
        return packed;
    }

    static void unpackBoundingBox48(uint64_t packed, BoundingBox& boxMeshlet, BoundingBox& boxObject)
    {
        return unpackBoundingBox48(packed, boxObject.min, boxObject.max, boxMeshlet.min, boxMeshlet.max);
    }

    static void unpackBoundingBox48(
        uint64_t packed,
        const glm::vec3& sceneMin,
        const glm::vec3& sceneMax,
        glm::vec3& outMin,
        glm::vec3& outMax)
    {
        auto dequantize = [](uint8_t q, float sceneMin, float sceneMax) -> float {
            if (q == 0) return sceneMin;
            if (q == 255) return sceneMax;
            float normalized = q / 255.0f;
            return (1.0f - normalized) * sceneMin + normalized * sceneMax;
            };

        uint8_t minX = (packed >> 0) & 0xFF;
        uint8_t minY = (packed >> 8) & 0xFF;
        uint8_t minZ = (packed >> 16) & 0xFF;
        uint8_t maxX = (packed >> 24) & 0xFF;
        uint8_t maxY = (packed >> 32) & 0xFF;
        uint8_t maxZ = (packed >> 40) & 0xFF;

        outMin.x = dequantize(minX, sceneMin.x, sceneMax.x);
        outMin.y = dequantize(minY, sceneMin.y, sceneMax.y);
        outMin.z = dequantize(minZ, sceneMin.z, sceneMax.z);
        outMax.x = dequantize(maxX, sceneMin.x, sceneMax.x);
        outMax.y = dequantize(maxY, sceneMin.y, sceneMax.y);
        outMax.z = dequantize(maxZ, sceneMin.z, sceneMax.z);
    }

    // Generates a cylinder mesh with the given parameters.
    static void GenerateCylinderMesh(
        int segments,
        int heightDivs,
        float radius,
        float height,
        std::vector<PBRVertex>& vertices,
        std::vector<uint32_t>& indices,
        bool produceCrack = false);
    // basic checks for vertices and indices
    // - vertices should not be empty
    // - indices should not be empty
    // - indices should not contain duplicates
    // - indices should not reference out of bounds vertices
    static bool verifyMesh(std::vector<PBRVertex>& vertices, std::vector<uint32_t>& indices);
    static bool verifyMesh(std::vector<SimpleVertex>& vertices, std::vector<uint32_t>& indices);

    // Calculates the LOD index based on the given lod distances and current distance.
    // lod: array of LOD distances (lod[1]..lod[9]), lod[0] is unused.
    // distance: current camera-to-object distance.
    // Returns: LOD index in range 0..9 (0 = closest, 9 = farthest).
    static int calculateLODIndex(const float lod[10], float distance) {
        // LOD 0 is always used for distance < lod[1]
        for (int i = 9; i >= 1; --i) {
            if (distance >= lod[i]) {
                return i;
            }
        }
        return 0;
    }

    // Generate extensive markdown formatted log of major GPU structures
    // includes: Meshes, MeshCollections, DynamicModelUBO, Meshlet info, GPU addresses
    void logGPUStructuresMarkdown(std::string filename = "");

    static void debugMaterial(MStore* mstore, MaterialIndex materialIndex);

    // UI helpers
    static std::vector<std::string> getFilesMatchingPattern(const std::filesystem::path& folder, const std::string& pattern);

private:
    static uint8_t bit_reverse8(uint8_t n) {
        n = (n & 0xF0) >> 4 | (n & 0x0F) << 4;
        n = (n & 0xCC) >> 2 | (n & 0x33) << 2;
        n = (n & 0xAA) >> 1 | (n & 0x55) << 1;
        return n;
    }
    void initializeDebugFunctionPointers();
    //PFN_vkDebugMarkerSetObjectNameEXT pfnDebugMarkerSetObjectNameEXT = nullptr;Add commentMore actions
    PFN_vkSetDebugUtilsObjectNameEXT pfnDebugUtilsObjectNameEXT = nullptr;
    int imageCounter = 0;
    std::string last_warn_msg;
};

class LogfileScanner
{
public:
    LogfileScanner();
    bool assertLineBefore(std::string before, std::string after);
    // search for line in logfile and return line number, -1 means not found
    // matching line beginnings is enough
    int searchForLine(std::string line, int startline = 0);
private:
    std::vector<std::string> lines;
};

// https://github.com/opengl-tutorials/ogl/blob/master/common/quaternion_utils.cpp
class MathHelper {
public:
    // Returns a quaternion such that q*start = dest
    static glm::quat RotationBetweenVectors(glm::vec3 start, glm::vec3 dest);

    // Returns a quaternion that will make your object looking towards 'direction'.
    // Similar to RotationBetweenVectors, but also controls the vertical orientation.
    // This assumes that at rest, the object faces +Z.
    // Beware, the first parameter is a direction, not the target point !
    static glm::quat LookAt(glm::vec3 direction, glm::vec3 desiredUp);

    // Extract the axis and angle of rotation from a given quaternion
    static void getAxisAngleFromQuaternion(const glm::quat& q, glm::vec3& axis, float& angle);

    // Returns random float in [0, 1).
    static float RandF()
    {
        return (float)(rand()) / (float)RAND_MAX;
    }

    // Returns random float in [a, b).
    static float RandF(float a, float b)
    {
        return a + RandF() * (b - a);
    }

    // check if a 4x4 matrix is valid (no NaN or Inf values, and has a non-zero determinant)
    // also zero matrix will be considered invalid (it also has a determinant of 0)
    static bool isValidMatrix(const glm::mat4& matrix) {
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row)
                if (!std::isfinite(matrix[col][row]))
                    return false;

        glm::dmat3 linear(matrix);
        for (int col = 0; col < 3; ++col) {
            double length = glm::length(linear[col]);
            if (length == 0.0) return false;
            linear[col] /= length;
        }

        return std::abs(glm::determinant(linear)) > 1e-6;
    }
};

// Spatial data for creating hightmap, tailored for Diamond-square algorithm
// all points are NAN initially, only non-NAN values will be considered valid
// only after very last diamond-square step all NANs will be gone
// https://en.wikipedia.org/wiki/Diamond-square_algorithm
class Spatial2D {
public:
    Spatial2D() {};
    Spatial2D(int N2plus1); // TODO rewrite to be re-usable for any size

    // reset all datastructures to new size
    void resetSize(int N2plus1); 

    // total number of elements
    int size() {
        return heightmap_size;
    }
    // set height of one point
    void setHeight(int x, int y, float height);

    // get all lines of current heightmap. Used to draw the current iteration with simple lines.
    // all NAN points will be omitted, but still may form a line: p1--NAN--NAN--NAN--p2 will draw line p1--p2
    void getLines(std::vector<LineDef> &lines);
    // get all points of heightmap as vec3
    void getPoints(std::vector<glm::vec3>& points);
    // recalculate lines from 0-max index to world coordinates
    void adaptLinesToWorld(std::vector<LineDef>& lines, World &world);
    // perform diamond-square. Corner points need to have been set before calling this.
    // number of steps can be specified. 0 is only setup points, -1 is all steps
    // heightmap line 0 is at (-halfsize, h, -halfsize) to (halfsize, h, -halfsize)
    // randomMagnitude is initial range of random value added to calculated points
    // RandomDampening is a factor by which the dampeningMagnitude will be made smaller after each step (1 .. 0.933)
    void diamondSquare(float randomMagnitude, float randomDampening, int seed = 1, int steps = -1);
    // check that every point is set (no more NAN elements). This means we have a full heightmap
    bool isAllPointsSet();

private:
    int sidePoints = 0;
    float* h = nullptr;

    // return index into 1 dimensional height array from coords:
    int index(int x, int y);
    // one step of diamond square. squareWidth is segments, not points!
    void diamondSquareOneStep(float randomMagnitude, float randomDampening, int squareWidth);
    void diamondStep(float randomMagnitude, float randomDampening, int squareWidth);
    void squareStep(float randomMagnitude, float randomDampening, int squareWidth);
    float getAverageDiamond(int center_x, int center_y, int half);
    float getAverageSquare(int center_x, int center_y, int half);
    // return height value, NAN if outside boundaries
    float getHeightSave(int center_x, int center_y, int half);
    int heightmap_size = 0;
};

class Mover {
public:
    glm::vec3 position;
    glm::vec3 rotationAxis;
    float rotationSpeed;

    Mover(glm::vec3 pos, glm::vec3 axis, float speed) : position(pos), rotationAxis(axis), rotationSpeed(speed) {};

    void moveCircle(float deltaTime) {
        float angle = deltaTime * rotationSpeed;
        glm::mat4 rotationMatrix = glm::rotate(glm::mat4(1.0f), glm::radians(angle), rotationAxis);
        position = glm::vec3(rotationMatrix * glm::vec4(position, 1.0f));
    }

};

class StringIntMap {
public:
    // Add a string-int pair to the map
    void add(const std::string& key, int value) {
        map[key] = value;
    }

    // Get the int value associated with a string
    // Throws std::out_of_range if the key is not found
    int get(const std::string& key) const {
        return map.at(key);
    }

    // Check if a string is in the map
    bool contains(const std::string& key) const {
        return map.find(key) != map.end();
    }

    // Remove a string from the map
    void remove(const std::string& key) {
        map.erase(key);
    }

private:
    std::unordered_map<std::string, int> map;
};

// Simple k-d tree node for 3D points
struct KDTreeNode {
    glm::vec3 pos;
    uint32_t index; // index into your vertex array
    bool used = false;
    KDTreeNode* left = nullptr;
    KDTreeNode* right = nullptr;
};

class KDTree3D {
public:
    KDTree3D(const std::vector<glm::vec3>& points);
    ~KDTree3D();

    // Mark a vertex as used by its index
    void markUsed(uint32_t idx);

    // Find nearest unused vertex to 'query'
    uint32_t nearestUnused(const glm::vec3& query, float* outDist = nullptr) const;

private:
    std::vector<KDTreeNode*> nodePtrs;
    KDTreeNode* root = nullptr;
    void free(KDTreeNode* node);

    KDTreeNode* build(std::vector<KDTreeNode*>& nodes, int depth, int start, int end);
    void markUsed(KDTreeNode* node, uint32_t idx);
    void nearestUnused(KDTreeNode* node, const glm::vec3& query, int depth, float& bestDist, uint32_t& bestIdx) const;
};

// a simple 2d map to store arbitrary element types. It is fixed size to avoid dynamic memory allocations
template<typename T>
class FixedSizeMap2D {
public:
    FixedSizeMap2D(int width, int height, T defaultValue = T{})
        : width(width), height(height), defaultValue(defaultValue), data(width * height, defaultValue) {
    }

    T get(int x, int y) const {
        checkAccess(x, y);
        int pos = y * width + x;
        return data[pos];
    }

    void set(int x, int y, T value) {
        checkAccess(x, y);
        int pos = y * width + x;
        data[pos] = value;
    }

    int getWidth() const { return width; }
    int getHeight() const { return height; }
    T defaultValue;

private:
    int width;
    int height;
    std::vector<T> data;
    
    // check access bounds
    void checkAccess(int x, int y) const {
        if (x < 0 || x >= width || y < 0 || y >= height) {
            throw std::out_of_range("FixedSizeMap2D: Coordinates out of bounds");
        }
    }
};

// Convenience alias for int storage (backward compatibility)
//using FixedSizeIntMap2D = FixedSizeMap2D<int>;

// a map to store collection mesh indices per LOD / primitive, fixed size for efficiency, error checking for out-of-bounds access
class LodPrimitiveMap : public FixedSizeMap2D<int> {
public:
    // 10 LOD levels (height), with 100 primitives max (width)
    LodPrimitiveMap() : FixedSizeMap2D<int>(100, 10, -1) {
        // initialize all to defaultValue
        for (int y = 0; y < getHeight(); ++y) {
            for (int x = 0; x < getWidth(); ++x) {
                set(y, x, FixedSizeMap2D<int>::defaultValue);
            }
        }
        majorMeshCount = 0; // should be 10
        maxPrimCount = 0;   // should be > 0
    }

    int get(int lodLevel, int meshIndex) const {
        return FixedSizeMap2D<int>::get(meshIndex, lodLevel);
    }

    int getMajorMeshCount() const {
        return majorMeshCount;
    }

    int getMaxPrimCount() const {
        return maxPrimCount;
    }

    void set(int lodLevel, int primitiveCount, int collMeshIndex) {
        FixedSizeMap2D<int>::set(primitiveCount, lodLevel, collMeshIndex);
        if (lodLevel + 1 > majorMeshCount) {
            majorMeshCount = lodLevel + 1;
        }
        if (primitiveCount + 1 > maxPrimCount) {
            maxPrimCount = primitiveCount + 1;
        }
    }

    void logContents() const {
        Log("LodPrimitiveMap contents:\n");
        for(int lodLevel = 0; lodLevel < majorMeshCount; ++lodLevel) {
            Log("LOD " << lodLevel << ": collection Mesh Indices: ");
            for (int primCount = 0; primCount < getWidth(); ++primCount) {
                int collMeshIndex = get(lodLevel, primCount);
                if (collMeshIndex >= 0) Log(collMeshIndex << " ");
            }
            Log("\n");
        }
    }
private:
    int majorMeshCount = 0;
    int maxPrimCount = 0;
};