#include "pch.h"
#include "Globe3DDoc.h"
#include "Globe3DView.h"
#include "MainFrm.h"
#include <algorithm>

void CGlobe3DView::StartMapQuery(GlobeCoordinate point,const std::string& text)
{
    if(query_.valid())
        return;
    auto layers=catalog_.Layers();
    for(auto& layer:layers)
    {
        CPLJSONDocument copy;
        copy.LoadMemory(layer.source.Format(CPLJSONObject::PrettyFormat::Plain));
        layer.source=copy.GetRoot();
    }
    const auto view=CaptureSyncState();
    const double mpp=view.metresPerPixel;
    const double radius=text.empty()?mpp*6:mpp*std::max(width_,height_);
    const auto cancel=analysisCancel_;
    queryWasSearch_=!text.empty();
    query_=std::async(std::launch::async,[=]{return QueryGlobeFeatures(layers,point,radius,mpp,text,cancel);});
}

void CGlobe3DView::PollMapQuery()
{
    if(!query_.valid() || query_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)
        return;
    try
    {
        auto result=query_.get();
        queryResults_=std::move(result.features);
        auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame());
        if(!frame)
            return;
        if(!result.error.empty())
            frame->WriteOutput(CString(CA2W(result.error.c_str(),CP_UTF8)));
        if(queryResults_.empty())
        {
            frame->WriteOutput(L"해당 범위에서 검색 / 속성조회 결과가 없습니다.");
            return;
        }
        frame->ClearFeatureResults();
        for(size_t i=0;i<queryResults_.size();++i)
        {
            const auto& feature=queryResults_[i];
            const auto line=feature.layer+" | "+feature.summary;
            frame->AddFeatureResult(CString(CA2W(line.c_str(),CP_UTF8)),i);
        }
        if(!queryWasSearch_)
            ShowQueryResult(0,false);
    }
    catch(const std::exception& error)
    {
        if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
            frame->WriteOutput(CString(CA2W(error.what(),CP_UTF8)));
    }
}

void CGlobe3DView::ShowQueryResult(size_t index,bool move)
{
    if(index>=queryResults_.size())
        return;
    
    const auto& feature=queryResults_[index];
    if(move)
    {
        StopNavigation();
        lon_=feature.center.longitude;
        lat_=feature.center.latitude;
    }
    std::string geometry=feature.geometryJson;
    if(geometry.empty())
    {
        CPLJSONObject point;
        point.Add("type","Point");
        CPLJSONArray coordinates;
        coordinates.Add(feature.center.longitude);
        coordinates.Add(feature.center.latitude);
        point.Add("coordinates",coordinates);
        geometry=point.Format(CPLJSONObject::PrettyFormat::Plain);
    }
    scene_.SetHighlight(geometry,queryWasSearch_?RGB(0,0,160):RGB(255,0,0));
    Invalidate(FALSE);
}
