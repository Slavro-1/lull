#pragma once

#include "lull/types.hpp"

#include <string>
#include <vector>

namespace lull {

class WorldCatalog {
public:
    bool loadFromDirectory(const std::string &worldsDir,
                           std::string *errorOut = nullptr,
                           bool includeUserWorlds = true);
    bool loadAdditionalDirectory(const std::string &worldsDir, bool markCustom = true);

    const std::vector<WorldManifest> &worlds() const { return m_worlds; }
    std::vector<WorldManifest> &worlds() { return m_worlds; }

    const WorldManifest *findById(const std::string &id) const;
    WorldManifest *findById(const std::string &id);
    int indexOf(const std::string &id) const;

    static std::string resolvePlatePath(const WorldManifest &world,
                                        const std::string &fileName,
                                        const std::string &cacheDir);

private:
    std::vector<WorldManifest> m_worlds;
};

} // namespace lull
