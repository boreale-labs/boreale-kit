// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "util/table_export.hpp"

#include <ctime>
#include <sys/stat.h>

#include "util/klog.hpp"
#include "util/paths.hpp"
#include "util/table_export_parts.hpp"

namespace table_export
{

namespace detail
{
std::string cell(const std::vector<std::string>& row, size_t i)
{
    return i < row.size() ? row[i] : std::string();
}

bool is_integer(const std::string& s)
{
    size_t i = (!s.empty() && s[0] == '-') ? 1 : 0;
    if (i >= s.size() || s.size() - i > 18) return false;
    for (; i < s.size(); i++)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

std::tm local_now()
{
    std::time_t now = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &now);
#else
    localtime_r(&now, &tmv);
#endif
    return tmv;
}
}   // namespace detail

const char* extension(Format f)
{
    switch (f) {
        case Format::Csv:  return "csv";
        case Format::Json: return "json";
        case Format::Xlsx: return "xlsx";
        case Format::Pdf:  return "pdf";
    }
    return "txt";
}

std::string render(const Table& t, Format f)
{
    std::string out;
    switch (f) {
        case Format::Csv:  out = detail::render_csv(t); break;
        case Format::Json: out = detail::render_json(t); break;
        case Format::Xlsx: out = detail::render_xlsx(t); break;
        case Format::Pdf:  out = detail::render_pdf(t); break;
    }
    klog::debug("export", "table rendered as {}: {} rows, {} columns, {} bytes", extension(f), t.rows.size(), t.columns.size(),
                out.size());
    return out;
}

std::string save(const Table& t, Format f, const std::string& dir, const std::string& base, std::string* error)
{
    return save_text(render(t, f), extension(f), dir, base, error);
}

std::string save_text(const std::string& content, const char* ext, const std::string& dir, const std::string& base,
                      std::string* error)
{
    const std::tm now = detail::local_now();
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &now);
    for (unsigned i = 0; i < 100; ++i) {
        std::string path = dir + "/" + base + "_" + stamp;
        if (i > 0) path += "_" + std::to_string(i);
        path += std::string(".") + ext;
        struct stat st;
        if (stat(path.c_str(), &st) == 0) {   // taken (not read: an export can be large)
            klog::verbose("export", "{} is taken, next name", path);
            continue;
        }
        const bool written = paths::atomic_write(path, content, error);
        if (written) klog::info("export", "{} written ({} bytes)", path, content.size());
        else klog::error("export", "{} not written: {}", path, error ? *error : std::string("unknown"));
        return written ? path : "";
    }
    klog::error("export", "no free file name for {}_{} in {} (100 tried)", base, stamp, dir);
    if (error) *error = "No free file name";
    return "";
}

}   // namespace table_export
