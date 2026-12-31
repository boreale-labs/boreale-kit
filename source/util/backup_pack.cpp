// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/backup_pack.hpp"

#include <algorithm>
#include <aurore/extern/nlohmann/json.hpp>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>
#include <zlib.h>

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/sha256.hpp"
#include "util/zip_write.hpp"

namespace backup_pack
{

namespace
{
constexpr const char* MANIFEST = "manifest.json";
constexpr const char* KIND = "full-backup";

std::string sha_of(const std::string& data)
{
    Sha256 sha;
    sha.update(std::string_view(data));
    return sha.hex();
}

// Little-endian numbers of the archive, never past its end.
struct Bytes
{
    const std::string& b;
    bool has(size_t at, size_t n) const { return at <= b.size() && b.size() - at >= n; }
    uint32_t u16(size_t at) const { return (uint8_t)b[at] | (uint32_t)(uint8_t)b[at + 1] << 8; }
    uint32_t u32(size_t at) const { return u16(at) | u16(at + 2) << 16; }
};

// One entry's bytes, stored or deflated.
bool content(const std::string& packed, uint32_t method, size_t size, uint32_t crc, std::string* out)
{
    if (method == 0) {
        if (packed.size() != size) return false;
        *out = packed;
    } else if (method == 8) {
        out->assign(size, '\0');
        char spare = 0;   // zlib wants somewhere to write, even for an empty entry
        z_stream s{};
        if (inflateInit2(&s, -MAX_WBITS) != Z_OK) return false;
        s.next_in   = (Bytef*)packed.data();
        s.avail_in  = (uInt)packed.size();
        s.next_out  = size ? (Bytef*)out->data() : (Bytef*)&spare;
        s.avail_out = (uInt)size;
        const int rc = inflate(&s, Z_FINISH);
        const bool whole = rc == Z_STREAM_END && s.total_out == size;
        inflateEnd(&s);
        if (!whole) return false;
    } else return false;
    return (uint32_t)crc32(0L, (const Bytef*)out->data(), (uInt)out->size()) == crc;
}

// One record of the zip's directory.
struct Record
{
    std::string name;
    uint32_t    method = 0, crc = 0, packed = 0, size = 0, local = 0;
};

// The end record of an archive whose last bytes are `tail`: 22 bytes, then a
// comment another tool may have added. Its place in `tail`, npos for none.
size_t end_of(const std::string& tail)
{
    const Bytes z{ tail };
    for (size_t back = 22; back <= tail.size() && back <= 22 + 0xFFFF; back++)
        if (z.u32(tail.size() - back) == 0x06054B50) return tail.size() - back;
    return std::string::npos;
}

// The `count` records of a directory that begins at `at` in `bytes`.
Status directory(const std::string& bytes, size_t at, size_t count, std::vector<Record>* out)
{
    const Bytes z{ bytes };
    size_t total = 0;
    if (count > MAX_FILES) return Status::TooBig;
    for (size_t n = 0; n < count; n++) {
        if (!z.has(at, 46) || z.u32(at) != 0x02014B50) return Status::Damaged;
        Record r;
        r.method = z.u16(at + 10), r.crc = z.u32(at + 16);
        r.packed = z.u32(at + 20), r.size = z.u32(at + 24), r.local = z.u32(at + 42);
        const size_t name_len = z.u16(at + 28), rest = (size_t)z.u16(at + 30) + z.u16(at + 32);
        if (!z.has(at + 46, name_len)) return Status::Damaged;
        r.name = bytes.substr(at + 46, name_len);
        at += 46 + name_len + rest;
        if (r.size > MAX_BYTES || (total += r.size) > MAX_BYTES) return Status::TooBig;
        out->push_back(std::move(r));
    }
    return Status::Ok;
}

// The content of the record at `local` in `bytes`.
bool record(const std::string& bytes, size_t local, uint32_t method, size_t packed, size_t size, uint32_t crc, std::string* out)
{
    const Bytes z{ bytes };
    if (!z.has(local, 30) || z.u32(local) != 0x04034B50) return false;
    const size_t data = local + 30 + z.u16(local + 26) + z.u16(local + 28);
    return z.has(data, packed) && content(bytes.substr(data, packed), method, size, crc, out);
}

// Every file of the zip archive; false when any part of it is not sound.
Status unzip(const std::string& bytes, std::map<std::string, std::string>* out)
{
    const Bytes z{ bytes };
    if (!z.has(0, 4) || z.u32(0) != 0x04034B50) return Status::NotABackup;
    const size_t end = end_of(bytes);
    if (end == std::string::npos) return Status::Damaged;   // begins as a zip, cut short
    std::vector<Record> records;
    const Status listed = directory(bytes, z.u32(end + 16), z.u16(end + 10), &records);
    if (listed != Status::Ok) return listed;
    for (const Record& r : records) {
        if (!r.name.empty() && r.name.back() == '/') continue;   // a folder, from another tool
        std::string text;
        if (!record(bytes, r.local, r.method, r.packed, r.size, r.crc, &text)) return Status::Damaged;
        if (!out->emplace(r.name, std::move(text)).second) return Status::Damaged;   // twice the same name
    }
    return Status::Ok;
}

// A file as the manifest names it.
struct Named
{
    std::string name, sha256;
    int64_t     size = -1;
};

// `app`: whose it must be, "" for anyone's.
Status manifest(const std::string& text, const std::string& app, Pack* head, std::vector<Named>* files)
{
    nlohmann::json m;
    if (!json_util::parse(text, &m) || !m.is_object() || json_util::string_at(m, "kind") != KIND) return Status::NotABackup;
    const std::string whose = json_util::string_at(m, "app");
    if (!app.empty() && whose != app) return Status::OtherApp;
    int64_t schema = 0;
    if (!json_util::integer_at(m, "schema", &schema) || schema < 1) return Status::NotABackup;
    if (json_util::newer_schema(m, SCHEMA)) {
        klog::info("backup", "full backup: schema {} is newer than {}, not read", schema, SCHEMA);
        return Status::Newer;
    }
    head->app = whose;
    head->version = json_util::string_at(m, "version");
    head->created = json_util::string_at(m, "created");
    if (const nlohmann::json* about = json_util::object_at(m, "about"))
        for (const auto& item : about->items())
            if (item.value().is_string()) head->about[item.key()] = item.value().get<std::string>();
    const nlohmann::json* list = json_util::array_at(m, "files");
    if (!list) return Status::Damaged;
    std::set<std::string> seen;
    for (const nlohmann::json& f : *list) {
        if (!f.is_object()) return Status::Damaged;
        Named n{ json_util::string_at(f, "name"), json_util::string_at(f, "sha256"), json_util::integer_or(f, "size", -1) };
        if (!safe_name(n.name) || n.size < 0 || !seen.insert(n.name).second) return Status::Damaged;
        files->push_back(std::move(n));
    }
    return Status::Ok;
}

bool as_named(const std::string& data, uint64_t size, const std::string& sha256)
{
    return data.size() == size && sha_of(data) == sha256;
}
}   // namespace

bool safe_name(const std::string& name)
{
    if (name.empty() || name.size() > 200 || name == MANIFEST) return false;
    size_t from = 0;
    while (true) {
        const size_t slash = name.find('/', from);
        const std::string part = name.substr(from, slash == std::string::npos ? slash : slash - from);
        if (part.empty() || part == "." || part == "..") return false;
        for (const char c : part)
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                  c == '.' || c == ' '))
                return false;
        if (slash == std::string::npos) return true;
        from = slash + 1;
    }
}

