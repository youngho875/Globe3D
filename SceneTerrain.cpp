#include "pch.h"
#include "SceneTerrain.h"
#include "SceneGround.h"
#include "Geometry.h"
#include <algorithm>
#include <cmath>
#include <gl/GL.h>

namespace
{
bool TriangleRay(geo::Vec3 origin,geo::Vec3 direction,geo::Vec3 a,geo::Vec3 b,geo::Vec3 c,double& distance)
{
    const auto e1=b-a, e2=c-a, p=geo::cross(direction,e2);
    const double determinant=geo::dot(e1,p);
    if(std::abs(determinant)<1e-20)
        return false;
    const double inverse=1./determinant;
    const auto offset=origin-a;
    const double u=geo::dot(offset,p)*inverse;
    if(u<-.00000001 || u>1.00000001)
        return false;
    const auto q=geo::cross(offset,e1);
    const double v=geo::dot(direction,q)*inverse;
    if(v<-.00000001 || u+v>1.00000001)
        return false;
    distance=geo::dot(e2,q)*inverse;
    return distance>0;
}
}

void CSceneTerrain::SetViewOrigin(double x,double y,double z){viewOrigin_={x,y,z};}
void CSceneTerrain::Reset()
{
    vertices_.clear();
    surface_.clear();
    haveLift_=false;lastPrepare_=0;
    cell_ = 0;
    valid_ = 0;
}

void CSceneTerrain::Request(double lon, double lat, double mpp, int width, int height)
{
    if (!std::isfinite(mpp) || mpp <= 0 || width < 1 || height < 1)
        return;
    const double span = std::clamp(mpp * std::max(width, height) * 3.0 / 111319.49, .005, 120.0);
    // Quantization prevents a fresh set of elevation requests on every mouse movement.
    const double step = std::min(2., std::pow(2., std::ceil(std::log2(span / Divisions))));
    const double centerLon = std::round(lon / (step * 8)) * step * 8;
    const double centerLat = std::round(lat / (step * 8)) * step * 8;
    const double west = centerLon - step * Divisions / 2;
    const double south = std::clamp(centerLat - step * Divisions / 2, -89.999, 89.999 - step * Divisions);
    if (step == cell_ && west == west_ && south == south_)
        return;
    // Seed a new LOD from the previous height grid, never from temporary zero samples.
    const auto previous=vertices_;
    const double oldWest = west_;
    const double oldSouth = south_;
    const double oldCell = cell_;
    auto previousHeight=[&](double lon,double lat)
    {
        if(previous.empty()||oldCell<=0)
            return 0.;
        const double fx=std::clamp((lon-oldWest)/oldCell,0.,double(Divisions));
        const double fy=std::clamp((lat-oldSouth)/oldCell,0.,double(Divisions));
        const int x = std::min(Divisions - 1, int(fx));
        const int y = std::min(Divisions - 1, int(fy));
        const double u = fx - x;
        const double v = fy - y;
        const size_t a=y*(Divisions+1)+x;
        return (1-v)*((1-u)*previous[a].height+u*previous[a+1].height)+
            v*((1-u)*previous[a+Divisions+1].height+u*previous[a+Divisions+2].height);
    };
    cell_ = step;
    west_ = west; south_ = south;
    east_ = west + step * Divisions; 
    north_ = south + step * Divisions;
    vertices_.clear();
    vertices_.reserve((Divisions + 1) * (Divisions + 1));
    for (int y = 0; y <= Divisions; ++y)
        for (int x = 0; x <= Divisions; ++x)
            vertices_.push_back({west_ + x * step, south_ + y * step,previousHeight(west_+x*step,south_+y*step),false});
}

