#pragma once
#include <cpl_json.h>
#include <set>
#include <string>
#include <vector>

struct GlobeCoordinate { double longitude=0, latitude=0; };

class CGlobeWorkspace
{
public:
    CGlobeWorkspace();
    void BeginChange();
    void EndChange();
    void AddShape(int type,const std::vector<GlobeCoordinate>& points,bool analysis=false);
    void ClearAnalysis();
    void SetSymbolSize(double millimetres);
    void AddSymbol(const CPLJSONObject& symbol,GlobeCoordinate point);
    void ReplaceSymbol(size_t index,const CPLJSONObject& symbol);
    void Select(const std::vector<size_t>& indices,bool toggle);
    void MoveSelection(double longitudeDelta,double latitudeDelta);
    void DeleteSelection();
    void GroupSelection(bool ungroup);
    void Copy();
    void Paste();
    void Undo();
    void Redo();
    bool CanUndo()const;
    bool CanRedo()const;
    bool CanPaste()const;
    bool Selected(size_t index)const;
    const std::vector<CPLJSONObject>& Objects()const;
    void SetStyle(const char* name,const std::string& value);
    void SetStyle(const char* name,double value);
    void Apply(CPLJSONObject& scene)const;
    void AnnotateSelection(const std::string& text);
    void Save(const std::wstring& filename)const;
    void Load(const std::wstring& filename);
private:
    std::vector<CPLJSONObject> objects_;
    std::set<size_t> selected_;
    CPLJSONObject style_;
    std::string before_, clipboard_;
    std::vector<std::string> undo_,redo_;
    int nextGroup_=1;
    std::string State()const;
    void Restore(const std::string& state);
};
