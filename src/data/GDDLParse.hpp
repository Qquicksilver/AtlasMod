#pragma once

#include <matjson.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Pure JSON parsing of GDDL responses (API v4 and the older format) and the cache clean-up. No Geode, no network:
// it depends on matjson and std only, so it can be tested outside the game.
// Rule: a shape that is not recognised is a FAILURE, never "no tier" / "no tags" / "no results".
namespace atlas::gddl::parse {
    // (tagID, reactCount), most votes first.
    using TagList = std::vector<std::pair<int, int>>;

    struct Level {
        enum class Status {
            Unknown, // not a response we understand: do not cache anything
            NoTier,  // recognised, rating and default rating are both null
            Rated,
        };
        Status status = Status::Unknown;
        double rating = 0.0; // only set when Rated
    };

    struct Hit {
        int id = 0;        // GD level id
        std::string name;  // raw, not sanitized
        double rating = 0.0; // 0 = none
    };

    namespace detail {
        // A whole number in [min, 2147483647].
        inline std::optional<int> integer(matjson::Value const& v, int min) {
            if (!v.isNumber()) return std::nullopt;
            double d = v.asDouble().unwrapOr(-1.0);
            if (!(d >= min && d <= 2147483647.0) || d != std::floor(d)) return std::nullopt;
            return static_cast<int>(d);
        }

        // A tier rating: a number that rounds to at least 1 (and is not absurd).
        inline std::optional<double> rating(matjson::Value const& v) {
            if (!v.isNumber()) return std::nullopt;
            double d = v.asDouble().unwrapOr(0.0);
            if (!(d >= 0.5 && d <= 1000.0)) return std::nullopt;
            return d;
        }

        // The first of the two spellings the object has, or nullptr.
        inline char const* keyOf(matjson::Value const& obj, char const* now, char const* old) {
            if (obj.contains(now)) return now;
            if (obj.contains(old)) return old;
            return nullptr;
        }
    }

    // GET /api/levels/<gd level id>
    inline Level level(matjson::Value const& root) {
        Level out;
        if (!root.isObject()) return out;
        char const* ratingKey = detail::keyOf(root, "rating", "Rating");
        char const* defaultKey = detail::keyOf(root, "defaultRating", "DefaultRating");

        // The community rating wins; the staff-set default is the fallback when it is null / missing.
        char const* used = nullptr;
        if (ratingKey && !root[ratingKey].isNull()) used = ratingKey;
        else if (defaultKey && !root[defaultKey].isNull()) used = defaultKey;

        if (used) {
            if (auto r = detail::rating(root[used])) {
                out.status = Level::Status::Rated;
                out.rating = *r;
            }
        } else if (ratingKey && defaultKey) {
            out.status = Level::Status::NoTier;
        }
        return out;
    }

    // GET /api/levels/<gd level id>/tags. nullopt = not recognised; an empty list = the level has no tags.
    inline std::optional<TagList> tags(matjson::Value const& root) {
        if (!root.isArray()) return std::nullopt;
        TagList list;
        std::size_t elements = 0;
        for (auto const& tag : root) {
            elements++;
            if (!tag.isObject()) continue;
            char const* idKey = detail::keyOf(tag, "tagId", "TagID");
            char const* countKey = detail::keyOf(tag, "reactCount", "ReactCount");
            if (!idKey || !countKey) continue;
            auto id = detail::integer(tag[idKey], 1);
            auto count = detail::integer(tag[countKey], 0);
            if (id && count) list.emplace_back(*id, *count);
        }
        if (elements > 0 && list.empty()) return std::nullopt;
        std::stable_sort(list.begin(), list.end(), [](auto const& a, auto const& b) {
            return a.second > b.second;
        });
        return list;
    }

    // GET /api/levels?...  nullopt = not recognised. One hit per GD level id (the "solo" entry wins), in the server's
    // order. Official levels (id <= 3, they cannot be opened) are recognised but left out.
    inline std::optional<std::vector<Hit>> search(matjson::Value const& root) {
        if (!root.isObject() || !root.contains("data")) return std::nullopt;
        auto const& data = root["data"];
        if (!data.isArray()) return std::nullopt;

        std::vector<Hit> hits;
        std::vector<bool> solo; // parallel to hits
        std::unordered_map<int, std::size_t> seen;
        std::size_t elements = 0, recognised = 0;
        for (auto const& entry : data) {
            elements++;
            if (!entry.isObject()) continue;
            // v4: "levelId" is the GD id and "id" is a uuid string. Before: "id" was the GD id.
            auto id = detail::integer(entry[entry.contains("levelId") ? "levelId" : "id"], 1);
            if (!id) continue;
            recognised++;
            if (*id <= 3) continue;

            Hit hit;
            hit.id = *id;
            if (auto r = detail::rating(entry["rating"])) hit.rating = *r;
            for (auto const* key : {"name", "Name"}) {
                if (entry[key].isString()) { hit.name = entry[key].asString().unwrapOr(""); break; }
            }
            if (hit.name.empty()) {
                for (auto const* meta : {"meta", "Meta"}) {
                    auto const& m = entry[meta];
                    if (!m.isObject()) continue;
                    for (auto const* key : {"Name", "name"}) {
                        if (m[key].isString()) { hit.name = m[key].asString().unwrapOr(""); break; }
                    }
                    if (!hit.name.empty()) break;
                }
            }

            auto const& mode = entry["mode"];
            bool isSolo = !mode.isString() || mode.asString().unwrapOr("") == "solo";
            auto [it, added] = seen.emplace(hit.id, hits.size());
            if (added) {
                hits.push_back(std::move(hit));
                solo.push_back(isSolo);
            } else if (isSolo && !solo[it->second]) {
                hits[it->second] = std::move(hit);
                solo[it->second] = true;
            }
        }
        if (elements > 0 && recognised == 0) return std::nullopt;
        return hits;
    }

    // ---- clean-up of caches written before v1.0.1 ----------------------------------

    // "gddl-tiers" ({"<id>": tier}) without the "no tier" entries.
    inline matjson::Value keepRatedTiers(matjson::Value const& stored) {
        auto out = matjson::Value::object();
        if (!stored.isObject()) return out;
        for (auto const& value : stored) {
            auto key = value.getKey();
            if (key && value.isNumber() && value.asInt().unwrapOr(0) > 0) out.set(*key, value);
        }
        return out;
    }

    // "gddl-tags" ({"<id>": [[tagID, count], ...]}) without the empty lists.
    inline matjson::Value keepTagged(matjson::Value const& stored) {
        auto out = matjson::Value::object();
        if (!stored.isObject()) return out;
        for (auto const& value : stored) {
            auto key = value.getKey();
            if (key && value.isArray() && value.size() > 0) out.set(*key, value);
        }
        return out;
    }
}
