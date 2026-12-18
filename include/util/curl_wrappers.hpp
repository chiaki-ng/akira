#ifndef AKIRA_CURL_WRAPPERS_HPP
#define AKIRA_CURL_WRAPPERS_HPP

#include <memory>

#include <curl/curl.h>

class CurlHandle {
public:
    CurlHandle()
        : handle(curl_easy_init())
    {
    }

    CURL* get() const noexcept { return handle.get(); }
    explicit operator bool() const noexcept { return handle != nullptr; }

private:
    struct Cleanup {
        void operator()(CURL* curl) const noexcept { curl_easy_cleanup(curl); }
    };

    std::unique_ptr<CURL, Cleanup> handle;
};

class CurlSlist {
public:
    void append(const char* text)
    {
        if (curl_slist* grown = curl_slist_append(list.get(), text))
        {
            static_cast<void>(list.release());
            list.reset(grown);
        }
    }

    curl_slist* get() const noexcept { return list.get(); }

private:
    struct Cleanup {
        void operator()(curl_slist* chain) const noexcept { curl_slist_free_all(chain); }
    };

    std::unique_ptr<curl_slist, Cleanup> list;
};

#endif // AKIRA_CURL_WRAPPERS_HPP
