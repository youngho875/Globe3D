#include "pch.h"
#include "Globe3DDoc.h"
#include "Globe3DView.h"
#include "GlobeCommands.h"
#include "MainFrm.h"
#include "GlobeProfileDialog.h"
#include <algorithm>
#include <atlconv.h>

void CGlobe3DView::LoadStandalone(int mode)
{
    if(loadingCatalog_.valid())
        return;
    loadingCatalog_=std::async(std::launch::async,[mode] 
        {
            CGlobeCatalog next;
            next.Load(mode);
            return next;
        });
}

void CGlobe3DView::PollStandalone()
{
    if(!loadingCatalog_.valid() || loadingCatalog_.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)
        return;
    try
    {
        catalog_=loadingCatalog_.get();
        standalone_=true;
        ApplyStandalone();
    }
    catch(const std::exception& error)
    {
        OutputDebugStringA(error.what());
        AfxMessageBox(CString(CA2W(error.what(),CP_UTF8)));
    }
}

void CGlobe3DView::ApplyStandalone(bool refreshTree)
{
    CPLJSONDocument document;
    if(document.LoadMemory(catalog_.Snapshot()))
    {
        auto snapshot=document.GetRoot();
        workspace_.Apply(snapshot);
        scene_.SetSnapshot(snapshot.Format(CPLJSONObject::PrettyFormat::Plain));
    }
    scene_.SetTerrainVisible(terrainVisible_);
    scene_.SetHeightScale(exaggeration_);
    if(refreshTree)
        if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
            frame->RefreshMapLayers(catalog_);
    Invalidate(FALSE);
}

void CGlobe3DView::SetLayerVisibility(const std::vector<size_t>& indices,bool visible)
{
    standalone_=true;
    for(const auto index:indices)
        catalog_.SetVisible(index,visible);
    ApplyStandalone();
}

