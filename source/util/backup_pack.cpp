// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/backup_pack.hpp"

#include <aurore/extern/nlohmann/json.hpp>
#include <cstdint>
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

// One entry's bytes, stored or deflated (another tool packed it again).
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

// Every file of the zip archive; false when any part of it is not sound.
Status unzip(const std::string& bytes, std::map<std::string, std::string>* out)
{
    const Bytes z{ bytes };
    if (!z.has(0, 4) || z.u32(0) != 0x04034B50) return Status::NotABackup;
    // The end record: 22 bytes, then a comment another tool may have added.
    size_t end = std::string::npos;
    for (size_t back = 22; back <= bytes.size() && back <= 22 + 0xFFFF; back++)
        if (z.u32(bytes.size() - back) == 0x06054B50) {
            end = bytes.size() - back;
            break;
        }
    if (end == std::string::npos) return Status::Damaged;   // begins as a zip, cut short
    const size_t count = z.u16(end + 10);
    size_t at = z.u32(end + 16), total = 0;
    if (count > MAX_FILES) return Status::TooBig;
    for (size_t n = 0; n < count; n++) {
        if (!z.has(at, 46) || z.u32(at) != 0x02014B50) return Status::Damaged;
        const uint32_t method = z.u16(at + 10), crc = z.u32(at + 16);
        const size_t packed = z.u32(at + 20), size = z.u32(at + 24), name_len = z.u16(at + 28);
        const size_t rest = (size_t)z.u16(at + 30) + z.u16(at + 32), local = z.u32(at + 42);
        if (!z.has(at + 46, name_len)) return Status::Damaged;
        const std::string name = bytes.substr(at + 46, name_len);
        at += 46 + name_len + rest;
        if (size > MAX_BYTES || (total += size) > MAX_BYTES) return Status::TooBig;
        if (!z.has(local, 30) || z.u32(local) != 0x04034B50) return Status::Damaged;
        const size_t data = local + 30 + z.u16(local + 26) + z.u16(local + 28);
        if (!z.has(data, packed)) return Status::Damaged;
        if (!name.empty() && name.back() == '/') continue;   // a folder, from another tool
        std::string text;
        if (!content(bytes.substr(data, packed), method, size, crc, &text)) return Status::Damaged;
        if (!out->emplace(name, std::move(text)).second) return Status::Damaged;   // twice the same name
    }
    return Status::Ok;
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
    return zip_write::stored(now, entries);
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
    nlohmann::json m;
    if (it == files.end() || !json_util::parse(it->second, &m) || !m.is_object() || json_util::string_at(m, "kind") != KIND)
        return Status::NotABackup;
    if (json_util::string_at(m, "app") != app) return Status::OtherApp;
    int64_t schema = 0;
    if (!json_util::integer_at(m, "schema", &schema) || schema < 1) return Status::NotABackup;
    if (json_util::newer_schema(m, SCHEMA)) {
        klog::info("backup", "full backup: schema {} is newer than {}, not read", schema, SCHEMA);
        return Status::Newer;
    }
    Pack p;
    p.app = app;
    p.version = json_util::string_at(m, "version");
    p.created = json_util::string_at(m, "created");
    if (const nlohmann::json* about = json_util::object_at(m, "about"))
        for (const auto& item : about->items())
            if (item.value().is_string()) p.about[item.key()] = item.value().get<std::string>();
    const nlohmann::json* list = json_util::array_at(m, "files");
    if (!list) return Status::Damaged;
    for (const nlohmann::json& f : *list) {
        if (!f.is_object()) return Status::Damaged;
        const std::string name = json_util::string_at(f, "name");
        const auto file = files.find(name);
        if (!safe_name(name) || file == files.end() || json_util::integer_or(f, "size", -1) != (int64_t)file->second.size() ||
            json_util::string_at(f, "sha256") != sha_of(file->second)) {
            klog::warn("backup", "full backup: {} is not what was written", name);
            return Status::Damaged;
        }
        p.files[name] = std::move(file->second);
        files.erase(file);
    }
    // What the manifest does not name (a file a computer added) is left out.
    *out = std::move(p);
    klog::debug("backup", "full backup of {} read: {} files", out->created, out->files.size());
    return Status::Ok;
}

}   // namespace backup_pack
