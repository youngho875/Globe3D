#include "pch.h"
#include "GlobeWorkspace.h"
#include <cpl_minixml.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <algorithm>
#include <cmath>
namespace
{
CPLJSONObject Clone(const CPLJSONObject& value)
{
    CPLJSONDocument doc;
    if(!doc.LoadMemory(value.Format(CPLJSONObject::PrettyFormat::Plain)))
        throw std::runtime_error("Invalid workspace object");
    return doc.GetRoot();
}

CPLJSONArray Pair(GlobeCoordinate point)
{
    CPLJSONArray pair;
    pair.Add(point.longitude);
    pair.Add(point.latitude);
    return pair;
}
}

CGlobeWorkspace::CGlobeWorkspace()
{
    style_.Add("lineColor",double(RGB(20,80,220)));
    style_.Add("fillColor",double(RGB(100,170,240)));
    style_.Add("lineAlpha",255);
    style_.Add("fillAlpha",80);
    style_.Add("width",2);
    style_.Add("lineEnabled",1);
    style_.Add("fillEnabled",1);
    style_.Add("font",u8"맑은 고딕");
    style_.Add("fontSize",14);
}

std::string CGlobeWorkspace::State()const
{
    CPLJSONObject root;
    CPLJSONArray objects;
    for(const auto& o:objects_)
        objects.Add(o);
    root.Add("objects",objects);
    root.Add("style",style_);
    root.Add("nextGroup",nextGroup_);
    return root.Format(CPLJSONObject::PrettyFormat::Plain);
}

void CGlobeWorkspace::Restore(const std::string& text)
{
    CPLJSONDocument doc;
    if(!doc.LoadMemory(text))
        throw std::runtime_error("Invalid workspace state");
    std::vector<CPLJSONObject> next;
    for(auto object:doc.GetRoot().GetArray("objects"))
        next.push_back(Clone(object));
    objects_.swap(next);
    style_=Clone(doc.GetRoot()["style"]);
    nextGroup_=doc.GetRoot().GetInteger("nextGroup",1);
    selected_.clear();
}

void CGlobeWorkspace::BeginChange()
{
    if(before_.empty())
        before_=State();
}

void CGlobeWorkspace::EndChange()
{
    if(before_.empty())
        return;
    if(before_!=State())
    {
        undo_.push_back(before_);
        if(undo_.size()>100)
            undo_.erase(undo_.begin());
        redo_.clear();
    }
    before_.clear();
}

void CGlobeWorkspace::AddShape(int type,const std::vector<GlobeCoordinate>& points,bool analysis)
{
    if(points.size()<2)
        return;BeginChange();
    CPLJSONObject object;
    object.Add("analysis",analysis);
    object.Add("kind","shape");
    object.Add("type",type);
    object.Add("layer",1);
    object.Add("group",0);
    object.Add("style",Clone(style_));
    object.Add("start",Pair(points.front()));
    object.Add("end",Pair(points.back()));
    CPLJSONArray pairs;
    for(const auto& p:points)
        pairs.Add(Pair(p));
    object.Add("points",pairs);
    objects_.push_back(object);
    selected_={objects_.size()-1};
    EndChange();
}

void CGlobeWorkspace::AddSymbol(const CPLJSONObject& symbol,GlobeCoordinate point)
{
    BeginChange();
    auto object=Clone(symbol);
    object.Set("kind","military");
    object.Set("layer",1);
    object.Set("group",0);
    CPLJSONArray points;
    points.Add(Pair(point));
    object.Set("points",points);
    objects_.push_back(object);
    selected_={objects_.size()-1};
    EndChange();
}

void CGlobeWorkspace::ReplaceSymbol(size_t index,const CPLJSONObject& symbol)
{
    if(index>=objects_.size() || objects_[index].GetString("kind")!="military")
        return;
    BeginChange();
    objects_[index]=Clone(symbol);
    EndChange();
}

void CGlobeWorkspace::Select(const std::vector<size_t>& indices,bool toggle)
{
    if(!toggle)
        selected_.clear();
    for(size_t index:indices)
    {
        if(index>=objects_.size())
            continue;
        const bool remove=toggle && selected_.count(index);
        const int group=objects_[index].GetInteger("group");
        for(size_t i=0;i<objects_.size();++i)
            if(i==index || (group>0 && objects_[i].GetInteger("group")==group))
            {
                if(remove)
                    selected_.erase(i);
                else 
                    selected_.insert(i);
            }
    }
}

void CGlobeWorkspace::MoveSelection(double dx,double dy)
{
    auto move=[&](const CPLJSONObject& point)
    {
        auto p=point.ToArray();
        return Pair({std::remainder(p[0].ToDouble()+dx,360.),std::clamp(p[1].ToDouble()+dy,-89.999,89.999)});
    };
    for(size_t index:selected_)
    {
        auto& o=objects_[index];
        CPLJSONArray points;
        for(auto p:o.GetArray("points"))
            points.Add(move(p));
        o.Set("points",points);
        if(o.GetString("kind")=="shape")
        {
            o.Set("start",move(o["start"]));
            o.Set("end",move(o["end"]));
        }
    }
}

void CGlobeWorkspace::DeleteSelection()
{
    BeginChange();
    for(auto it=selected_.rbegin(); it!=selected_.rend(); ++it)
        objects_.erase(objects_.begin()+*it);
    selected_.clear();
    EndChange();
}

