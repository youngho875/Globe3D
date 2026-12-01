#include "pch.h"
#include "GlobeQuery.h"
#include "GlobeGdalRuntime.h"
#include <gdal_priv.h>
#include <ogrsf_frmts.h>
#include <cpl_http.h>
#include <cpl_conv.h>
#include <cpl_string.h>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
namespace
{
constexpr double Pi=3.14159265358979323846;
using Dataset=std::unique_ptr<GDALDataset,decltype(&GDALClose)>;
using Transform=std::unique_ptr<OGRCoordinateTransformation,decltype(&OCTDestroyCoordinateTransformation)>;
std::string Encode(const std::string& text)
{
    auto p=CPLEscapeString(text.c_str(),-1,CPLES_URL);
    std::string result=p;
    CPLFree(p);
    return result;
}

std::string WmsInfo(const CPLJSONObject& source,GlobeCoordinate point,double delta)
{
    std::string url=source.GetString("identifyEndpoint");
    if(url.empty())
        url=source.GetString("endpoint");
    auto layer=source.GetString("identifyLayer");
    if(layer.empty())
        layer=source.GetString("layer");
    if(url.empty()||layer.empty())
        return {};
    const auto version=source.GetString("version","1.1.1");
    const bool v13=version.rfind("1.3",0)==0;
    std::ostringstream bbox;
    bbox<<std::setprecision(16);
    if(v13)
        bbox<<point.latitude-delta<<','<<point.longitude-delta<<','<<point.latitude+delta<<','<<point.longitude+delta;
    else
        bbox<<point.longitude-delta<<','<<point.latitude-delta<<','<<point.longitude+delta<<','<<point.latitude+delta;
    url+=(url.find('?')==std::string::npos?"?":"&")+std::string("SERVICE=WMS&REQUEST=GetFeatureInfo&VERSION=")+version+
        "&LAYERS="+Encode(layer)+"&QUERY_LAYERS="+Encode(layer)+"&STYLES=&FORMAT=image/png&INFO_FORMAT=text/plain&FEATURE_COUNT=10&WIDTH=101&HEIGHT=101&BBOX="+bbox.str()+
        (v13?"&CRS=EPSG:4326&I=50&J=50":"&SRS=EPSG:4326&X=50&Y=50");
    auto response=CPLHTTPFetch(url.c_str(),nullptr);
    std::string text;
    if(response && response->nStatus==0 && response->pabyData)
        text.assign((char*)response->pabyData,response->nDataLen);
    if(response)
        CPLHTTPDestroyResult(response);
    return text;
}
}