void CSceneTerrain::Prepare(CSceneGround& ground,double exaggeration)
{
    valid_=0;
    const auto now=GetTickCount64();
    const double dt=lastPrepare_?std::clamp(double(now-lastPrepare_)/1000.,0.,.1):.016;
    lastPrepare_=now;
    const double blend=1-std::exp(-dt/.25);
    for(auto& v:vertices_)
    {
        double height=0;
        const int status=ground.SampleStatus(v.longitude,v.latitude,height);
        if(status==1)
        {
            v.valid=true;
            ++valid_;
            v.height+=(height-v.height)*blend;
        }
        else if(status==2)
        {
            v.valid=false;
            v.height+=(0-v.height)*blend;
        }
        // Pending requests retain the last surface; a cache miss is not sea level.
    }
    if(vertices_.empty())
        return;
    const int subdivisions=std::max(1,int(std::ceil(cell_/.25)));
    surfaceDivisions_=Divisions*subdivisions;
    surfaceStep_=cell_/subdivisions;
    surface_.resize((surfaceDivisions_+1)*(surfaceDivisions_+1));
    const double arc=surfaceStep_*geo::Pi/180;
    const double requestedLift=.01+2*geo::RadiusKm*1000*(1-std::cos(arc/2));
    if(!haveLift_)
    {
        displayLift_=requestedLift;
        haveLift_=true;
    }
    else 
        displayLift_=std::max(requestedLift,displayLift_+(requestedLift-displayLift_)*blend);

    const double lift=displayLift_;
    for(int y=0;y<=surfaceDivisions_;++y)
        for(int x=0;x<=surfaceDivisions_;++x)
        {
            const int bx = std::min(Divisions - 1, x / subdivisions);
            const int by = std::min(Divisions - 1, y / subdivisions);
            const double u = double(x - bx * subdivisions) / subdivisions;
            const double v = double(y - by * subdivisions) / subdivisions;
            const size_t i=by*(Divisions+1)+bx;
            const auto &a=vertices_[i],&b=vertices_[i+1],&c=vertices_[i+Divisions+1],&d=vertices_[i+Divisions+2];
            const double h=(1-v)*((1-u)*a.height+u*b.height)+v*((1-u)*c.height+u*d.height);
            const bool known=a.valid && b.valid && c.valid && d.valid;
            const double lon = west_ + x * surfaceStep_;
            const double lat = south_ + y * surfaceStep_;
            const double snow=std::clamp((h-1800.)/2500.,0.,1.);
            // Both imagery and terrain use these exact Cartesian vertices for the whole frame.
            // Reference-surface fallback does not create a valid elevation measurement.
            surface_[y*(surfaceDivisions_+1)+x]={lon,lat,geo::position(lon,lat,std::max(0.,h*exaggeration)+lift),
                float(known?.32+.6*snow:.075),float(known?.48+.45*snow:.25),float(known?.24+.7*snow:.47)};
        }
}

void CSceneTerrain::Draw(bool visible)
{
    if(surface_.empty())
        return;
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_POLYGON_BIT|GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    // Even with terrain colouring hidden, this shared surface supplies map depth.
    if(!visible)
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    glPushMatrix();
    GLdouble view[16];
    glGetDoublev(GL_MODELVIEW_MATRIX,view);
    view[12]=view[13]=view[14]=0;
    glLoadMatrixd(view);
    glBegin(GL_TRIANGLES);
    auto triangle=[&](size_t a,size_t b,size_t c)
    {
        for(auto i:{a,b,c})
        {
            const auto& p=surface_[i];
            glColor3f(p.red,p.green,p.blue);
            const auto relative=p.position-viewOrigin_;
            glVertex3d(relative.x,relative.y,relative.z);
        }
    };
    for(int y=0;y<surfaceDivisions_;++y)
        for(int x=0;x<surfaceDivisions_;++x)
        {
            const size_t a = y * (surfaceDivisions_ + 1) + x;
            const size_t b = a + 1;
            const size_t c = a + surfaceDivisions_ + 1;
            triangle(a,b,c);
            triangle(b,c+1,c);
        }
    glEnd();
    glPopMatrix();
    glPopAttrib();
}

