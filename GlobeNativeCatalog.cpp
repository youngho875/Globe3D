#include "pch.h"
#include "GlobeNativeCatalog.h"
#include "AppPaths.h"
#include <cpl_minixml.h>
#include <cpl_conv.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <algorithm>

namespace
{
struct ShapeGroup
{
    std::string family="land",scale="",code;
    std::vector<std::filesystem::path> files;
};

std::string Lower(std::string s)
{
    for(auto& c:s)
        if(c>='A'&&c<='Z')
            c+=32;
    return s;
}

std::string Escape(const std::string& s)
{
    auto p=CPLEscapeString(s.c_str(),-1,CPLES_XML);
    std::string result=p;
    CPLFree(p);
    return result;
}

using Xml=std::unique_ptr<CPLXMLNode,decltype(&CPLDestroyXMLNode)>;
Xml ReadXml(const std::filesystem::path& path)
{
    std::ifstream input(path,std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(input)),{});
    if(Lower(text.substr(0,160)).find("euc-kr")!=std::string::npos)
    {
        const int n=MultiByteToWideChar(949,0,text.data(),(int)text.size(),nullptr,0);
        std::wstring wide(n,L'\0');
        MultiByteToWideChar(949,0,text.data(),(int)text.size(),wide.data(),n);
        const int bytes=WideCharToMultiByte(CP_UTF8,0,wide.data(),n,nullptr,0,nullptr,nullptr);
        text.resize(bytes);
        WideCharToMultiByte(CP_UTF8,0,wide.data(),n,text.data(),bytes,nullptr,nullptr);
        auto pos=Lower(text).find("euc-kr");
        if(pos!=std::string::npos)
            text.replace(pos,6,"UTF-8");
    }
    return Xml(text.empty()?nullptr:CPLParseXMLString(text.c_str()),CPLDestroyXMLNode);
}

void FindLayers(CPLXMLNode* node,std::map<std::string,CPLXMLNode*>& result)
{
    for(;node;node=node->psNext)
    {
        if(node->eType!=CXT_Element)
            continue;
        if(std::string(node->pszValue)=="Layer")
        {
            auto source=Lower(CPLGetXMLValue(node,"Source",""));
            const auto suffix=source.rfind('_');
            if(suffix!=std::string::npos)
                source.resize(suffix);
            if(!source.empty()&&!result.count(source))
                result[source]=node;
        }
        FindLayers(node->psChild,result);
    }
}
}

void AddGlobeNativeShapes(std::vector<GlobeLayerEntry>& layers)
{
    const auto root=std::filesystem::u8path(AppPath("ShapeRoot"));
    std::map<std::string,ShapeGroup> groups;
    std::error_code error;
    for(auto it=std::filesystem::recursive_directory_iterator(root,std::filesystem::directory_options::skip_permission_denied,error);
        !error&&it!=std::filesystem::recursive_directory_iterator();it.increment(error))
    {
        if(!it->is_regular_file(error) || Lower(it->path().extension().u8string())!=".shp")
            continue;
        ShapeGroup group;group.code=Lower(it->path().stem().u8string());
        for(const auto& part:it->path().parent_path())
        {
            const auto name=Lower(part.u8string());
            if(name.rfind("ear_",0)==0||name.rfind("land_",0)==0||name.rfind("air_",0)==0||name.rfind("kr_",0)==0)
            {
                group.family=name.rfind("air_",0)==0?"air":name.rfind("kr_",0)==0?"kr":"land";
                group.scale=name.substr(name.find('_')+1);
            }
        }
        const auto key=group.family+"_"+group.scale+"_"+group.code;
        auto& destination=groups[key];if(destination.files.empty())destination=group;
        destination.files.push_back(it->path());
    }
    wchar_t temporary[MAX_PATH]={};
    GetTempPathW(MAX_PATH,temporary);
    const auto cache=std::filesystem::path(temporary)/L"Globe3D"/(L"native-"+std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(cache);
    std::map<std::string,Xml> documents;
    std::map<std::string,std::map<std::string,CPLXMLNode*>> styles;
    for(const auto& entry:groups)
    {
        const auto& group=entry.second;
        auto scale=group.scale;
        double multiplier=10000;
        if(!scale.empty()&&scale.back()=='k')
        {
            multiplier=1000;
            scale.pop_back();
        }
        else if(!scale.empty()&&scale.back()=='m')
            scale.pop_back();
        const double denominator=std::atof(scale.c_str())*multiplier;
        std::ostringstream nominal;
        nominal<<denominator/10000;
        const auto styleKey="cop_"+group.family+"_"+nominal.str()+"_unix";
        if(!documents.count(styleKey))
        {
            auto xml=ReadXml(std::filesystem::u8path(AppPath("StyleRoot"))/(styleKey+".xml"));
            FindLayers(xml.get(),styles[styleKey]);
            documents.emplace(styleKey,std::move(xml));
        }
        const auto style=styles[styleKey].find(group.code);
        const auto node=style==styles[styleKey].end()?nullptr:style->second;
        const auto vrt=cache/std::filesystem::u8path(entry.first+".vrt");
        std::ofstream file(vrt,std::ios::binary);
        file<<"<OGRVRTDataSource><OGRVRTUnionLayer name=\""<<Escape(group.code)<<"\">";
        for(size_t i=0;i<group.files.size();++i)
            file<<"<OGRVRTWarpedLayer><OGRVRTLayer name=\"part"<<i<<"\"><SrcDataSource shared=\"1\">"
                <<Escape(group.files[i].u8string())<<"</SrcDataSource><SrcLayer>"<<Escape(group.files[i].stem().u8string())
                <<"</SrcLayer></OGRVRTLayer><TargetSRS>EPSG:4326</TargetSRS></OGRVRTWarpedLayer>";
        file<<"</OGRVRTUnionLayer></OGRVRTDataSource>";
        file.close();
        if(!file)
            throw std::runtime_error("Cannot create native SHP catalog");
        GlobeLayerEntry item;
        item.id="native_"+entry.first;
        item.type="SHP";
        item.name=CPLGetXMLValue(node,"alias",group.code.c_str());
        item.category=CPLGetXMLValue(node,"Category",u8"미분류");
        item.family=group.family=="air"?u8"공도":group.family=="kr"?u8"해도":u8"육도";
        item.scale=denominator;
        item.visible=_stricmp(CPLGetXMLValue(node,"Visible","true"),"false")!=0;
        item.source.Add("id",item.id);
        item.source.Add("name",item.name);
        item.source.Add("type",item.type);
        item.source.Add("family",item.family);
        item.source.Add("category",item.category);
        item.source.Add("scale",item.scale);
        item.source.Add("visual",item.visible);
        item.source.Add("native",true);
        item.source.Add("path",vrt.u8string());
        item.source.Add("layer",group.code);
        item.source.Add("minScale",std::atof(CPLGetXMLValue(node,"MinScale","0")));
        item.source.Add("maxScale",std::atof(CPLGetXMLValue(node,"MaxScale","0")));
        const auto sld=std::filesystem::u8path(AppPath("StyleRoot"))/(styleKey+".sld");
        if(std::filesystem::exists(sld))
            item.source.Add("styleSld",sld.u8string());
        layers.push_back(std::move(item));
    }
}
