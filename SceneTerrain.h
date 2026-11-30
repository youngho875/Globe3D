#pragma once
#include <vector>
#include "Geometry.h"
class CSceneGround;

struct SceneTerrainVertex
{
    double longitude = 0;
    double latitude = 0;
    double height = 0;
    bool valid = false;
};

// A bounded, asynchronously sampled terrain patch. Heights retain their source datum.
class CSceneTerrain
{
public:
    void Reset();
    void SetViewOrigin(double x,double y,double z);
    void Request(double longitude, double latitude, double metresPerPixel, int width, int height);
    void Prepare(CSceneGround& ground,double exaggeration);
    void Draw(bool visible = true);
    bool PickRay(geo::Vec3 origin,geo::Vec3 direction,geo::Vec3& hit)const;
    bool SurfaceHeight(double longitude,double latitude,double& metres,bool conservative=false) const;
    void DrawTexture(unsigned texture, double west, double south, double east, double north, bool mercator) const;
    void DrawPolygon(const std::vector<geo::Vec3>& longitudeLatitude) const;
    unsigned ValidSamples() const;
private:
    struct SurfaceVertex { double longitude, latitude; geo::Vec3 position; float red, green, blue; };
    geo::Vec3 viewOrigin_;
    std::vector<SurfaceVertex> surface_;
    int surfaceDivisions_ = 0;
    double surfaceStep_ = 0;
    static constexpr int Divisions = 48;
    std::vector<SceneTerrainVertex> vertices_;
    double west_ = 0, south_ = 0, east_ = 0, north_ = 0;
    double cell_ = 0;
    unsigned long long lastPrepare_ = 0;
    double displayLift_ = 0;
    bool haveLift_ = false;
    unsigned valid_ = 0;
};
