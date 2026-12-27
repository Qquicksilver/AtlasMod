#include "RecentPlayers.hpp"
#include "Text.hpp"

#include <Geode/Geode.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace atlas::recent {
    namespace {
        constexpr char const* kKey = "players-recent"; // JSON [{"n": name, "a": account id}, ...]

        void save(std::vector<Entry> const& entries) {
            auto arr = matjson::Value::array();
            for (auto const& e : entries) {
                auto item = matjson::Value::object();
                item["n"] = e.name;
                item["a"] = e.accountID;
                arr.push(item);
            }
            Mod::get()->setSavedValue<std::string>(kKey, arr.dump(0));
        }
    }

    std::vector<Entry> load() {
        std::vector<Entry> out;
        auto json = matjson::parse(Mod::get()->getSavedValue<std::string>(kKey, "[]"));
        if (json.isErr() || !json.unwrap().isArray()) return out;
        for (auto const& item : json.unwrap()) {
            Entry e;
            e.name = text::sanitize(item["n"].asString().unwrapOr(""), false);
            e.accountID = static_cast<int>(item["a"].asInt().unwrapOr(0));
            if (e.accountID > 0 && !e.name.empty() && out.size() < kMax) out.push_back(std::move(e));
        }
        return out;
    }

    void add(std::string const& name, int accountID) {
        Entry entry{text::sanitize(name, false), accountID};
        if (entry.accountID <= 0 || entry.name.empty()) return;
        auto entries = load();
        std::erase_if(entries, [&](Entry const& e) { return e.accountID == entry.accountID; });
        entries.insert(entries.begin(), std::move(entry));
        if (entries.size() > kMax) entries.resize(kMax);
        save(entries);
    }

    void clear() {
        save({});
    }
}
