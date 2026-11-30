#pragma once
#include "GlobeNavigation.h"
#include <functional>
using GlobeSurfaceSampler = std::function<bool(double,double,double&,bool)>;
navigation::Camera ResolveTerrainCamera(navigation::Camera camera,const GlobeSurfaceSampler& sample,double clearanceMetres=2.);