std::string write(const std::tm& now, const Pack& pack)
{
    nlohmann::json files = nlohmann::json::array();
    size_t total = 0;
    for (const auto& [name, data] : pack.files) {
        if (!safe_name(name)) {
            klog::error("backup", "full backup: {} cannot be an entry's name", name);
            return "";
        }
        total += data.size() + 2 * name.size() + 200;   // its records and its line of the manifest
        files.push_back({ { "name", name }, { "size", data.size() }, { "sha256", sha_of(data) } });
    }
    if (pack.files.size() >= MAX_FILES || total > MAX_BYTES) {
        klog::error("backup", "full backup: too much to keep ({} files, {} bytes)", pack.files.size(), total);
        return "";
    }
    const nlohmann::json manifest = { { "schema", SCHEMA },         { "kind", KIND },
                                      { "app", pack.app },          { "version", pack.version },
                                      { "created", pack.created },  { "about", pack.about },
                                      { "files", files } };
    std::vector<std::pair<std::string, std::string>> entries;
    entries.emplace_back(MANIFEST, manifest.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n");
    for (const auto& file : pack.files) entries.push_back(file);
    return zip_write::json_deflated(now, entries);
}

Status read(const std::string& bytes, const std::string& app, Pack* out)
{
    if (bytes.size() > MAX_BYTES) return Status::TooBig;
    std::map<std::string, std::string> files;
    const Status zip = unzip(bytes, &files);
    if (zip != Status::Ok) {
        klog::warn("backup", "full backup: the archive cannot be read ({})", (int)zip);
        return zip;
    }
    const auto it = files.find(MANIFEST);
    if (it == files.end()) return Status::NotABackup;
    Pack p;
    std::vector<Named> named;
    const Status st = manifest(it->second, app, &p, &named);
    if (st != Status::Ok) return st;
    for (const Named& n : named) {
        const auto file = files.find(n.name);
        if (file == files.end() || !as_named(file->second, (uint64_t)n.size, n.sha256)) {
            klog::warn("backup", "full backup: {} is not what was written", n.name);
            return Status::Damaged;
        }
        p.files[n.name] = std::move(file->second);
        files.erase(file);
    }
    // What the manifest does not name (a file a computer added) is left out.
    *out = std::move(p);
    klog::debug("backup", "full backup of {} read: {} files", out->created, out->files.size());
    return Status::Ok;
}

Status open_index(uint64_t total, const Fetch& fetch, Index* out)
{
    if (total > MAX_BYTES) return Status::TooBig;
    if (total < 22) return Status::NotABackup;
    // Without a comment first: the last bytes alone.
    std::string tail;
    if (!fetch(total - 22, 22, &tail) || tail.size() != 22) return Status::Damaged;
    size_t end = end_of(tail);
    if (end == std::string::npos) {
        const size_t back = (size_t)std::min<uint64_t>(total, 22 + 0xFFFF);
        if (!fetch(total - back, back, &tail) || tail.size() != back) return Status::Damaged;
        if ((end = end_of(tail)) == std::string::npos) return Status::Damaged;
    }
    const Bytes z{ tail };
    const size_t count = z.u16(end + 10), length = z.u32(end + 12);
    const uint64_t at = z.u32(end + 16);
    if (at > total || length > total - at) return Status::Damaged;
    std::string dir;
    std::vector<Record> records;
    if (!fetch(at, length, &dir) || dir.size() != length) return Status::Damaged;
    if (const Status st = directory(dir, 0, count, &records); st != Status::Ok) return st;

    // Each record ends where the next one, or the directory, begins.
    std::map<uint64_t, const Record*> at_offset;
    for (const Record& r : records)
        if (r.local >= at || !at_offset.emplace(r.local, &r).second) return Status::Damaged;
    std::map<std::string, Listed> by_name;
    for (auto it = at_offset.begin(); it != at_offset.end(); ++it) {
        const Record& r = *it->second;
        const auto next = std::next(it);
        Listed l;
        l.name = r.name, l.size = r.size, l.packed = r.packed, l.method = r.method, l.crc = r.crc;
        l.from = r.local, l.to = next == at_offset.end() ? at : next->first;
        if (!by_name.emplace(r.name, std::move(l)).second) return Status::Damaged;
    }
    const auto first = by_name.find(MANIFEST);
    if (first == by_name.end()) return Status::NotABackup;
    const Listed& m = first->second;
    std::string bytes, text;
    if (!fetch(m.from, (size_t)(m.to - m.from), &bytes) || !record(bytes, 0, m.method, m.packed, m.size, m.crc, &text))
        return Status::Damaged;
    Index index;
    std::vector<Named> named;
    if (const Status st = manifest(text, "", &index.head, &named); st != Status::Ok) return st;
    for (const Named& n : named) {
        const auto file = by_name.find(n.name);
        if (file == by_name.end() || file->second.size != (uint64_t)n.size) return Status::Damaged;
        file->second.sha256 = n.sha256;
        index.files.push_back(file->second);
    }
    *out = std::move(index);
    return Status::Ok;
}

Status read_files(const Index& index, const Fetch& fetch, const std::set<std::string>& names, Pack* out)
{
    std::vector<const Listed*> wanted;
    for (const Listed& l : index.files)
        if (names.count(l.name)) wanted.push_back(&l);
    std::sort(wanted.begin(), wanted.end(), [](const Listed* a, const Listed* b) { return a->from < b->from; });
    Pack p = index.head;
    for (size_t i = 0; i < wanted.size();) {
        size_t last = i;
        while (last + 1 < wanted.size() && wanted[last + 1]->from == wanted[last]->to) last++;
        const uint64_t from = wanted[i]->from, size = wanted[last]->to - from;
        std::string bytes;
        if (!fetch(from, (size_t)size, &bytes) || bytes.size() != size) return Status::Damaged;
        for (; i <= last; i++) {
            const Listed& l = *wanted[i];
            std::string text;
            if (!record(bytes, (size_t)(l.from - from), l.method, l.packed, (size_t)l.size, l.crc, &text) ||
                !as_named(text, l.size, l.sha256)) {
                klog::warn("backup", "full backup: {} is not what was written", l.name);
                return Status::Damaged;
            }
            p.files[l.name] = std::move(text);
        }
    }
    *out = std::move(p);
    klog::debug("backup", "full backup of {} read in part: {} of {} files", out->created, out->files.size(), index.files.size());
    return Status::Ok;
}

}   // namespace backup_pack
