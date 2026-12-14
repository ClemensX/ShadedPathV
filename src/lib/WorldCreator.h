#pragma once

// handle WorldCreator data.
// this is a leightweight addition to ShadedPath engine, meaning this utility class
// offers stand-alone functionality and has no connections/requirements to other ShadedPath classes
class WorldCreator
{
public:
    // load object instances from World Creator export files.
    // both json file and csv files must be present in the same folder.
    // be sure to not use any file name twice in that folder! Each scene should have a unique name.
    void loadWorldCreatorInstances(ShadedPathEngine* engine, std::string filename);
    // biomes with objects
    std::vector<wcil::BiomeObject> biomeObjects;
    // load CSV data for single biome
    static const std::string getPathInstanceName(const wcil::BiomeObject& biome) {
        return biome.Biome + "::" + biome.Info.Path + "::" + biome.Name;
    }
private:
    // Load world creator instance info json file from the specified file path.
    void load(const std::string& filepath);
    void loadBiomeCSVData(const std::string& csvFilePath, wcil::BiomeObject& biome);
};