GlobeQueryResult QueryGlobeFeatures(std::vector<GlobeLayerEntry> layers,GlobeCoordinate point,double radius,
    double mpp,std::string text,std::shared_ptr<std::atomic_bool> cancel)
{
    GlobeQueryResult result;
    ConfigureGlobeGdalThread();
    GDALAllRegister();
    OGRSpatialReference target;
    target.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
    target.importFromEPSG(4326);
    const double delta=std::max(1e-7,radius/111319.49/std::max(.05,std::cos(point.latitude*Pi/180)));
    for(const auto& item:layers)
    {
        if(cancel->load()||result.features.size()>=100)
            break;
        if(!item.visible)
            continue;
        auto source=item.source;
        auto type=item.type;
        if(type=="WMS" || type=="WMTS")
        {
            auto identify=source.GetString("identifyType");
            if(type=="WMS" && identify.empty())
                identify="WMS";
            if(identify=="WMS")
            {
                if(!text.empty())
                    continue;
                const auto response=WmsInfo(source,point,delta);
                if(!response.empty())
                    result.features.push_back({item.name,response,"",point});
                continue;
            }
            if(identify!="WFS")
                continue;
            type="WFS";
            source.Set("endpoint",source.GetString("identifyEndpoint"));
            source.Set("layer",source.GetString("identifyLayer"));
        }
        std::vector<std::string> paths;
        if(type=="VectorTile")
        {
            const auto root=std::filesystem::u8path(source.GetString("path"));
            std::error_code error;
            std::vector<int> levels;
            for(auto it=std::filesystem::directory_iterator(root,error);!error&&it!=std::filesystem::directory_iterator();it.increment(error))
            {
                const auto name=it->path().filename().u8string();
                if(!name.empty()&&name.find_first_not_of("0123456789")==std::string::npos)
                {
                    const int z=atoi(name.c_str());
                    if(z>=0&&z<=22)
                        levels.push_back(z);
                }
            }
            std::sort(levels.rbegin(),levels.rend());
            const int preferred=std::clamp((int)std::floor(std::log2(156543.033928*std::max(.05,std::cos(point.latitude*Pi/180))/std::max(.01,mpp))),0,22);
            for(int z:levels)
            {
                if(z>preferred&&z!=levels.back())
                    continue;
                const int n=1<<z,x=std::clamp((int)std::floor((point.longitude+180)/360*n),0,n-1);
                const int y=std::clamp((int)std::floor((1-std::asinh(std::tan(std::clamp(point.latitude,-85.051,85.051)*Pi/180))/Pi)/2*n),0,n-1);
                const int extent=text.empty()?0:1;
                for(int yy=std::max(0,y-extent);yy<=std::min(n-1,y+extent);++yy)
                for(int xx=std::max(0,x-extent);xx<=std::min(n-1,x+extent);++xx)
                for(const char* extension:{".pbf",".mvt"})
                {
                    const auto file=root/std::to_string(z)/std::to_string(xx)/(std::to_string(source.GetString("tileScheme")=="TMS"?n-1-yy:yy)+extension);
                    if(std::filesystem::is_regular_file(file,error))
                    {
                        paths.push_back("MVT:"+file.u8string());
                        break;
                    }
                }
                if(!paths.empty())
                    break;
            }
        }
        else if(type=="SHP"||type=="Shape")
            paths.push_back(source.GetString("path"));
        else if(type=="WFS"&&!source.GetString("endpoint").empty())
            paths.push_back("WFS:"+source.GetString("endpoint"));
        else 
            continue;
        for(const auto& path:paths)
        {
            if(cancel->load())
                break;
            Dataset dataset((GDALDataset*)GDALOpenEx(path.c_str(),GDAL_OF_VECTOR|GDAL_OF_READONLY,nullptr,nullptr,nullptr),GDALClose);
            if(!dataset)
                continue;
            for(int index=0;index<dataset->GetLayerCount();++index)
            {
                auto layer=dataset->GetLayer(index);
                if(!layer)
                    continue;
                const auto name=source.GetString("layer");
                if(dataset->GetLayerCount()>1 && !name.empty() && name!=layer->GetName())
                    continue;
                OGRSpatialReference native(target);
                if(layer->GetSpatialRef())
                    native=*layer->GetSpatialRef();
                native.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                Transform from(OGRCreateCoordinateTransformation(&target,&native),OCTDestroyCoordinateTransformation);
                Transform to(OGRCreateCoordinateTransformation(&native,&target),OCTDestroyCoordinateTransformation);
                if(!from || !to)
                    continue;
                double xs[4]={point.longitude-delta,point.longitude+delta,point.longitude-delta,point.longitude+delta};
                double ys[4]={point.latitude-delta,point.latitude-delta,point.latitude+delta,point.latitude+delta};
                if(!from->Transform(4,xs,ys))
                    continue;
                layer->SetSpatialFilterRect(*std::min_element(xs,xs+4),*std::min_element(ys,ys+4),*std::max_element(xs,xs+4),*std::max_element(ys,ys+4));
                layer->ResetReading();
                while(!cancel->load() && result.features.size()<100)
                {
                    auto raw=layer->GetNextFeature();
                    if(!raw)
                        break;
                    std::unique_ptr<OGRFeature,decltype(&OGRFeature::DestroyFeature)> feature(raw,OGRFeature::DestroyFeature);
                    if(!feature->GetGeometryRef())
                        continue;
                    std::unique_ptr<OGRGeometry> geometry(feature->GetGeometryRef()->clone());
                    if(geometry->transform(to.get())!=OGRERR_NONE)
                        continue;
                    std::string attributes;
                    bool matched=text.empty();
                    for(int f=0;f<feature->GetFieldCount();++f)
                    {
                        const std::string value=feature->GetFieldAsString(f);
                        if(value.find(text)!=std::string::npos)
                            matched=true;
                        if(!attributes.empty())
                            attributes+=" | ";attributes+=std::string(feature->GetFieldDefnRef(f)->GetNameRef())+"="+value;
                    }
                    if(!matched)
                        continue;
                    if(text.empty())
                    {
                        OGRPoint targetPoint(point.longitude,point.latitude);
                        const double distance=geometry->Distance(&targetPoint);
                        if(distance<0||distance>delta)
                            continue;
                    }
                    OGREnvelope envelope;geometry->getEnvelope(&envelope);
                    auto json=geometry->exportToJson();
                    std::string encoded=json?json:"";
                    CPLFree(json);
                    result.features.push_back({item.name,attributes,encoded,{(envelope.MinX+envelope.MaxX)/2,(envelope.MinY+envelope.MaxY)/2}});
                }
            }
        }
    }
    return result;
}
