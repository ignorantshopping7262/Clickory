#pragma once
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <array>
#include <string>
#include <string_view>

namespace updates {
using Version = std::array<int, 3>;
constexpr Version current{1, 4, 0};
constexpr wchar_t repo[] = L"/ignorantshopping7262/Clickory/releases/";
constexpr wchar_t github[] = L"github.com";
constexpr wchar_t storage[] = L"release-assets.githubusercontent.com";

inline bool parseVersion(std::wstring_view tag, Version& v) {
    if (tag.empty() || tag.front() != L'v')
        return false;
    size_t i = 1;
    for (int n = 0; n < 3; ++n) {
        if (n && (i == tag.size() || tag[i++] != L'.'))
            return false;
        size_t first = i;
        v[n] = 0;
        while (i < tag.size() && tag[i] >= L'0' && tag[i] <= L'9') {
            if (i - first >= 5)
                return false;
            v[n] = v[n] * 10 + tag[i++] - L'0';
        }
        if (i == first || (i - first > 1 && tag[first] == L'0'))
            return false;
    }
    return i == tag.size();
}
inline bool verify(const std::string& bytes, const std::string& sums) {
    if (bytes.empty() || bytes.size() >= 2 * 1024 * 1024)
        return false;
    BCRYPT_ALG_HANDLE alg{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        return false;
    unsigned char hash[32]{};
    auto result =
        BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),
                   static_cast<ULONG>(bytes.size()), hash, sizeof(hash));
    BCryptCloseAlgorithmProvider(alg, 0);
    if (result < 0)
        return false;
    std::string expected;
    for (auto byte : hash) {
        constexpr char hex[] = "0123456789abcdef";
        expected += hex[byte >> 4];
        expected += hex[byte & 15];
    }
    expected += "  Clickory.exe";
    return sums == expected + "\n" || sums == expected + "\r\n";
}
struct Internet {
    HINTERNET value;
    explicit Internet(HINTERNET h) : value(h) {}
    Internet(const Internet&) = delete;
    Internet& operator=(const Internet&) = delete;
    ~Internet() {
        if (value)
            WinHttpCloseHandle(value);
    }
};
// Redirects are inspected, never followed by WinHTTP. Only the exact release
// tag and one signed GitHub asset URL may cross a request boundary.
inline bool get(HINTERNET session, const wchar_t* host, const std::wstring& path, size_t limit,
                std::string& data, std::wstring* redirect = nullptr) {
    Internet server(WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!server.value)
        return false;
    Internet request(WinHttpOpenRequest(server.value, L"GET", path.c_str(), nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                        WINHTTP_FLAG_SECURE));
    auto h = request.value;
    DWORD disable =
        WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!h || !WinHttpSetOption(h, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
        !WinHttpSendRequest(h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(h, nullptr))
        return false;
    DWORD status{}, n = sizeof(status);
    if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                             &status, &n, nullptr))
        return false;
    if (redirect && (status == 302 || status == 301 || status == 307)) {
        wchar_t location[4096]{};
        n = sizeof(location);
        if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_LOCATION, nullptr, location, &n, nullptr))
            return false;
        *redirect = location;
        return true;
    }
    if (status != 200 || !limit)
        return false;
    char buffer[16384];
    DWORD read{};
    while (WinHttpReadData(h, buffer, sizeof(buffer), &read)) {
        if (!read)
            return !data.empty();
        if (data.size() + read > limit)
            return false;
        data.append(buffer, read);
    }
    return false;
}
inline bool asset(HINTERNET session, const std::wstring& path, size_t limit, std::string& data) {
    std::wstring target;
    if (!get(session, github, path, limit, data, &target))
        return false;
    if (target.empty())
        return !data.empty();
    std::wstring origin = std::wstring(L"https://") + storage;
    if (target.rfind(origin + L"/", 0) != 0)
        return false;
    return get(session, storage, target.substr(origin.size()), limit, data);
}
inline std::wstring check() {
    const wchar_t* failed = L"GitHub check failed. No update verified.";
    Internet session(WinHttpOpen(L"Clickory", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0));
    if (!session.value || !WinHttpSetTimeouts(session.value, 4000, 4000, 5000, 6000))
        return failed;
    std::wstring location, root = repo;
    std::string sums, exe;
    auto prefix = L"https://github.com" + root + L"tag/";
    if (!get(session.value, github, root + L"latest", 0, sums, &location) ||
        location.rfind(prefix, 0) != 0)
        return failed;
    auto tag = location.substr(prefix.size());
    Version remote{};
    if (!parseVersion(tag, remote))
        return failed;
    auto folder = root + L"download/" + tag + L"/";
    if (!asset(session.value, folder + L"SHA256SUMS.txt", 128, sums) ||
        !asset(session.value, folder + L"Clickory.exe", 2097151, exe))
        return failed;
    if (!verify(exe, sums))
        return L"Checksum mismatch. Do not install this release.";
    return (remote > current ? L"Update available: " : L"No newer version. GitHub: ") + tag +
           L" (SHA-256 verified).";
}
} // namespace updates