void CGlobe3DView::OnGlobeCommand(UINT id)
{
    if(id>=ID_G3_PAN)
        standalone_=true;
    if(id!=ID_G3_IDENTIFY && id!=ID_G3_SEARCH && id!=ID_G3_SEARCH_TEXT)
        identifyMode_=false;
    if(id>=ID_G3_SELECT&&id<=ID_G3_SYMBOL)
    {
        analysisTool_=0;
        draft_.clear();
    }
    switch(id)
    {
    case ID_G3_IDENTIFY:
        identifyMode_=!identifyMode_;
        editorTool_=0;
        analysisTool_=0;
        break;
    case ID_G3_SEARCH_TEXT:
    case ID_G3_SEARCH:
    {
        auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame());
        if(!frame)
            break;
        const auto text=frame->GlobeRibbonValue(ID_G3_SEARCH_TEXT);
        if(text.IsEmpty())
            break;
        StartMapQuery({lon_,lat_},std::string(CW2A(text,CP_UTF8)));
        break;
    }
    case ID_G3_DISTANCE:
    case ID_G3_AREA:
    case ID_G3_PROFILE:
    case ID_G3_VIEWSHED:
    case ID_G3_BEARING:
        standalone_=true;
        StopNavigation();
        mouseAction_=MouseAction::None;mouseButton_=0;
        analysisTool_=int(id-ID_G3_DISTANCE)+1;
        editorTool_=0;
        draft_.clear();
        SetFocus();
        break;
    case ID_G3_ANALYSIS_RANGE:
    case ID_G3_OBSERVER_HEIGHT:
    {
        const auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame());
        if(!frame)
            break;
        const double value=_wtof(frame->GlobeRibbonValue(id));
        if(id==ID_G3_ANALYSIS_RANGE)
            analysisRange_=std::clamp(value,1.,100000.);
        else 
            observerHeight_=std::clamp(value,0.,10000.);
        break;
    }
    case ID_G3_ANALYSIS_FINISH:
        FinishAnalysis();
        SetFocus();
        break;
    case ID_G3_ANALYSIS_CANCEL:
        analysisTool_=0;
        draft_.clear();
        editorDown_=false;
        if(GetCapture()==this)
            ReleaseCapture();
        SetFocus();
        break;
    case ID_G3_CLEAR_ANALYSIS:
        *analysisCancel_=true;
        analysisCancel_=std::make_shared<std::atomic_bool>(false);
        analysisTool_=0;
        draft_.clear();
        scene_.ClearAnalysis();
        workspace_.ClearAnalysis();
        CGlobeProfileDialog::CloseAll();
        ApplyStandalone(false);
        SetFocus();
        break;
    case ID_G3_SYMBOL_SIZE:
    {
        const auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame());
        if(!frame)
            break;
        const double size=std::clamp(_wtof(frame->GlobeRibbonValue(id)),1.,50.);
        pendingSymbol_.Set("symbolSize",size);
        workspace_.SetSymbolSize(size);
        ApplyStandalone(false);
        break;
    }
    case ID_G3_PAN:
        analysisTool_=0;
        editorTool_=0;
        draft_.clear();
        break;
    case ID_G3_SELECT:
        editorTool_=-1;
        break;
    case ID_G3_LINE:
        editorTool_=1;
        break;
    case ID_G3_RECTANGLE:
        editorTool_=3;
        break;
    case ID_G3_ELLIPSE:
        editorTool_=4;
        break;
    case ID_G3_POLYLINE:
        editorTool_=19;
        draft_.clear();
        break;
    case ID_G3_POLYGON:
        editorTool_=20;
        draft_.clear();
        break;
    case ID_G3_TEXT:
        editorTool_=18;
        break;
    case ID_G3_SYMBOL:
        if(scene_.ChooseSymbol(this,pendingSymbol_,false))
            editorTool_=-2;
        break;
    case ID_G3_SYMBOL_EDIT:
        for(size_t i=0;i<workspace_.Objects().size();++i)
        {
            if(!workspace_.Selected(i) || workspace_.Objects()[i].GetString("kind")!="military")
                continue;
            CPLJSONDocument copy;
            copy.LoadMemory(workspace_.Objects()[i].Format(CPLJSONObject::PrettyFormat::Plain));
            auto symbol=copy.GetRoot();
            if(scene_.ChooseSymbol(this,symbol,true))
            {
                workspace_.ReplaceSymbol(i,symbol);
                ApplyStandalone(false);
            }
            break;
        }
        break;
    case ID_G3_UNDO:
        workspace_.Undo();
        ApplyStandalone();
        break;
    case ID_G3_REDO:
        workspace_.Redo();
        ApplyStandalone();
        break;
    case ID_G3_COPY:
        workspace_.Copy();
        break;
    case ID_G3_CUT:
        workspace_.Copy();
        workspace_.DeleteSelection();
        ApplyStandalone();
        break;
    case ID_G3_PASTE:
        workspace_.Paste();
        ApplyStandalone();
        break;
    case ID_G3_DELETE:
        workspace_.DeleteSelection();
        ApplyStandalone();
        break;
    case ID_G3_GROUP:
    case ID_G3_UNGROUP:
        workspace_.GroupSelection(id==ID_G3_UNGROUP);
        ApplyStandalone();
        break;
    case ID_G3_TEXT_VALUE:
    case ID_G3_FONT_VALUE:
    case ID_G3_SIZE_VALUE:
    {
        const auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame());
        if(!frame)
            break;
        const auto text=frame->GlobeRibbonValue(id);
        if(id==ID_G3_SIZE_VALUE)
            workspace_.SetStyle("fontSize",std::clamp(_wtof(text),1.,200.));
        else
            workspace_.SetStyle(id==ID_G3_TEXT_VALUE?"text":"font",std::string(CW2A(text,CP_UTF8)));
        ApplyStandalone();break;
    }
    case ID_G3_SAVE:
    case ID_G3_OPEN:
    {
        CFileDialog dialog(id==ID_G3_OPEN,L"xml",L"globe-workspace.xml",
            id==ID_G3_OPEN?OFN_FILEMUSTEXIST:OFN_OVERWRITEPROMPT,L"Globe3D workspace (*.xml)|*.xml||",this);
        if(dialog.DoModal()!=IDOK)
            break;
        try 
        {
            if(id==ID_G3_OPEN)
                workspace_.Load(dialog.GetPathName().GetString());
            else 
                workspace_.Save(dialog.GetPathName().GetString());
            ApplyStandalone();
        }
        catch(const std::exception& error)
        {
            AfxMessageBox(CString(CA2W(error.what(),CP_UTF8)));
        }
        break;
    }
    case ID_G3_LOCAL:
        LoadStandalone(1);
        break;
    case ID_G3_TILES: 
        LoadStandalone(2);
        break;
    case ID_G3_NETWORK: 
        LoadStandalone(3);
        break;
    case ID_G3_RELOAD:
        LoadStandalone(catalog_.Mode()); 
        break;
    case ID_G3_DTED: 
    case ID_G3_TERRAIN_LOCAL: 
    case ID_G3_TERRAIN_SERVER:
        standalone_=true;
        *analysisCancel_=true;
        analysisCancel_=std::make_shared<std::atomic_bool>(false);
        scene_.ClearAnalysis();
        catalog_.SetHeightSource(id-ID_G3_DTED);
        ApplyStandalone();
        break;
    case ID_G3_TERRAIN_SHOW:
        terrainVisible_=!terrainVisible_;
        scene_.SetTerrainVisible(terrainVisible_);
        break;
    case ID_G3_HEIGHT_1:
    case ID_G3_HEIGHT_2: 
    case ID_G3_HEIGHT_5:
        exaggeration_=id==ID_G3_HEIGHT_1?1:id==ID_G3_HEIGHT_2?2:5;
        scene_.SetHeightScale(exaggeration_);
        break;
    case ID_G3_ZOOM_IN: 
    case ID_G3_ZOOM_OUT:
    {
        auto camera=NavigationCamera();
        camera.rangeKm=std::clamp(camera.rangeKm*(id==ID_G3_ZOOM_IN?.5:2),.005,200000.);
        ApplyNavigation(camera);
        break;
    }
    case ID_G3_HOME:
        local_=false;
        distance_=20000;
        perspectivePitch_=0;
        perspectiveHeading_=0;
        break;
    case ID_G3_GRID:
        grid_=!grid_;
        break;
    case ID_G3_AUTOSCALE:
        catalog_.SetAutoScale(!catalog_.AutoScale());
        ApplyStandalone();
        break;
    case ID_G3_MODELS:
        scene_.SetModelsVisible(!scene_.ModelsVisible());
        break;
    case ID_G3_MODEL_FOCUS:
        GoToFirstModel();
        break;
    case ID_G3_SYNC_START:
        if(viewSync_.Start(CaptureSyncState()))
            standalone_=false;
        else 
            AfxMessageBox(L"동기화를 시작하지 못했습니다.");
        break;
    case ID_G3_SYNC_STOP:
        viewSync_.Stop();
        standalone_=true;
        ApplyStandalone();
        break;
    case ID_G3_LAYERS:
        if(auto frame=DYNAMIC_DOWNCAST(CMainFrame,GetParentFrame()))
            frame->ShowMapLayers();
        break;
    }
    Invalidate(FALSE);
}

