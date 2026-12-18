#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <json-c/json.h>

namespace akira::json {

class Document {
public:
    static std::optional<Document> parse(std::string_view text)
    {
        const std::unique_ptr<json_tokener, Tokener> tokener(json_tokener_new());
        if (!tokener || !std::in_range<int>(text.size()))
            return std::nullopt;
        Document parsed(json_tokener_parse_ex(tokener.get(), text.data(), static_cast<int>(text.size())));
        if (!parsed.held || json_tokener_get_error(tokener.get()) != json_tokener_success)
            return std::nullopt;
        return parsed;
    }
    static std::optional<Document> read(const std::filesystem::path& file)
    {
        return adopt(json_object_from_file(file.string().c_str()));
    }

    json_object* root() const noexcept { return held.get(); }

private:
    struct Release {
        void operator()(json_object* object) const noexcept { json_object_put(object); }
    };
    struct Tokener {
        void operator()(json_tokener* tokener) const noexcept { json_tokener_free(tokener); }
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
