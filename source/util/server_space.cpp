// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/server_space.hpp"

#include <algorithm>
#include <cstring>
#include <set>
#include <string_view>
#include <utility>

#include <zlib.h>

#include <aurore/cadran/util/safe_text.hpp>
#include <aurore/cadran/util/text.hpp>
#include <aurore/cadran/util/utf8.hpp>

#include "util/https_url.hpp"

namespace server_space
{

namespace
{
constexpr size_t NAME = 64, ADDRESS = 128, TEXT = 300, KEY = 40, MAX_ID = 128;
// A real JPEG has 1 to about 12 scans; each one is a pass over the whole
// picture, whatever its size in the file.
constexpr int    MAX_SCANS = 24;

std::string line(const std::string& text, size_t bytes)
{
    return text::trim_space(safe_text::clean(text::trim_space(text), bytes, false));
}

uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

// The pictures taken, and what is said of one that is not of these sizes.
struct Bounds
{
    size_t      bytes;
    uint32_t    min, max_w, max_h;
    bool        square;
    const char* too_big;
    const char* wrong_size;
    bool ok(uint32_t w, uint32_t h) const { return (!square || w == h) && w >= min && w <= max_w && h >= min && h <= max_h; }
};
constexpr Bounds LOGO{ LOGO_BYTES, LOGO_MIN, LOGO_MAX, LOGO_MAX, true, "over 256 KB", "not a square of 64 to 512 px" };
constexpr Bounds PICTURE{ rich_message::IMAGE_BYTES, rich_message::IMAGE_MIN, rich_message::IMAGE_MAX_WIDTH, rich_message::IMAGE_MAX_HEIGHT,
                          false, "over 512 KB", "not of 64x64 to 1280x720 px" };

// What the pixels unpack to, without keeping them: a few KB of deflate can
// hold hundreds of MB, which a decoder would allocate.
class Unpacked
{
  public:
    explicit Unpacked(size_t max) : limit(max) { ready = inflateInit(&s) == Z_OK; }
    ~Unpacked()
    {
        if (ready) inflateEnd(&s);
    }
    Unpacked(const Unpacked&) = delete;
    Unpacked& operator=(const Unpacked&) = delete;

    bool feed(std::span<const uint8_t> data)
    {
        if (!ready) return false;
        s.next_in  = const_cast<Bytef*>(data.data());
        s.avail_in = (uInt)data.size();
        while (s.avail_in > 0 && !ended) {
            uint8_t out[4096];
            s.next_out  = out;
            s.avail_out = sizeof(out);
            const int rc = inflate(&s, Z_NO_FLUSH);
            total += sizeof(out) - s.avail_out;
            if (total > limit) return false;
            if (rc == Z_STREAM_END) ended = true;
            else if (rc != Z_OK) return false;
        }
        return true;
    }
    bool done() const { return ended; }