void CGlobe3DView::OnUpdateGlobeCommand(CCmdUI* ui)
{
    ui->Enable(!loadingCatalog_.valid());
    switch(ui->m_nID)
    {
    case ID_G3_ANALYSIS_FINISH:
        ui->Enable((analysisTool_==2 && draft_.size()>=3) || ((analysisTool_==1 || analysisTool_==3) && draft_.size()>=2));
        break;
    case ID_G3_ANALYSIS_CANCEL:
        ui->Enable(analysisTool_!=0 || !draft_.empty());
        break;
    case ID_G3_DISTANCE:
    case ID_G3_AREA:
    case ID_G3_PROFILE:
    case ID_G3_VIEWSHED:
    case ID_G3_BEARING:
        ui->SetCheck(analysisTool_==int(ui->m_nID-ID_G3_DISTANCE)+1);
        break;
    case ID_G3_IDENTIFY:
        ui->SetCheck(identifyMode_);
        break;
    case ID_G3_UNDO:
        ui->Enable(workspace_.CanUndo());
        break;
    case ID_G3_REDO:
        ui->Enable(workspace_.CanRedo());
        break;
    case ID_G3_PASTE:
        ui->Enable(workspace_.CanPaste());
        break;
    case ID_G3_PAN:
        ui->SetCheck(editorTool_==0);
        break;
    case ID_G3_SELECT:
        ui->SetCheck(editorTool_==-1);
        break;
    case ID_G3_LOCAL:
        ui->SetCheck(standalone_&&catalog_.Mode()==1);
        break;
    case ID_G3_TILES:
        ui->SetCheck(standalone_&&catalog_.Mode()==2);
        break;
    case ID_G3_NETWORK:
        ui->SetCheck(standalone_&&catalog_.Mode()==3);
        break;
    case ID_G3_TERRAIN_SHOW:
        ui->SetCheck(terrainVisible_);
        break;
    case ID_G3_DTED:
    case ID_G3_TERRAIN_LOCAL:
    case ID_G3_TERRAIN_SERVER:
        ui->SetCheck(catalog_.HeightKind()==int(ui->m_nID-ID_G3_DTED));
        break;
    case ID_G3_HEIGHT_1:
        ui->SetCheck(exaggeration_==1);
        break;
    case ID_G3_HEIGHT_2:
        ui->SetCheck(exaggeration_==2);
        break;
    case ID_G3_HEIGHT_5:
        ui->SetCheck(exaggeration_==5);
        break;
    case ID_G3_GRID:
        ui->SetCheck(grid_);
        break;
    case ID_G3_AUTOSCALE:
        ui->SetCheck(catalog_.AutoScale());
        break;
    case ID_G3_MODELS:
        ui->SetCheck(scene_.ModelsVisible());
        break;
    case ID_G3_SYNC_START:
        ui->Enable(standalone_);
        break;
    case ID_G3_SYNC_STOP:
        ui->Enable(!standalone_);
        break;
    }
}
