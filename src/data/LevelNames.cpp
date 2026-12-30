#include "LevelNames.hpp"
#include "LevelNamesParse.hpp"
#include "AtlasServer.hpp"
#include "Cache.hpp"
#include "Http.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <chrono>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>

using namespace geode::prelude;

namespace atlas::levelnames {
    namespace {
        constexpr char const* kUrl = "http://www.boomlings.com/database/getGJLevels21.php";
        constexpr char const* kKey = "level-names";
        constexpr auto kGap = std::chrono::seconds(1);
        constexpr size_t kMaxAnswerBytes = 256 * 1024;

        std::unordered_set<int> g_asked;
        std::unordered_set<int> g_missing;
        int g_revision = 0;
        bool g_sending = false;
        std::chrono::steady_clock::time_point g_lastDone; // epoch = no request yet

        std::unordered_map<int, std::string>& names() {
            static std::unordered_map<int, std::string> map;
            static bool loaded = false;
            if (loaded) return map;
            loaded = true;
            auto json = matjson::parse(Mod::get()->getSavedValue<std::string>(kKey, ""));
            if (json.isErr() || !json.unwrap().isObject()) return map;
            for (auto const& value : json.unwrap()) {
                auto key = value.getKey();
                if (!key || !value.isString()) continue;
                int id = std::atoi(key->c_str());
                auto name = text::sanitize(value.asString().unwrapOr(""), false);
                if (id > 0 && !name.empty()) map[id] = std::move(name);
            }
            return map;
        }
    }

    std::string remembered(int levelID) {
        auto& map = names();
        if (auto it = map.find(levelID); it != map.end()) return it->second;
        if (auto old = cache::load("lvl-name-" + std::to_string(levelID))) return text::sanitize(*old, false);
        return "";
    }

    void remember(std::vector<std::pair<int, std::string>> const& list) {
        auto& map = names();
        bool changed = false;
        for (auto const& [id, name] : list) {
            if (id <= 0 || name.empty()) continue;
            auto& slot = map[id];
            if (slot == name) continue;
            slot = name;
            changed = true;
        }
        if (!changed) return;
        auto json = matjson::Value::object();
        for (auto const& [id, name] : map) json[std::to_string(id)] = name;
        Mod::get()->setSavedValue<std::string>(kKey, json.dump(0));
        g_revision++;
    }

    bool asked(int levelID) { return g_asked.contains(levelID); }
    bool missing(int levelID) { return g_missing.contains(levelID); }
    int revision() { return g_revision; }

    bool ready() {
        return !g_sending && std::chrono::steady_clock::now() - g_lastDone >= kGap;
    }

    bool fetch(std::vector<int> const& levelIDs, std::function<void(Outcome)> done) {
        if (!ready()) return false;
        std::vector<int> ids;
        std::unordered_set<int> seen;
        for (int id : levelIDs) {
            if (ids.size() >= parse::kBatch) break;
            if (id <= 0 || g_asked.contains(id) || !seen.insert(id).second || !remembered(id).empty()) continue;
            ids.push_back(id);
        }
        if (ids.empty()) return false;

        // GD servers reject requests with a User-Agent; none is set (Http.cpp only sets it when asked to).
        http::Request req;
        req.url = kUrl;
        req.post = true;
        req.headers.emplace_back("Content-Type", "application/x-www-form-urlencoded");
        req.body = parse::body(ids);
        req.timeoutSecs = 15;
        req.maxBytes = kMaxAnswerBytes;

        g_sending = true;
        http::send(std::move(req), [ids, done = std::move(done)](web::WebResponse res) {
            g_sending = false;
            g_lastDone = std::chrono::steady_clock::now();
            std::optional<parse::Answer> answer;
            if (res.ok()) answer = parse::answer(res.string().unwrapOr(""));
            if (!answer) {
                if (done) done(Outcome::Failed); // the ids stay unasked
                return;
            }
            std::vector<std::pair<int, std::string>> found;
            for (int id : ids) {
                g_asked.insert(id);
                auto it = answer->names.find(id);
                if (it != answer->names.end() && !it->second.empty()) found.emplace_back(id, it->second);
                else g_missing.insert(id); // memory only: nothing permanent is stored for it
            }
            remember(found);
            g_revision++;
            if (done) done(Outcome::Answered);
        });
        return true;
    }

    void resolve(std::vector<int> const& levelIDs, std::function<void()> onChange) {
        if (levelIDs.empty()) return;
        std::vector<int> gone;
        for (int id : levelIDs) {
            if (g_missing.contains(id) && remembered(id).empty()) gone.push_back(id);
        }
        if (!gone.empty()) server::resolveLevels(gone, onChange); // GDDL, skips what is already known
        fetch(levelIDs, [levelIDs, onChange](Outcome outcome) {
            if (outcome != Outcome::Answered) return;
            std::vector<int> rest;
            for (int id : levelIDs) {
                if (g_missing.contains(id) && remembered(id).empty()) rest.push_back(id);
            }
            if (onChange) onChange();
            if (!rest.empty()) server::resolveLevels(rest, onChange);
        });
    }
}