  private:
    z_stream s{};
    size_t   limit, total = 0;
    bool     ready = false, ended = false;
};

const char* png_fault(std::span<const uint8_t> f, const Bounds& b)
{
    size_t   at = 8;
    bool     first = true;
    Unpacked pixels(((size_t)b.max_w * 8 + 4) * b.max_h);   // 16-bit RGBA, and a byte per line
    while (f.size() - at >= 12) {
        const uint32_t size = be32(&f[at]);
        const uint8_t* type = &f[at + 4];
        if (size > f.size() - at - 12) return "a cut PNG";
        const auto is = [type](const char* t) { return std::memcmp(type, t, 4) == 0; };
        if (first != is("IHDR")) return "a PNG without its header";
        if (first) {
            if (size != 13) return "a PNG without its header";
            if (!b.ok(be32(&f[at + 8]), be32(&f[at + 12]))) return b.wrong_size;
            first = false;
        } else if (is("acTL")) {
            return "animated";
        } else if (is("IDAT")) {
            if (!pixels.feed(f.subspan(at + 8, size))) return "pixels that do not unpack to its size";
        } else if (is("IEND")) {
            return pixels.done() ? nullptr : "a cut PNG";
        }
        at += 12 + (size_t)size;
    }
    return "a cut PNG";
}

const char* jpeg_fault(std::span<const uint8_t> f, const Bounds& b)
{
    size_t at = 2;
    bool   sized = false;
    int    scans = 0;
    while (at + 4 <= f.size()) {
        if (f[at] != 0xFF) return "a broken JPEG";
        const uint8_t marker = f[at + 1];
        if (marker == 0xFF) {   // filling
            at++;
            continue;
        }
        const size_t size = (size_t)f[at + 2] << 8 | f[at + 3];
        if (marker == 0xD8 || marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) return "a broken JPEG";
        if (marker == 0xD9) break;
        if (size < 2 || size > f.size() - at - 2) return "a cut JPEG";
        if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) {
            if (marker > 0xC2 || sized || size < 8) return "a kind of JPEG that is not read";
            if (!b.ok((uint32_t)f[at + 7] << 8 | f[at + 8], (uint32_t)f[at + 5] << 8 | f[at + 6])) return b.wrong_size;
            sized = true;
        }
        at += 2 + size;
        if (marker != 0xDA) continue;
        if (!sized) return "a broken JPEG";
        if (++scans > MAX_SCANS) return "too many scans";
        // The scan's data, up to the next marker that is one.
        while (at + 1 < f.size() && !(f[at] == 0xFF && f[at + 1] != 0x00 && f[at + 1] != 0xFF && (f[at + 1] & 0xF8) != 0xD0)) at++;
    }
    return scans ? nullptr : "a JPEG without a picture";
}

bool picture_ok(std::span<const uint8_t> f, const Bounds& b, std::string* why)
{
    static constexpr uint8_t PNG[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    const char* fault = "neither a PNG nor a JPEG";
    if (f.size() > b.bytes) fault = b.too_big;
    else if (f.size() >= sizeof(PNG) && std::memcmp(f.data(), PNG, sizeof(PNG)) == 0) fault = png_fault(f, b);
    else if (f.size() >= 3 && f[0] == 0xFF && f[1] == 0xD8 && f[2] == 0xFF) fault = jpeg_fault(f, b);
    if (fault && why) *why = fault;
    return !fault;
}
}   // namespace

void sanitize(Server* s)
{
    s->address  = line(s->address, ADDRESS);
    s->name     = line(s->name, NAME * 2);
    if (s->name.empty()) s->name = s->address;
    s->provider = line(s->provider, NAME);
    s->text     = line(s->text, TEXT);
    s->software = line(s->software, NAME);
    s->key      = line(s->key, KEY);
    if (s->key.empty()) s->key_checked = false;
    if (!https_url::is(s->website)) s->website.clear();
    if (!https_url::is(s->account_url)) s->account_url.clear();
    if (!s->logo.empty() && !logo_ok(s->logo)) s->logo.clear();
}

bool logo_ok(std::span<const uint8_t> file, std::string* why) { return picture_ok(file, LOGO, why); }
bool image_ok(std::span<const uint8_t> file, std::string* why) { return picture_ok(file, PICTURE, why); }

const char* name(Got got)
{
    switch (got) {
        case Got::OK:          return "ok";
        case Got::UNREACHABLE: return "unreachable";
        case Got::MAINTENANCE: return "in maintenance";
        case Got::SIGNED_OUT:  return "signed out";
        case Got::NOT_ALLOWED: return "not allowed";
        case Got::NOT_OFFERED: return "not offered";
        case Got::TERMS_HELD: return "waiting for agreement";
        case Got::TERMS_REFUSED: return "terms refused";
        case Got::SUSPENDED:     return "access suspended";
        case Got::FAILED:      break;
    }
    return "failed";
}

const char* name(Sent sent)
{
    switch (sent) {
        case Sent::OK:          return "ok";
        case Sent::TOO_LONG:    return "too long";
        case Sent::TOO_MANY:    return "too many";
        case Sent::UNREACHABLE: return "unreachable";
        case Sent::MAINTENANCE: return "in maintenance";
        case Sent::SIGNED_OUT:  return "signed out";
        case Sent::NOT_ALLOWED: return "not allowed";
        case Sent::NOT_OFFERED: return "not offered";
        case Sent::TERMS:       return "waiting for agreement";
        case Sent::SUSPENDED:   return "access suspended";
        case Sent::FAILED:      break;
    }
    return "failed";
}

void sanitize(Account* a)
{
    a->name     = line(a->name, NAME);
    a->max_age  = a->max_age > 0 && a->max_age < 100 ? a->max_age : 0;
    a->unread   = std::clamp(a->unread, 0, 9999);
    a->activity_days = std::clamp(a->activity_days, 0, 3650);
    if (a->devices) {
        std::stable_sort(a->devices->begin(), a->devices->end(), [](const Device& x, const Device& y) {
            return x.current != y.current ? x.current : x.used > y.used;
        });
        if (a->devices->size() > MAX_DEVICES) a->devices->resize(MAX_DEVICES);
        for (Device& d : *a->devices) {
            d.name = line(d.name, NAME);
            d.app  = line(d.app, 32);
        }
    }
    if (a->activity) {
        std::stable_sort(a->activity->begin(), a->activity->end(), [](const Activity& x, const Activity& y) { return x.when > y.when; });
        if (a->activity->size() > MAX_ACTIVITY) a->activity->resize(MAX_ACTIVITY);
        for (Activity& e : *a->activity) e.subject = line(e.subject, NAME * 2);
    }
    if (!a->missing.empty()) a->limited = true;
}

std::vector<std::string> right_keys(const std::vector<std::string>& missing)
{
    constexpr std::pair<std::string_view, const char*> KNOWN[] = {
        { "library", "library" }, { "saves", "saves" },       { "cheats", "cheats" },
        { "requests", "requests" }, { "account", "account" }, { "messages", "messages" },
        { "pickups", "pickups" }, { "sync.read", "sync" },    { "sync.write", "sync" },
        { "app_backups", "app_backups" },
    };
    std::vector<std::string> keys;
    for (const std::string& right : missing)
        for (const auto& [name, key] : KNOWN)
            if (right == name && std::ranges::find(keys, key) == keys.end()) keys.emplace_back(key);
    return keys;
}

void sanitize(Conversation* c)
{
    c->max_bytes = std::clamp<size_t>(c->max_bytes, 1, MAX_BODY);
    std::set<std::string> seen;
    std::vector<Message>  kept;
    for (Message& m : c->messages) {
        m.body = outgoing(m.body);
        if (m.id.empty() || m.id.size() > MAX_ID || m.body.empty() || !seen.insert(m.id).second) continue;
        m.author = line(m.author, NAME);
        m.device = line(m.device, NAME);
        m.about  = line(m.about, NAME * 2);
        if (m.mine) {
            m.everyone = m.important = m.unread = false;
            m.parts = {};
        }
        // Said either way by the app, and the same thing from here on.
        if (m.important && m.parts.level == rich_message::Level::INFO) m.parts.level = rich_message::Level::IMPORTANT;
        rich_message::sanitize(&m.parts, m.body);
        m.important = m.parts.level == rich_message::Level::IMPORTANT;
        kept.push_back(std::move(m));
    }
    std::stable_sort(kept.begin(), kept.end(), [](const Message& x, const Message& y) { return x.when < y.when; });
    if (kept.size() > MAX_MESSAGES) {   // the newest are what matters
        kept.erase(kept.begin(), kept.end() - (std::ptrdiff_t)MAX_MESSAGES);
        c->more = false;
    }
    c->messages = std::move(kept);
}

void prepend(Conversation* now, Conversation older)
{
    // The ones already there win over their doubles.
    now->messages.insert(now->messages.end(), std::make_move_iterator(older.messages.begin()),
                         std::make_move_iterator(older.messages.end()));
    now->more = older.more;
    sanitize(now);
}

void renew(Conversation* now, Conversation fresh)
{
    std::set<std::string> ids;
    for (const Message& m : fresh.messages) ids.insert(m.id);
    const auto met = std::ranges::find_if(now->messages, [&ids](const Message& m) { return ids.contains(m.id); });
    // `fresh` is all there is, or a hole would be left between the two.
    if (!fresh.more || met == now->messages.end()) {
        *now = std::move(fresh);
        return;
    }
    fresh.messages.insert(fresh.messages.begin(), std::make_move_iterator(now->messages.begin()), std::make_move_iterator(met));
    fresh.more = now->more;
    *now       = std::move(fresh);
    sanitize(now);
}

void add(Conversation* now, Message message)
{
    std::erase_if(now->messages, [&message](const Message& m) { return m.id == message.id; });
    now->messages.push_back(std::move(message));
    sanitize(now);
}

int unread(const Conversation& c)
{
    return (int)std::count_if(c.messages.begin(), c.messages.end(), [](const Message& m) { return m.unread; });
}

std::string outgoing(const std::string& typed)
{
    const std::string clean = text::trim_space(safe_text::clean(typed, MAX_BODY, true));
    // One empty line at most between two paragraphs.
    std::string out;
    int         feeds = 0;
    for (char c : clean) {
        feeds = c == '\n' ? feeds + 1 : 0;
        if (feeds <= 2) out += c;
    }
    return out;
}

std::string preview(const std::string& body, int lines, size_t bytes, bool* cut)
{
    size_t end = 0;
    for (int n = 0; end < body.size() && (body[end] != '\n' || ++n < lines); end++) {}
    if (end > bytes) end = utf8::boundary_before(body, bytes);
    *cut = end < body.size();
    return *cut ? text::trim_space_end(body.substr(0, end)) + "…" : body;
}

When when(int64_t posix, int64_t now, int64_t today, int64_t yesterday)
{
    if (posix <= 0) return {};
    const int64_t ago = now - posix;
    if (ago < -300) return { When::Kind::DATE, 0 };   // a clock that is wrong: said as it is
    if (ago < 60) return { When::Kind::NOW, 0 };
    if (ago < 3600) return { When::Kind::MINUTES, (int)(ago / 60) };
    if (posix >= today) return { When::Kind::HOURS, (int)(ago / 3600) };
    if (posix >= yesterday) return { When::Kind::YESTERDAY, 0 };
    return { When::Kind::DATE, 0 };
}

std::string initial(const std::string& name)
{
    const std::string clean = line(name, 128);
    if (clean.empty()) return "?";
    uint32_t     cp = 0;
    const size_t n = utf8::decode(clean, 0, &cp);
    return text::capitalise_ascii(clean.substr(0, n));
}

}   // namespace server_space
