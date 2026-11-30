#pragma once
#include <memory>
#include <string>

// Nonblocking height cache. DLL requests and waits run only on its worker.
class CSceneGround
{
public:
    CSceneGround();
    ~CSceneGround();
    void Configure(const std::string& source, int kind, const std::string& dll);
    double Height(double longitude, double latitude);
    bool Sample(double longitude, double latitude, double& metres);
    int SampleStatus(double longitude, double latitude, double& metres); // 0=pending, 1=value, 2=NoData
    std::string Status() const;
    void SetDisplayScale(double scale);
private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};
