#pragma once
#include <cpl_json.h>
#include <string>
#include <vector>

struct GlobeLayerEntry
{
    std::string id, name, type, family, category;
    double scale = 0;
    bool visible = false;
    CPLJSONObject source;
};

class CGlobeCatalog
{
public:
    void Load(int mode);
    void SetVisible(size_t index, bool visible);
    void SetHeightSource(int kind);
    void SetAutoScale(bool enabled);
    int Mode() const;
    int HeightKind() const;
    bool AutoScale() const;
    const std::vector<GlobeLayerEntry>& Layers() const;
    std::string Snapshot() const;
    const std::string& File() const;
private:
    int mode_ = 2, heightKind_ = 0;
    bool autoScale_ = true;
    std::string file_, heightPath_, heightDll_;
    std::vector<GlobeLayerEntry> layers_;
};
