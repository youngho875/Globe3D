#include "pch.h"
#include "GlobeLayersPane.h"
#include "Globe3DDoc.h"
#include "Globe3DView.h"
#include <map>
#include <atlconv.h>
BEGIN_MESSAGE_MAP(CGlobeLayersPane, CDockablePane)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_NOTIFY(TVN_ITEMCHANGED, 1, OnItemChanged)
END_MESSAGE_MAP()
int CGlobeLayersPane::OnCreate(LPCREATESTRUCT create)
{
    if(CDockablePane::OnCreate(create)==-1)
        return -1;
    return tree_.Create(WS_CHILD|WS_VISIBLE|TVS_HASLINES|TVS_LINESATROOT|TVS_HASBUTTONS|TVS_CHECKBOXES,
        CRect(0,0,0,0),this,1)?0:-1;
}

void CGlobeLayersPane::OnSize(UINT type,int width,int height)
{
    CDockablePane::OnSize(type,width,height);
    if(tree_.GetSafeHwnd())
        tree_.MoveWindow(0,0,width,height);
}

void CGlobeLayersPane::Rebuild(const CGlobeCatalog& catalog)
{
    if(!tree_.GetSafeHwnd())
        return;
    updating_=true;
    tree_.SetRedraw(FALSE);
    tree_.DeleteAllItems();
    std::map<std::string,HTREEITEM> groups;
    auto group=[&](const std::string& key,const std::string& name,HTREEITEM parent)
    {
        auto& item=groups[key];
        if(!item)
            item=tree_.InsertItem(CString(CA2W(name.c_str(),CP_UTF8)),parent);
        return item;
    };
    const auto& layers=catalog.Layers();
    for(size_t i=0;i<layers.size();++i)
    {
        const auto& layer=layers[i];
        std::string key=layer.type;
        auto parent=group(key,layer.type,TVI_ROOT);
        if(!layer.family.empty())
        {
            key+="|"+layer.family;
            parent=group(key,layer.family,parent);
        }
        if(layer.scale>0)
        {
            const auto name="1:"+std::to_string((long long)layer.scale);
            key+="|"+name;parent=group(key,name,parent);
        }
        if(!layer.category.empty())
        {
            key+="|"+layer.category;
            parent=group(key,layer.category,parent);
        }
        const auto item=tree_.InsertItem(CString(CA2W(layer.name.c_str(),CP_UTF8)),parent);
        tree_.SetItemData(item,i+1);
        tree_.SetCheck(item,layer.visible);
        if(layer.visible)
            for(auto p=parent;p;p=tree_.GetParentItem(p))
                tree_.SetCheck(p,TRUE);
    }
    for(auto root=tree_.GetRootItem(); root; root=tree_.GetNextSiblingItem(root))
        tree_.Expand(root,TVE_EXPAND);
    tree_.SetRedraw(TRUE);
    tree_.Invalidate();
    updating_=false;
}

void CGlobeLayersPane::Collect(HTREEITEM item,bool visible,std::vector<size_t>& indices)
{
    if(const auto data=tree_.GetItemData(item))
        indices.push_back(size_t(data-1));
    tree_.SetCheck(item,visible);
    for(auto child=tree_.GetChildItem(item);child;child=tree_.GetNextSiblingItem(child))
        Collect(child,visible,indices);
}

void CGlobeLayersPane::OnItemChanged(NMHDR* header,LRESULT* result)
{
    *result=0;
    
    if(updating_)
        return;
    const auto change=reinterpret_cast<NMTVITEMCHANGE*>(header);
    if(!((change->uStateNew^change->uStateOld)&TVIS_STATEIMAGEMASK))
        return;
    updating_=true;
    const bool visible=tree_.GetCheck(change->hItem)!=FALSE;
    std::vector<size_t> indices;
    Collect(change->hItem,visible,indices);
    updating_=false;
    auto frame=DYNAMIC_DOWNCAST(CFrameWnd,AfxGetMainWnd());
    auto view=frame?DYNAMIC_DOWNCAST(CGlobe3DView,frame->GetActiveView()):nullptr;
    if(view)
        view->SetLayerVisibility(indices,visible);
}
