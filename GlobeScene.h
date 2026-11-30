#pragma once
#include <memory>
#include <string>
#include "GlobeAnalysis.h"

// Consumes geographic data and style definitions, never a captured C4IMap frame.
class CWnd;
class CPLJSONObject;
class CGlobeScene
{
public:
    CGlobeScene();
    ~CGlobeScene();
    bool SetSnapshot(const std::string& json);
    bool Active() const;
    void RequestView(double longitude, double latitude, double metresPerPixel,
                     int width, int height);
    void DrawMaps();
    void PrepareTerrain();
    bool PickTerrain(double ox,double oy,double oz,double dx,double dy,double dz,double& lon,double& lat)const;
    bool CameraSurfaceHeight(double longitude,double latitude,double& metres,bool conservative=false)const;
    void DrawTerrain();
    void SetRenderOrigin(double x,double y,double z);
    void AddViewshed(GlobeAnalysisResult result);
    void ClearAnalysis();
    void DrawAnalysis();
    void SetHighlight(const std::string& geometry,unsigned long color);
    void SetTerrainVisible(bool visible);
    void SetHeightScale(double scale);
    bool SampleHeight(double longitude, double latitude, double& height);
    std::string HeightStatus() const;
    void DrawModels(int width,int height);
    void SetModelConfiguration(const std::string& filename);
    void ReloadModels();
    void SetModelsVisible(bool visible);
    bool ModelsVisible()const;
    std::string ModelStatus()const;
    bool FirstModelView(double& longitude,double& latitude,double& rangeMetres)const;
    double ModelGroundHeight(double longitude,double latitude);
    void DrawObjects(int width, int height);
    bool ChooseSymbol(CWnd* owner, CPLJSONObject& definition, bool edit);
    void ReleaseGL();
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
