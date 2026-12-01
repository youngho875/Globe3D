#include "pch.h"
#include "Globe3DDoc.h"
#include "Globe3DView.h"
#include "GlobeCommands.h"
#include <gl/GL.h>
#include <algorithm>
#include <cmath>

bool CGlobe3DView::PickEditor(CPoint pixel,GlobeCoordinate& coordinate)const
{
    const auto camera=NavigationCamera();
    const auto frame=navigation::MakeFrame(camera);
    const double scale=2*std::tan(geo::Pi/8)/std::max(1,camera.height);
    const auto ray=geo::unit(frame.forward+frame.right*((pixel.x-camera.width*.5)*scale)+frame.up*((camera.height*.5-pixel.y)*scale));
    if (scene_.PickTerrain(frame.eye.x,frame.eye.y,frame.eye.z,ray.x,ray.y,ray.z,coordinate.longitude,coordinate.latitude))
        return true;
    // The finite terrain patch does not cover the entire visible reference globe.
    // This is a position fallback only; analysis still requests real source elevation.
    const double b = geo::dot(frame.eye, ray);
    const double c = geo::dot(frame.eye, frame.eye) - geo::RadiusKm * geo::RadiusKm;
    const double discriminant = b * b - c;
    if (discriminant < 0) 
        return false;
    const double distance = -b - std::sqrt(discriminant);
    if (distance < 0) 
        return false;
    const auto hit = geo::geographic(frame.eye + ray * distance);
    coordinate = {hit.lon, hit.lat};
    return true;
}

CRect CGlobe3DView::ObjectBounds(const CPLJSONObject& object)const
{
    CRect bounds;bool first=true;
    auto add=[&](const CPLJSONObject& point)
    {
        auto pair=point.ToArray();
        if(pair.Size()!=2)
            return;
        double x=0,y=0;
        double height=0;
        scene_.CameraSurfaceHeight(pair[0].ToDouble(),pair[1].ToDouble(),height);
        if(!navigation::Project(NavigationCamera(),geo::position(pair[0].ToDouble(),pair[1].ToDouble(),height+.1),x,y))
            return;
        CPoint pixel((int)std::round(x),(int)std::round(y));
        if(first)
        {
            bounds=CRect(pixel,pixel);
            first=false;
        }
        else
        {
            bounds.left=std::min(bounds.left,pixel.x);
            bounds.right=std::max(bounds.right,pixel.x);
            bounds.top=std::min(bounds.top,pixel.y);
            bounds.bottom=std::max(bounds.bottom,pixel.y);
        }
    };
    for(auto point:object.GetArray("points"))
        add(point);
    if(object.GetString("kind")=="shape")
    {
        add(object["start"]);
        add(object["end"]);
    }
    if(first)
        return CRect();
    const int margin=object.GetString("kind")=="military"?(int)std::ceil(object.GetDouble("symbolSize",7)*96./25.4/2)+8:5;
    bounds.InflateRect(margin,margin);
    return bounds;
}

bool CGlobe3DView::EditMouseDown(UINT flags,CPoint pixel)
{
    if(editorTool_==0&&analysisTool_==0)
        return false;
    SetFocus();
    GlobeCoordinate point;
    if(!PickEditor(pixel,point))
        return true;
    if(analysisTool_)
    {
        AnalysisClick(point);
        return true;
    }
    if(editorTool_==-2)
    {
        workspace_.AddSymbol(pendingSymbol_,point);
        editorTool_=-1;ApplyStandalone(false);
        return true;
    }
    if(editorTool_==19||editorTool_==20)
    {
        draft_.push_back(point);
        Invalidate(FALSE);
        return true;
    }
    editorStart_=pixel;
    editorLast_=point;
    editorDown_=true;
    editorBox_=false;
    SetCapture();
    if(editorTool_>0)
    {
        draft_={point};
        return true;
    }
    const auto& objects=workspace_.Objects();
    int hit=-1;
    for(int i=(int)objects.size()-1;i>=0;--i)
        if(ObjectBounds(objects[i]).PtInRect(pixel))
        {
            hit=i;
            break;
        }
    if(hit>=0)
    {
        if((flags&MK_CONTROL) || !workspace_.Selected(hit))
            workspace_.Select({(size_t)hit},(flags&MK_CONTROL)!=0);
        workspace_.BeginChange();
    }
    else 
    {
        editorBox_=true;
        if(!(flags&MK_CONTROL))
            workspace_.Select({},false);
    }
    Invalidate(FALSE);
    return true;
}

