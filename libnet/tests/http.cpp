// Exercises the target shared library without invoking Neutrino system calls.
#include <neutrino/http.hpp>
#include <string.h>

int main() {
    http::Url url{};
    if (!http::parse_url("https://example.org:8443/a/b?x=1", url,
                         http::UrlParseMode::RequireScheme)) return 1;
    if (url.scheme != http::Scheme::Https || url.port != 8443 ||
        strcmp(url.host, "example.org") || strcmp(url.path, "/a/b") ||
        strcmp(url.query, "x=1")) return 2;
    char target[http::kMaxUrl];
    if (!http::build_redirect_url(url, "../c", target, sizeof target) ||
        strcmp(target, "https://example.org:8443/c")) return 3;
    if (http::parse_url("https://example.org:99999/", url,
                        http::UrlParseMode::RequireScheme)) return 4;
    http::Response response{};
    if (!http::parse_status_line("HTTP/1.1 404 Not Found", response) ||
        response.status_code != 404 || strcmp(response.reason, "Not Found")) return 5;
    unsigned char address[4];
    if (!http::parse_ipv4_literal("192.0.2.1", address) ||
        address[0] != 192 || address[3] != 1 ||
        http::parse_ipv4_literal("192.0.2.256", address)) return 6;
    return 0;
}
