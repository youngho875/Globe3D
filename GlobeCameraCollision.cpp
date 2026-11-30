#include "pch.h"
#include "GlobeCameraCollision.h"
#include <algorithm>

navigation::Camera ResolveTerrainCamera(navigation::Camera camera,const GlobeSurfaceSampler& sample,double clearanceMetres)
{
    double ground=camera.heightM;
    if(sample(camera.longitude,camera.latitude,ground,false))
        camera.heightM=ground;
    for(int attempt=0;attempt<8;++attempt)
    {
        const auto frame=navigation::MakeFrame(camera);
        const auto location=geo::geographic(frame.eye);
        if(!sample(location.lon,location.lat,ground,true))
            break;
        const double height=(geo::length(frame.eye)-geo::RadiusKm)*1000.;
        const double missing=ground+clearanceMetres-height;
        if(missing<=.000001)
            break;
        const auto targetUp=geo::unit(geo::position(camera.longitude,camera.latitude));
        const double alignment=std::max(.1,geo::dot(targetUp,geo::unit(frame.eye)));
        camera.heightM+=missing/alignment;
    }
    return camera;
}
