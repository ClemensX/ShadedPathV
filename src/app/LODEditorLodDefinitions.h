#pragma once

struct LODEditorLodDefinition
{
    int id;
    std::string name;
    std::optional<LodEntry> distances;
};

std::string formatLODEditorLodDefinitions(const std::vector<LODEditorLodDefinition>& definitions);
