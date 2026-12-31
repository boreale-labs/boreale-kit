#include "check.h"
#include "sim/sim_range.hpp"

#include <map>

namespace
{
struct Handler
{
    int                                status = 0;
    std::map<std::string, std::string> headers;
    std::string                        body;
    bool                               refuse = false;

    bool on_status(int s) { status = s; return !refuse; }
    bool on_header(std::string_view k, std::string_view v) { headers.emplace(k, v); return true; }
    bool on_body(std::span<const std::byte> b)
    {
        body.append(reinterpret_cast<const char*>(b.data()), b.size());
        return true;
    }
};
}   // namespace

int main()
{
    const std::string body = "0123456789";
    auto s = sim_range::of("bytes=2-5", body.size());
    CHECK(s && s->first == 2 && s->last == 5 && s->length() == 4);
    CHECK(s->content_range() == "bytes 2-5/10");
    s = sim_range::of("bytes=7-", body.size());
    CHECK(s && s->last == 9);
    s = sim_range::of("bytes=8-100", body.size());
    CHECK(s && s->last == 9 && s->length() == 2);
    for (const char* bad : { "", "bytes=", "bytes=-3", "bytes=10-12", "bytes=5-4", "bytes=a-4", "bytes=1-x", "bytes=1-2,4-5", "items=1-2", "bytes=3" })
        CHECK(!sim_range::of(bad, body.size()));
    CHECK(!sim_range::of("bytes=0-", 0));

    Handler h;
    sim_range::send(h, body, *sim_range::of("bytes=2-5", body.size()));
    CHECK(h.status == 206 && h.body == "2345");
    CHECK(h.headers["Content-Length"] == "4" && h.headers["Content-Range"] == "bytes 2-5/10");
    CHECK(!h.headers.contains("ETag"));
    Handler tagged;
    sim_range::send(tagged, body, *sim_range::of("bytes=0-0", body.size()), "\"demo\"");
    CHECK(tagged.headers["ETag"] == "\"demo\"" && tagged.body == "0");
    Handler refused;
    refused.refuse = true;
    sim_range::send(refused, body, *sim_range::of("bytes=0-1", body.size()));
    CHECK(refused.body.empty() && refused.headers.empty());
    return CHECK_DONE("sim_range: ok");
}
