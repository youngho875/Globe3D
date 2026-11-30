#pragma once
#include <afxDockablePane.h>
#include <afxcmn.h>
#include <vector>
#include "GlobeCatalog.h"

class CGlobeLayersPane : public CDockablePane
{
public:
    void Rebuild(const CGlobeCatalog& catalog);
protected:
    afx_msg int OnCreate(LPCREATESTRUCT create);
    afx_msg void OnSize(UINT type, int width, int height);
    afx_msg void OnItemChanged(NMHDR* header, LRESULT* result);
    DECLARE_MESSAGE_MAP()
private:
    CTreeCtrl tree_;
    bool updating_ = false;
    void Collect(HTREEITEM item, bool visible, std::vector<size_t>& indices);
};