void CSceneTerrain::DrawTexture(unsigned texture,double west,double south,double east,double north,bool mercator)const
{
    if(surface_.empty() || east<=west || north<=south)
        return;
    // Longitude may be unwrapped in the surface grid at the date line.
    const double shift=360*std::round(((west_+east_)-(west+east))/720.);
    west+=shift;
    east+=shift;
    const int x0=std::clamp(int(std::floor((west-west_)/surfaceStep_)),0,surfaceDivisions_);
    const int x1=std::clamp(int(std::ceil((east-west_)/surfaceStep_)),0,surfaceDivisions_);
    const int y0=std::clamp(int(std::floor((south-south_)/surfaceStep_)),0,surfaceDivisions_);
    const int y1=std::clamp(int(std::ceil((north-south_)/surfaceStep_)),0,surfaceDivisions_);
    const auto project=[](double lat){return std::asinh(std::tan(std::clamp(lat,-85.05112878,85.05112878)*geo::Pi/180));};
    const double top=mercator?project(north):north,bottom=mercator?project(south):south;
    if(top<=bottom)
        return;
    glBindTexture(GL_TEXTURE_2D,texture);
    glPushAttrib(GL_POLYGON_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.f,-1.f);
    glPushMatrix();
    GLdouble view[16];
    glGetDoublev(GL_MODELVIEW_MATRIX,view);
    view[12]=view[13]=view[14]=0;
    glLoadMatrixd(view);
    glBegin(GL_TRIANGLES);
    auto triangle=[&](size_t ia,size_t ib,size_t ic)
    {
        SurfaceVertex polygon[12],next[12];
        int count=3;
        polygon[0]=surface_[ia];
        polygon[1]=surface_[ib];
        polygon[2]=surface_[ic];
        // Clip texture bounds in geographic coordinates, interpolating Cartesian positions
        // on the existing triangle instead of reprojecting onto another curved mesh.
        for(int edge=0;edge<4&&count;++edge)
        {
            const double bound=edge==0?west:edge==1?east:edge==2?south:north;
            const auto distance=[&](const SurfaceVertex& p){const double value=edge<2?p.longitude:p.latitude;return (edge==0||edge==2)?value-bound:bound-value;};
            int n=0;
            for(int i=0;i<count;++i)
            {
                const auto& a=polygon[i];
                const auto& b=polygon[(i+1)%count];
                const double da=distance(a),db=distance(b);
                if(da>=0)
                    next[n++]=a;
                if((da>=0)!=(db>=0))
                {
                    const double t=da/(da-db);
                    auto p=a;
                    p.longitude+=t*(b.longitude-a.longitude);
                    p.latitude+=t*(b.latitude-a.latitude);
                    p.position=a.position+(b.position-a.position)*t;
                    next[n++]=p;
                }
            }
            count=n;
            std::copy(next,next+n,polygon);
        }
        for(int i=1;i+1<count;++i)
            for(int j:{0,i,i+1})
            {
                const auto& p=polygon[j];
                glTexCoord2d((p.longitude-west)/(east-west),(top-(mercator?project(p.latitude):p.latitude))/(top-bottom));
                const auto relative=p.position-viewOrigin_;
                glVertex3d(relative.x,relative.y,relative.z);
            }
    };
    for(int y=y0;y<y1;++y)
        for(int x=x0;x<x1;++x)
        {
            const size_t a = y * (surfaceDivisions_ + 1) + x;
            const size_t b = a + 1;
            const size_t c = a + surfaceDivisions_ + 1;
            triangle(a,b,c);
            triangle(b, c+1, c);
        }
    glEnd();
    glPopMatrix();
    glPopAttrib();
}

unsigned CSceneTerrain::ValidSamples()const
{
    return valid_;
}

// Read the prepared visible surface, including display exaggeration and mesh lift.
// Conservative mode samples a small camera footprint without cell-wise height jumps.
bool CSceneTerrain::SurfaceHeight(double lon,double lat,double& metres,bool conservative)const
{
    if(surface_.empty() || surfaceStep_<=0)
        return false;
    lon+=360*std::round(((west_+east_)*.5-lon)/360.);
    const double fx = (lon - west_) / surfaceStep_;
    const double fy = (lat - south_) / surfaceStep_;
    if(fx<0 || fy<0 || fx>surfaceDivisions_ || fy>surfaceDivisions_)
        return false;
    const int x = std::min(surfaceDivisions_ - 1, int(fx));
    const int y = std::min(surfaceDivisions_ - 1, int(fy));
    const double u = fx - x;
    const double v = fy - y;
    const size_t a = y * (surfaceDivisions_ + 1) + x, b = a + 1;
    const size_t c = a + surfaceDivisions_ + 1;
    const size_t d = c + 1;
    if(conservative)
    {
        const double dy = 2. / 111319.49;
        const double dx = dy / std::max(.05, std::cos(lat * geo::Pi / 180.));
        bool found=false;double highest=-1e30;
        for(int oy=-1;oy<=1;++oy)
            for(int ox=-1;ox<=1;++ox)
            {
                double value=0;
                if(SurfaceHeight(lon+ox*dx,lat+oy*dy,value,false))
                {
                    highest=std::max(highest,value);
                    found=true;
                }
            }
        if(found)
            metres=highest;
        return found;
    }
    const auto direction=geo::unit(geo::position(lon,lat));
    double radius=0;
    for(int row=std::max(0,y-1);row<=std::min(surfaceDivisions_-1,y+1);++row)
    for(int col=std::max(0,x-1);col<=std::min(surfaceDivisions_-1,x+1);++col)
    {
        const size_t i=row*(surfaceDivisions_+1)+col,j=i+1,k=i+surfaceDivisions_+1;
        double distance=0;
        if(TriangleRay({},direction,surface_[i].position,surface_[j].position,surface_[k].position,distance))
            radius=std::max(radius,distance);
        if(TriangleRay({},direction,surface_[j].position,surface_[k+1].position,surface_[k].position,distance))
            radius=std::max(radius,distance);
    }
    if(radius==0)
        return false;
    metres=(radius-geo::RadiusKm)*1000.;
    return true;
}

