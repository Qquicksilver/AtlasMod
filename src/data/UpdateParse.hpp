#pragma once

#include "Text.hpp"
#include "Version.hpp"

#include <matjson.hpp>

#include <optional>
#include <string>
#include <utility>

// Pure parsing of GitHub's "latest release" answer (matjson + std only). Only tag_name, body, draft and prerelease are
// read; no address from the response is ever used.
namespace atlas::update::parse {
    struct Release {
        version::Version version;
        std::string notes; // cleaned, printable ASCII + '\n'
    };

    inline std::optional<Release> release(matjson::Value const& root) {
        if (!root.isObject()) return std::nullopt;
        if (root["draft"].asBool().unwrapOr(false) || root["prerelease"].asBool().unwrapOr(false)) return std::nullopt;
        auto const& tag = root["tag_name"];
        if (!tag.isString()) return std::nullopt;
        auto parsed = version::parse(tag.asString().unwrapOr(""));
        if (!parsed) return std::nullopt;
        auto const& body = root["body"];
        std::string notes;
        if (body.isString()) notes = version::cleanNotes(text::sanitize(body.asString().unwrapOr("")));
        return Release{*parsed, std::move(notes)};
    }
}
