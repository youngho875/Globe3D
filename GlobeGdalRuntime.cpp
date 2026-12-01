#include "pch.h"
#include "GlobeGdalRuntime.h"
#include <filesystem>
#include <vector>
#include <ogr_srs_api.h>
#include <cpl_conv.h>

void ConfigureGlobeGdalThread()
{
    wchar_t name[32768]={};
    GetModuleFileNameW(GetModuleHandleW(L"gdal.dll"),name,32768);
    std::vector<std::filesystem::path> candidates;
    candidates.push_back(std::filesystem::path(name).parent_path()/L"proj9/share");
    GetModuleFileNameW(nullptr,name,32768);
    auto base=std::filesystem::path(name).parent_path();
    for(int i=0;i<5&&!base.empty();++i)
    {
        candidates.push_back(base/L"proj9/share");
        candidates.push_back(base/L"gdal_sdk/bin/proj9/share");
        candidates.push_back(base/L"share/proj");
        const auto parent=base.parent_path();
        if(parent==base)
            break;
        base=parent;
    }
    for(const auto& candidate:candidates)
    {
        std::error_code error;
        if(!std::filesystem::is_regular_file(candidate/L"proj.db",error))
            continue;
        const auto path=candidate.lexically_normal().u8string();
        const char* paths[]={path.c_str(),nullptr};
        OSRSetPROJSearchPaths(paths);
        break;
    }
    CPLSetThreadLocalConfigOption("GDAL_HTTP_TIMEOUT","15");
    CPLSetThreadLocalConfigOption("GDAL_HTTP_CONNECTTIMEOUT","5");
}
