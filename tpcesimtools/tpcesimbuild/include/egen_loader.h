#pragma once

#include <memory>
#include <string>

namespace tpcesimbuild {

struct BuildConfig;
class ODBCHelper;

std::string validateEgenSettings(const BuildConfig& config);
std::string egenVersion();

// Construction reads and validates every input file before any database is touched.
class EgenDataset {
public:
    explicit EgenDataset(const BuildConfig& config);
    ~EgenDataset();
    void load();
    void writeMetadata(ODBCHelper& db) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace tpcesimbuild
