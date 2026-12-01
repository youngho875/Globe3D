#include "pch.h"
#include "Globe3DDoc.h"
#include "Globe3DView.h"
#include "GlobeProfileDialog.h"
#include "GlobeCommands.h"
#include "MainFrm.h"
#include <algorithm>
#include <sstream>
#include <iomanip>

GlobeHeightSource CGlobe3DView::AnalysisSource()const
{
    CPLJSONDocument doc;
    doc.LoadMemory(catalog_.Snapshot());
    const auto root=doc.GetRoot();
    return {root.GetString("heightSource"),root.GetString("heightDll"),root.GetInteger("heightKind")};
}

void CGlobe3DView::AnalysisClick(GlobeCoordinate point)
{
    if(analysisTool_==4)
    {
        const auto source=AnalysisSource();
        const double range = analysisRange_;
        const double height = observerHeight_;
        const auto cancel=analysisCancel_;
        analysisJobs_.push_back({4,std::async(std::launch::async,[=]{return CGlobeAnalysis::Viewshed(point,range,height,source,cancel);}),cancel});
        if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
            frame->WriteOutput(L"가시권 계산 중 — 완료 후 지도에 결과를 표시합니다.");
        analysisTool_=0;
        editorTool_=0;
        draft_.clear();
        return;
    }
    if(analysisTool_==5)
    {
        std::vector<GlobeCoordinate> circle;
        for(int angle=0;angle<=360;angle+=3)
            circle.push_back(CGlobeAnalysis::Destination(point,angle,analysisRange_));
        workspace_.AddShape(19,circle,true);
        workspace_.AnnotateSelection(std::to_string(int(analysisRange_)) + " m");
        for(int angle=0;angle<360;angle+=45)
            workspace_.AddShape(1,{point,CGlobeAnalysis::Destination(point,angle,analysisRange_)},true);
        analysisTool_=0;
        editorTool_=0;
        ApplyStandalone(false);
        return;
    }
    if (draft_.empty() || CGlobeAnalysis::Distance(draft_.back(), point) > .01)
        draft_.push_back(point);
    Invalidate(FALSE);
}

void CGlobe3DView::FinishAnalysis()
{
    const int mode=analysisTool_;
    if(mode<1 || mode>3)
        return;
    if((mode==1 || mode==3) && draft_.size()<2)
        return;
    if(mode==2 && draft_.size()<3)
        return;
    if(mode==3)
    {
        const auto points=draft_;
        const auto source=AnalysisSource();
        const auto cancel=analysisCancel_;
        if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
            frame->WriteOutput(L"지형 단면도 계산 중 — 고도 조회가 완료되면 단면도 창을 엽니다.");
        analysisJobs_.push_back({3,std::async(std::launch::async,[=]{return CGlobeAnalysis::Profile(points,source,cancel);}),cancel});
    }
    workspace_.AddShape(mode==2?20:19,draft_,true);
    if(mode==1 || mode==2)
    {
        double value=0;
        if(mode==2)
            value=CGlobeAnalysis::Area(draft_);
        else 
            for(size_t i=1;i<draft_.size();++i)
                value+=CGlobeAnalysis::Distance(draft_[i-1],draft_[i]);
        std::ostringstream label;
        label<<std::fixed<<std::setprecision(2);
        if(mode==1)
            label<<value/1000<<" km";
        else 
            label<<value/1000000<<" km2";
        workspace_.AnnotateSelection(label.str());
        if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
            frame->WriteOutput(CString(CA2W(label.str().c_str(),CP_UTF8)));
    }
    draft_.clear();
    analysisTool_=0;
    editorTool_=0;
    ApplyStandalone(false);
}

void CGlobe3DView::PollAnalysis()
{
    for(auto it=analysisJobs_.begin();it!=analysisJobs_.end();)
    {
        if(it->future.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)
        {
            ++it;
            continue;
        }
        try
        {
            auto result=it->future.get();
            if(it->cancel&&it->cancel->load())
            {
                it=analysisJobs_.erase(it);
                continue;
            }
            if(!result.error.empty())
            {
                if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
                    frame->WriteOutput(CString(CA2W(result.error.c_str(),CP_UTF8)));
            }
            else if(it->mode==3)
                CGlobeProfileDialog::Open(result.profile,this);
            else 
                scene_.AddViewshed(std::move(result));
        }
        catch(const std::exception& error)
        {
            if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))                
                frame->WriteOutput(CString(CA2W(error.what(),CP_UTF8)));
        }
        it=analysisJobs_.erase(it);
    }
}