bool CSceneTerrain::PickRay(geo::Vec3 origin,geo::Vec3 direction,geo::Vec3& hit)const
{
    double nearest=1e30;
    for(int row=0;row<surfaceDivisions_;++row)
        for(int col=0;col<surfaceDivisions_;++col)
        {
            const size_t i=row*(surfaceDivisions_+1)+col,j=i+1,k=i+surfaceDivisions_+1;
            double distance=0;
            if(TriangleRay(origin,direction,surface_[i].position,surface_[j].position,surface_[k].position,distance))
                nearest=std::min(nearest,distance);
            if(TriangleRay(origin,direction,surface_[j].position,surface_[k+1].position,surface_[k].position,distance))
                nearest=std::min(nearest,distance);
        }
    if(nearest==1e30)
        return false;
    hit=origin+direction*nearest;
    return true;
}

void CSceneTerrain::DrawPolygon(const std::vector<geo::Vec3>& longitudeLatitude) const
{
    if (surface_.empty() || longitudeLatitude.size() != 4) 
        return;
    auto boundary = longitudeLatitude;
    const double origin = boundary.front().x;
    const double shift = 360 * std::round(((west_ + east_) * .5 - origin) / 360.);
    double west=1e30,east=-1e30,south=1e30,north=-1e30,area=0;
    for (auto& point : boundary)
    {
        point.x = origin + std::remainder(point.x-origin,360.) + shift;
        west=std::min(west,point.x);
        east=std::max(east,point.x);
        south=std::min(south,point.y);
        north=std::max(north,point.y);
    }
    for(size_t i=0;i<boundary.size();++i)
    {
        const auto& a=boundary[i];
        const auto& b=boundary[(i+1)%boundary.size()];
        area+=a.x*b.y-b.x*a.y;
    }
    if(std::abs(area)<1e-16)
        return;
    const double orientation=area>0?1.:-1.;
    const int x0=std::clamp(int(std::floor((west-west_)/surfaceStep_)),0,surfaceDivisions_);
    const int x1=std::clamp(int(std::ceil((east-west_)/surfaceStep_)),0,surfaceDivisions_);
    const int y0=std::clamp(int(std::floor((south-south_)/surfaceStep_)),0,surfaceDivisions_);
    const int y1=std::clamp(int(std::ceil((north-south_)/surfaceStep_)),0,surfaceDivisions_);
    glPushAttrib(GL_POLYGON_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2.f,-2.f);
    glPushMatrix();
    GLdouble view[16];
    glGetDoublev(GL_MODELVIEW_MATRIX,view);
    view[12]=view[13]=view[14]=0;
    glLoadMatrixd(view);
    glBegin(GL_TRIANGLES);
    auto triangle=[&](size_t ia,size_t ib,size_t ic)
    {
        SurfaceVertex polygon[12],next[12];
        int count=3;
        polygon[0]=surface_[ia];
        polygon[1]=surface_[ib];
        polygon[2]=surface_[ic];
        // Clip texture bounds in geographic coordinates, interpolating Cartesian positions
        // on the existing triangle instead of reprojecting onto another curved mesh.
        for(size_t edge=0; edge<boundary.size()&& count; ++edge)
        {
            const auto& a=boundary[edge];const auto& b=boundary[(edge+1)%boundary.size()];
            const auto distance=[&](const SurfaceVertex& p){return orientation*((b.x-a.x)*(p.latitude-a.y)-(b.y-a.y)*(p.longitude-a.x));};
            int n=0;
            for(int i=0;i<count;++i)
            {
                const auto& a=polygon[i];
                const auto& b=polygon[(i+1)%count];
                const double da=distance(a),db=distance(b);
                if(da>=0)
                    next[n++]=a;
                if((da>=0)!=(db>=0))
                {
                    const double t=da/(da-db);
                    auto p=a;
                    p.longitude+=t*(b.longitude-a.longitude);
                    p.latitude+=t*(b.latitude-a.latitude);
                    p.position=a.position+(b.position-a.position)*t;
                    next[n++]=p;
                }
            }
            count=n;std::copy(next,next+n,polygon);
        }
        for(int i=1;i+1<count;++i)
            for(int j:{0,i,i+1})
            {
                const auto relative=polygon[j].position-viewOrigin_;glVertex3d(relative.x,relative.y,relative.z);
            }
    };
    for(int y=y0;y<y1;++y)
        for(int x=x0;x<x1;++x)
        {
            const size_t a=y*(surfaceDivisions_+1)+x,b=a+1,c=a+surfaceDivisions_+1;
            triangle(a,b,c);
            triangle(b,c+1,c);
        }
    glEnd();
    glPopMatrix();
    glPopAttrib();
}