bool CGlobe3DView::EditMouseMove(UINT flags,CPoint pixel)
{
    if(!editorDown_)
        return false;
    if(editorBox_)
    {
        editorEnd_=pixel;
        Invalidate(FALSE);
        return true;
    }
    GlobeCoordinate point;
    if(!PickEditor(pixel,point))
        return true;
    if(editorTool_>0)
    {
        if(draft_.size()==1)
            draft_.push_back(point);
        else 
            draft_.back()=point;
    }
    else
    {
        workspace_.MoveSelection(std::remainder(point.longitude-editorLast_.longitude,360.),point.latitude-editorLast_.latitude);
        editorLast_=point;ApplyStandalone(false);
    }
    Invalidate(FALSE);
    return true;
}

bool CGlobe3DView::EditMouseUp(UINT flags,CPoint pixel)
{
    if(!editorDown_)
        return editorTool_!=0;
    EditMouseMove(flags,pixel);
    editorDown_=false;
    if(GetCapture()==this)
        ReleaseCapture();
    if(editorBox_)
    {
        CRect box(editorStart_,pixel);
        box.NormalizeRect();
        std::vector<size_t> selected;
        const auto& objects=workspace_.Objects();
        for(size_t i=0;i<objects.size();++i)
        {
            CRect overlap;
            if(overlap.IntersectRect(box,ObjectBounds(objects[i])))
                selected.push_back(i);
        }
        workspace_.Select(selected,(flags&MK_CONTROL)!=0);
        editorBox_=false;
    }
    else if(editorTool_>0)
    {
        workspace_.AddShape(editorTool_,draft_);
        draft_.clear();
    }
    else 
        workspace_.EndChange();
    ApplyStandalone(false);
    return true;
}

void CGlobe3DView::FinishEditorShape()
{
    if(analysisTool_)
    {
        FinishAnalysis();
        return;
    }
    if((editorTool_==19 && draft_.size()>=2) || (editorTool_==20 && draft_.size()>=3))
        workspace_.AddShape(editorTool_,draft_);
    draft_.clear();
    ApplyStandalone(false);
}

void CGlobe3DView::OnLButtonDblClk(UINT flags,CPoint point)
{
    if(editorTool_==19||editorTool_==20||analysisTool_)
    {
        FinishEditorShape();
        return;
    }
    if(editorTool_==-1)
    {
        OnGlobeCommand(ID_G3_SYMBOL_EDIT);
        return;
    }
    CView::OnLButtonDblClk(flags,point);
}

void CGlobe3DView::DrawEditor()
{
    if(!standalone_)
        return;

    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_LINE_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,width_,height_,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glColor3d(0,.65,1);
    glLineWidth(1.5f);
    auto rectangle=[](const CRect& r)
    {
        glBegin(GL_LINE_LOOP);
        glVertex2i(r.left,r.top);
        glVertex2i(r.right,r.top);
        glVertex2i(r.right,r.bottom);
        glVertex2i(r.left,r.bottom);
        glEnd();
    };
    const auto& objects=workspace_.Objects();
    for(size_t i=0;i<objects.size();++i)
        if(workspace_.Selected(i))
        {
            const auto bounds=ObjectBounds(objects[i]);
            rectangle(bounds);

        }
    if(editorBox_)
    {
        CRect box(editorStart_,editorEnd_);
        box.NormalizeRect();
        rectangle(box);
    }
    glBegin(GL_LINE_STRIP);
    for(const auto& point:draft_)
    {
        double x,y,height=0;
        scene_.CameraSurfaceHeight(point.longitude,point.latitude,height);
        if(navigation::Project(NavigationCamera(),geo::position(point.longitude,point.latitude,height+.1),x,y))
            glVertex2d(x,y);
    }
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}
