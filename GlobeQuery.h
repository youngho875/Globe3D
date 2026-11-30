#pragma once
#include "GlobeCatalog.h"
#include "GlobeWorkspace.h"
#include <atomic>
#include <memory>
#include <vector>
struct GlobeFeatureResult
{
    std::string layer,summary,geometryJson;
    GlobeCoordinate center;
};
struct GlobeQueryResult
{
    std::vector<GlobeFeatureResult> features;
    std::string error;
};
GlobeQueryResult QueryGlobeFeatures(std::vector<GlobeLayerEntry> layers,GlobeCoordinate point,double radius,
    double metresPerPixel,std::string text,std::shared_ptr<std::atomic_bool> cancel);
