#include "pch.h"
#include "GlobeGdalRuntime.h"
#include "GlobeCatalog.h"
#include "GlobeNativeCatalog.h"
#include "AppPaths.h"
#include <cpl_minixml.h>
#include <filesystem>
#include <memory>
#include <stdexcept>

namespace
{
using Xml = std::unique_ptr<CPLXMLNode, decltype(&CPLDestroyXMLNode)>;
CPLXMLNode* Root(CPLXMLNode* node, const char* name)
{
    while (node && (node->eType != CXT_Element || std::string(node->pszValue) != name)) 
        node = node->psNext;
    return node;
}
bool Boolean(const char* text, bool fallback)
{
    if (!text || !*text) 
        return fallback;
    return _stricmp(text, "true") == 0 || std::string(text) == "1";
}
}
void CGlobeCatalog::Load(int mode)
{
    ConfigureGlobeGdalThread();
    const auto path = AppPath(mode == 1 ? "LocalSourcesXml" : mode == 3 ? "OgcSourcesXml" : "TileSourcesXml");
    Xml xml(CPLParseXMLFile(path.c_str()), CPLDestroyXMLNode);
    auto root = Root(xml.get(), "MapSources");
    if (!root) 
        throw std::runtime_error("Cannot load map source XML: " + path);
    std::vector<GlobeLayerEntry> next;
    for (auto node = root->psChild; node; node = node->psNext)
    {
        if (node->eType != CXT_Element || std::string(node->pszValue) != "Layer") 
            continue;
        GlobeLayerEntry item;
        item.id = CPLGetXMLValue(node, "id", "");
        item.name = CPLGetXMLValue(node, "name", item.id.c_str());
        item.type = CPLGetXMLValue(node, "type", "");
        item.family = CPLGetXMLValue(node, "family", "");
        item.category = CPLGetXMLValue(node, "Category", "");
        item.scale = std::atof(CPLGetXMLValue(node, "Scale", "0"));
        item.visible = Boolean(CPLGetXMLValue(node, "visual", "true"), true);
        item.source.Add("id", item.id); 
        item.source.Add("name", item.name);
        item.source.Add("type", item.type); 
        item.source.Add("family", item.family);
        item.source.Add("category", item.category); 
        item.source.Add("scale", item.scale);
        item.source.Add("visual", item.visible);
        for (const auto& field : std::vector<std::pair<const char*, const char*>>{
             {"Path","path"},{"Endpoint","endpoint"},{"LayerName","layer"},{"TileMatrixSet","matrix"},
             {"Style","style"},{"Version","version"},{"Format","format"},{"SRS","srs"},
             {"TileScheme","tileScheme"},{"Extensions","extensions"},{"StyleSLD","styleSld"},
             {"LocalStyleXML","localStyleXml"},{"LocalLayerName","localLayerName"},
             {"IdentifyType","identifyType"},{"IdentifyEndpoint","identifyEndpoint"},{"IdentifyLayer","identifyLayer"}})
        {
            std::string value = CPLGetXMLValue(node, field.first, "");
            if (std::string(field.second)=="path" || std::string(field.second)=="styleSld" || std::string(field.second)=="localStyleXml")
            {
                if (!value.empty() && std::filesystem::u8path(value).is_relative())
                    value = (std::filesystem::u8path(path).parent_path() / std::filesystem::u8path(value)).u8string();
                value = ResolveAppPath(value);
            }
            item.source.Add(field.second, value);
        }
        item.source.Add("minScale",std::atof(CPLGetXMLValue(node,"MinScale","0")));
        item.source.Add("maxScale",std::atof(CPLGetXMLValue(node,"MaxScale","0")));
        item.source.Add("recursive",Boolean(CPLGetXMLValue(node,"Recursive","true"),true));
        item.source.Add("native",mode==1);
        next.push_back(std::move(item));
    }
    if(mode==1)
        AddGlobeNativeShapes(next);
    layers_.swap(next);
    mode_=mode;
    file_=path;
    Xml base(CPLParseXMLFile(AppPath("BaseMapXml").c_str()),CPLDestroyXMLNode);
    const auto config=Root(base.get(),"BaseMap");
    const std::string altitude=CPLGetXMLValue(config,"AltitudeSource","auto");
    autoScale_=Boolean(CPLGetXMLValue(config,"AutoScale","true"),true);
    int sourceKind = altitude == "terrain-server" ? 2 : altitude == "terrain-local" ? 1 : 0;
    if (altitude == "auto")
    {
        const std::string server = CPLGetXMLValue(config, "TerrainServer.LayerJson", "");
        const std::string local = ResolveAppPath(CPLGetXMLValue(config, "TerrainLocal.LayerJson", ""));
        std::error_code error;
        if (server.find_first_not_of(" \t\r\n") != std::string::npos)
            sourceKind = 2;
        else if (!local.empty() && std::filesystem::is_regular_file(std::filesystem::u8path(local), error))
            sourceKind = 1;
    }
    SetHeightSource(sourceKind);
}

void CGlobeCatalog::SetHeightSource(int kind)
{
    Xml base(CPLParseXMLFile(AppPath("BaseMapXml").c_str()),CPLDestroyXMLNode);
    const auto root=Root(base.get(),"BaseMap");
    heightKind_=kind;
    heightPath_=kind==2?CPLGetXMLValue(root,"TerrainServer.LayerJson",""):
        kind==1?CPLGetXMLValue(root,"TerrainLocal.LayerJson",AppPath("TerrainLocalJson").c_str()):
        CPLGetXMLValue(root,"Elevation.Path",AppPath("ElevationRoot").c_str());
    if (kind!=2)
        heightPath_=ResolveAppPath(heightPath_);
    heightDll_=AppPath(kind?"TerrainTilesDll":"TerrainElevationDll");
}

void CGlobeCatalog::SetVisible(size_t i,bool visible)
{
    if(i>=layers_.size())
        return;
    layers_[i].visible=visible;
    layers_[i].source.Set("visual",visible);
}

void CGlobeCatalog::SetAutoScale(bool enabled)
{
    autoScale_=enabled;
}

int CGlobeCatalog::Mode()const
{
    return mode_;
}

int CGlobeCatalog::HeightKind()const
{
    return heightKind_;
}

bool CGlobeCatalog::AutoScale()const
{
    return autoScale_;
}

const std::vector<GlobeLayerEntry>& CGlobeCatalog::Layers()const
{
    return layers_;
}

const std::string& CGlobeCatalog::File()const
{
    return file_;
}

std::string CGlobeCatalog::Snapshot()const
{
    CPLJSONObject root;
    root.Add("version",1);
    root.Add("autoScale",autoScale_);
    root.Add("heightSource",heightPath_);
    root.Add("heightKind",heightKind_);
    root.Add("heightDll",heightDll_);
    root.Add("baseMapXml",AppPath("BaseMapXml"));
    CPLJSONArray sources;
    for(const auto& layer:layers_)
        sources.Add(layer.source);
    root.Add("sources",sources);
    return root.Format(CPLJSONObject::PrettyFormat::Plain);
}
