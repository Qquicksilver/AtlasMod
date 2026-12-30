#include "Completions.hpp"
#include "AtlasServer.hpp"
#include "HardestCheck.hpp"

#include <Geode/Geode.hpp>
#include <set>

using namespace geode::prelude;

namespace atlas::completions {
    namespace {
        constexpr char const* kKey = "completions-disabled";

        int g_revision = 0;

        std::set<int>& disabledSet() {
            static std::set<int> ids;
            static bool loaded = false;
            if (loaded) return ids;
            loaded = true;
            auto json = matjson::parse(Mod::get()->getSavedValue<std::string>(kKey, ""));
            if (json.isErr() || !json.unwrap().isArray()) return ids;
            for (auto const& item : json.unwrap()) {
                int id = static_cast<int>(item.asInt().unwrapOr(0));
                if (id > 0) ids.insert(id);
            }
            return ids;
        }
    }

    bool isDisabled(int levelID) {
        return disabledSet().contains(levelID);
    }

    void setDisabled(int levelID, bool disabled) {
        if (levelID <= 0) return;
        auto& ids = disabledSet();
        bool changed = disabled ? ids.insert(levelID).second : ids.erase(levelID) > 0;
        if (!changed) return;

        auto arr = matjson::Value::array();
        for (int id : ids) arr.push(id);
        Mod::get()->setSavedValue<std::string>(kKey, arr.dump(0));

        g_revision++;
        hardest::invalidate();
        server::profileChanged();
    }

    int revision() {
        return g_revision;
    }
}