void CGlobeWorkspace::GroupSelection(bool ungroup)
{
    if(selected_.empty() || (!ungroup&&selected_.size()<2))
        return;
    BeginChange();
    const int group=ungroup?0:nextGroup_++;
    for(size_t i:selected_)
        objects_[i].Set("group",group);
    EndChange();
}

void CGlobeWorkspace::Copy()
{
    CPLJSONArray objects;
    for(size_t i:selected_)
        objects.Add(objects_[i]);
    clipboard_=objects.Format(CPLJSONObject::PrettyFormat::Plain);
}

void CGlobeWorkspace::Paste()
{
    CPLJSONDocument doc;
    if(clipboard_.empty() || !doc.LoadMemory(clipboard_))
        return;
    BeginChange();
    selected_.clear();
    for(auto object:doc.GetRoot().ToArray())
    {
        auto next=Clone(object);
        next.Set("group",0);
        objects_.push_back(next);
        selected_.insert(objects_.size()-1);
    }
    MoveSelection(.001,.001);
    EndChange();
}

void CGlobeWorkspace::Undo()
{
    if(undo_.empty())
        return;
    redo_.push_back(State());
    Restore(undo_.back());
    undo_.pop_back();
    before_.clear();
}

void CGlobeWorkspace::Redo()
{
    if(redo_.empty())
        return;
    undo_.push_back(State());
    Restore(redo_.back());
    redo_.pop_back();
    before_.clear();
}

bool CGlobeWorkspace::CanUndo()const
{
    return !undo_.empty();
}

bool CGlobeWorkspace::CanRedo()const
{
    return !redo_.empty();
}

bool CGlobeWorkspace::CanPaste()const
{
    return !clipboard_.empty();
}

bool CGlobeWorkspace::Selected(size_t index)const
{
    return selected_.count(index)!=0;
}

const std::vector<CPLJSONObject>& CGlobeWorkspace::Objects()const
{
    return objects_;
}

void CGlobeWorkspace::SetStyle(const char* name,const std::string& value)
{
    BeginChange();
    style_.Set(name,value);
    for(size_t i:selected_)
        if(objects_[i].GetString("kind")=="shape")
            objects_[i]["style"].Set(name,value);
    EndChange();
}

void CGlobeWorkspace::SetStyle(const char* name,double value)
{
    BeginChange();
    style_.Set(name,value);
    for(size_t i:selected_)
        if(objects_[i].GetString("kind")=="shape")
            objects_[i]["style"].Set(name,value);
    EndChange();
}

void CGlobeWorkspace::Apply(CPLJSONObject& scene)const
{
    CPLJSONArray shapes,symbols,layers;
    CPLJSONObject layer;
    layer.Add("id",1);
    layer.Add("visible",true);
    layer.Add("name",u8"상황도");
    layers.Add(layer);
    for(const auto& object:objects_)
    {
        if(object.GetString("kind")=="military")
            symbols.Add(object);
        else 
            shapes.Add(object);
    }
    scene.Set("overlays",shapes);
    scene.Set("military",symbols);
    scene.Set("overlayLayers",layers);
}

void CGlobeWorkspace::Save(const std::wstring& filename)const
{
    std::unique_ptr<CPLXMLNode,decltype(&CPLDestroyXMLNode)> root(CPLCreateXMLNode(nullptr,CXT_Element,"GlobeWorkspace"),CPLDestroyXMLNode);
    CPLSetXMLValue(root.get(),"#version","1");
    CPLSetXMLValue(root.get(),"#coordinates","WGS84");
    CPLSetXMLValue(root.get(),"State",State().c_str());
    const auto path = std::filesystem::path(filename);
    const auto temp = std::filesystem::path(filename + L".tmp");
    if(!CPLSerializeXMLTreeToFile(root.get(),temp.u8string().c_str()))
        throw std::runtime_error("Cannot save workspace XML");
    if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot replace workspace XML");
}

void CGlobeWorkspace::Load(const std::wstring& filename)
{
    std::unique_ptr<CPLXMLNode,decltype(&CPLDestroyXMLNode)> doc(CPLParseXMLFile(std::filesystem::path(filename).u8string().c_str()),CPLDestroyXMLNode);
    auto root=doc.get();
    while(root && (root->eType!=CXT_Element || std::string(root->pszValue)!="GlobeWorkspace"))
        root=root->psNext;
    if(!root||std::string(CPLGetXMLValue(root,"version",""))!="1")
        throw std::runtime_error("Unsupported GlobeWorkspace XML");
    BeginChange();
    Restore(CPLGetXMLValue(root,"State",""));EndChange();
}

void CGlobeWorkspace::AnnotateSelection(const std::string& text)
{
    BeginChange();
    for(size_t i:selected_)
        if(objects_[i].GetString("kind")=="shape")
            objects_[i]["style"].Set("text",text);
    EndChange();
}


void CGlobeWorkspace::ClearAnalysis()
{
    BeginChange();
    objects_.erase(std::remove_if(objects_.begin(),objects_.end(),[](const CPLJSONObject& object)
        {
            return object.GetBool("analysis");
        }),objects_.end());
    selected_.clear();
    EndChange();
}

void CGlobeWorkspace::SetSymbolSize(double millimetres)
{
    BeginChange();
    for(auto i:selected_)
        if(objects_[i].GetString("kind")=="military")
            objects_[i].Set("symbolSize",millimetres);
    EndChange();
}
