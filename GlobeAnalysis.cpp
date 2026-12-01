#include "pch.h"
#include "GlobeAnalysis.h"
#include "SceneGround.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>
#include <chrono>
namespace
{
constexpr double Pi=3.14159265358979323846,Radius=6371008.8;
bool SampleBatch(CSceneGround& ground,const std::vector<GlobeCoordinate>& points,std::vector<double>& heights,
                 const std::shared_ptr<std::atomic_bool>& cancel)
{
    heights.assign(points.size(),std::numeric_limits<double>::quiet_NaN());
    std::vector<bool> done(points.size(),false);
    size_t pending=points.size();
    const auto deadline=GetTickCount64()+120000;
    while(pending && !cancel->load() && GetTickCount64()<deadline)
    {
        for(size_t i=0;i<points.size();++i)
            if(!done[i])
            {
                double value=0;
                const int state=ground.SampleStatus(points[i].longitude,points[i].latitude,value);
                if(state==0)
                    continue;
                done[i]=true;
                --pending;
                if(state==1)
                    heights[i]=value;
            }
        if(pending)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return pending==0&&!cancel->load();
}

}

double CGlobeAnalysis::Distance(GlobeCoordinate a,GlobeCoordinate b,double* bearing)
{
    const double p=a.latitude*Pi/180,q=b.latitude*Pi/180,d=std::remainder(b.longitude-a.longitude,360.)*Pi/180;
    const double h=std::pow(std::sin((q-p)/2),2)+std::cos(p)*std::cos(q)*std::pow(std::sin(d/2),2);
    if(bearing)
        *bearing=std::atan2(std::sin(d)*std::cos(q),std::cos(p)*std::sin(q)-std::sin(p)*std::cos(q)*std::cos(d))*180/Pi;
    return 2*Radius*std::asin(std::sqrt(std::clamp(h,0.,1.)));
}

GlobeCoordinate CGlobeAnalysis::Destination(GlobeCoordinate start,double bearing,double metres)
{
    const double a=start.latitude*Pi/180,b=bearing*Pi/180,d=metres/Radius;
    const double lat=std::asin(std::clamp(std::sin(a)*std::cos(d)+std::cos(a)*std::sin(d)*std::cos(b),-1.,1.));
    const double lon=start.longitude*Pi/180+std::atan2(std::sin(b)*std::sin(d)*std::cos(a),std::cos(d)-std::sin(a)*std::sin(lat));
    return {std::remainder(lon*180/Pi,360.),lat*180/Pi};
}

double CGlobeAnalysis::Area(const std::vector<GlobeCoordinate>& points)
{
    if(points.size()<3)
        return 0;
    double sum=0;
    for(size_t i=0;i<points.size();++i)
    {
        const auto a=points[i],b=points[(i+1)%points.size()];
        sum+=std::remainder(b.longitude-a.longitude,360.)*Pi/180*(2+std::sin(a.latitude*Pi/180)+std::sin(b.latitude*Pi/180));
    }
    const double area=std::abs(sum)*Radius*Radius/2;
    return std::min(area,4*Pi*Radius*Radius-area);
}

GlobeAnalysisResult CGlobeAnalysis::Profile(std::vector<GlobeCoordinate> points,GlobeHeightSource source,std::shared_ptr<std::atomic_bool> cancel)
{
    GlobeAnalysisResult result;
    if(points.size()<2)
    {
        result.error="Choose at least two points";
        return result;
    }
    double total=0;std::vector<double> lengths;
    for(size_t i=1;i<points.size();++i)
    {
        const double length=Distance(points[i-1],points[i]);
        lengths.push_back(length);
        total+=length;
    }
    if(total<=0)
    {
        result.error="Profile length is zero";
        return result;
    }
    std::vector<GlobeCoordinate> locations;
    for(int index=0;index<=256;++index)
    {
        const double distance=total*index/256.;
        double remaining=distance;size_t segment=0;
        while(segment+1<lengths.size() && remaining>lengths[segment])
            remaining-=lengths[segment++];
        double bearing;
        Distance(points[segment],points[segment+1],&bearing);
        locations.push_back(Destination(points[segment],bearing,remaining));
        result.profile.push_back({distance,0});
    }
    CSceneGround ground;
    ground.Configure(source.path,source.kind,source.dll);
    std::vector<double> heights;
    if(!SampleBatch(ground,locations,heights,cancel))
    {
        result.error=cancel->load()?"Analysis cancelled":"Elevation request timed out";
        return result;
    }
    size_t valid=0;
    for(size_t i=0;i<heights.size();++i)
    {
        result.profile[i].height=heights[i];
        if(std::isfinite(heights[i]))
            ++valid;
    }
    if(!valid)
        result.error="No elevation data along this profile";
    return result;
}

GlobeAnalysisResult CGlobeAnalysis::Viewshed(GlobeCoordinate origin,double range,double observerHeight,GlobeHeightSource source,std::shared_ptr<std::atomic_bool> cancel)
{
    GlobeAnalysisResult result;
    if(!std::isfinite(range)||range<=0||range>100000||!std::isfinite(observerHeight)||observerHeight<0)
    {
        result.error="Invalid range or observer height";
        return result;
    }
    constexpr int Directions=96,Steps=48;
    std::vector<GlobeCoordinate> points{origin};
    for(int angle=0;angle<Directions;++angle)
        for(int r=1;r<=Steps;++r)
            points.push_back(Destination(origin,360.*angle/Directions,range*r/Steps));
    CSceneGround ground;
    ground.Configure(source.path,source.kind,source.dll);
    std::vector<double> heights;
    if(!SampleBatch(ground,points,heights,cancel))
    {
        result.error=cancel->load()?"Analysis cancelled":"Elevation request timed out";
        return result;
    }
    if(!std::isfinite(heights[0]))
    {
        result.error="No elevation at observer location";
        return result;
    }
    const double eye=heights[0]+observerHeight;
    for(int angle=0;angle<Directions;++angle)
    {
        double horizon=-std::numeric_limits<double>::infinity();
        bool unknown=false;
        const double bearing=360.*angle/Directions,half=180./Directions;
        for(int r=1;r<=Steps;++r)
        {
            const double elevation=heights[1+angle*Steps+r-1],distance=range*r/Steps;
            if(!std::isfinite(elevation))
            {
                unknown=true;
                continue;
            }
            // Missing intervening terrain cannot be declared visible or hidden.
            if(unknown)
                continue;
            const double angleHeight=(elevation-eye-distance*distance/(2*Radius))/distance;
            GlobeVisibilityCell cell;
            cell.visible=angleHeight>=horizon-1e-10;
            horizon=std::max(horizon,angleHeight);
            cell.corners={Destination(origin,bearing-half,range*(r-1)/Steps),Destination(origin,bearing-half,distance),
                Destination(origin,bearing+half,distance),Destination(origin,bearing+half,range*(r-1)/Steps)};
            result.visibility.push_back(std::move(cell));
        }
    }
    if(result.visibility.empty())
        result.error="No complete elevation rays within the selected range";
    return result;
}
