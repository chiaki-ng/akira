#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include <json-c/json.h>

namespace akira::json {

class Document {
public:
    static std::optional<Document> parse(const std::string& text) { return adopt(json_tokener_parse(text.c_str())); }
    static std::optional<Document> read(const std::filesystem::path& file)
    {
        return adopt(json_object_from_file(file.string().c_str()));
    }

    json_object* root() const noexcept { return held.get(); }

private:
    struct Release {
        void operator()(json_object* object) const noexcept { json_object_put(object); }
    };

    explicit Document(json_object* root)
        : held(root)
    {
    }

    static std::optional<Document> adopt(json_object* root)
    {
        if (!root)
            return std::nullopt;
        return Document(root);
    }

    std::unique_ptr<json_object, Release> held;
};

}
