#include "mainheader.h"

using namespace std;
using namespace glm;

void WorldCreator::load(const std::string& filepath)
{
    biomeObjects = wcil::WorldCreatorInstanceLoader::LoadInstanceInfo(filepath);
    // make sure we have unique asset names (not always the case in WC exports)
    std::set<std::string> existingNames;
    for (auto& biome : biomeObjects) {
        std::string originalName = biome.Name;
        int suffix = 1;
        while (existingNames.find(biome.Name) != existingNames.end()) {
            biome.Name = originalName + "_" + std::to_string(suffix);
            suffix++;
        }
        existingNames.insert(biome.Name);
    }
}

void WorldCreator::loadBiomeCSVData(const std::string& csvDir, wcil::BiomeObject& biome)
{
    wcil::WorldCreatorInstanceLoader::LoadParsedTilesFor(biome, csvDir);
}

void WorldCreator::loadWorldCreatorInstances(ShadedPathEngine* engine, std::string filename)
{
    string filePath = engine->files.findFile(filename, FileCategory::INSTANCE, false, false);
    if (filePath.empty()) {
        Log("ERROR: WorldCreator: World creator instances file not found: " << filename << endl);
        return;
    }
    load(filePath);
    // csv files have to be in same folder as the main file
    // get parent folder of filePath
    std::filesystem::path p(filePath);
    std::string csvDir = p.parent_path().string();

    for (auto& biomeObj : biomeObjects) {
        loadBiomeCSVData(csvDir, biomeObj);
        string name = WorldCreator::getPathInstanceName(biomeObj);
        if (!biomeObj.MergedParsedTile) {
            Log("WARNING: entries missing for " << name << endl);
            continue;
        }
        Log("Biome instances for " << name << ": " << biomeObj.MergedParsedTile.value().instances.size() << endl);
        if (true) {
            // debug object position distribution:
            float minX = FLT_MAX;
            float maxX = -FLT_MAX;
            float minY = FLT_MAX;
            float maxY = -FLT_MAX;
            float minZ = FLT_MAX;
            float maxZ = -FLT_MAX;

            for (const auto& instance : biomeObj.MergedParsedTile.value().instances) {
                vec3 pos = vec3(instance.t.x, instance.t.y, instance.t.z);
                pos *= vec3(1024.0f, 1024.0f, 1024.0f); // discord told to scale by 1024
                if (pos.x < minX) minX = pos.x;
                if (pos.x > maxX) maxX = pos.x;
                if (pos.y < minY) minY = pos.y;
                if (pos.y > maxY) maxY = pos.y;
                if (pos.z < minZ) minZ = pos.z;
                if (pos.z > maxZ) maxZ = pos.z;
            }
            Log("  Position ranges: " << endl);
            Log("    X: " << minX << " to " << maxX << endl);
            Log("    Y: " << minY << " to " << maxY << endl);
            Log("    Z: " << minZ << " to " << maxZ << endl);
        }
        // apply the magical 1024 factor and switch y and z:
        for (auto& instance : biomeObj.MergedParsedTile.value().instances) {
            vec3 pos = vec3(instance.t.x, instance.t.y, instance.t.z);
            pos *= vec3(1024.0f, 1024.0f, 1024.0f); // discord told to scale by 1024
            instance.t.x = pos.x;
            instance.t.y = pos.z;
            instance.t.z = pos.y;
        }
    }
}
