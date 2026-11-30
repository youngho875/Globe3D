#pragma once
#include "GlobeWorkspace.h"
#include <atomic>
#include <memory>
#include <string>
#include <vector>
struct AnalysisProfileSample { double distance=0, height=0; };
struct GlobeVisibilityCell
{
    std::vector<GlobeCoordinate> corners;
    bool visible=false;
};
struct GlobeAnalysisResult
{
    std::vector<AnalysisProfileSample> profile;
    std::vector<GlobeVisibilityCell> visibility;
    std::string error;
    unsigned long visibleColor=0x0000B000, hiddenColor=0x000000FF;
};
struct GlobeHeightSource {std::string path,dll;int kind=0;};
class CGlobeAnalysis
{
public:
    static double Distance(GlobeCoordinate a,GlobeCoordinate b,double* bearing=nullptr);
    static double Area(const std::vector<GlobeCoordinate>& points);
    static GlobeCoordinate Destination(GlobeCoordinate start,double bearing,double metres);
    static GlobeAnalysisResult Profile(std::vector<GlobeCoordinate> points,GlobeHeightSource source,std::shared_ptr<std::atomic_bool> cancel);
    static GlobeAnalysisResult Viewshed(GlobeCoordinate observer,double range,double observerHeight,
        GlobeHeightSource source,std::shared_ptr<std::atomic_bool> cancel);
};
