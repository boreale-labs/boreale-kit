// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "lantern_kit/backup_choice.hpp"

#include "util/json_util.hpp"
#include "util/klog.hpp"
#include "util/paths.hpp"

namespace lantern_kit
{
namespace
{
nlohmann::json read(bool* newer)
{
    std::string    text;
    nlohmann::json root;
    *newer = false;
    if (!paths::read_file(choice_file(), text)) return nlohmann::json::object();
    if (!json_util::parse(text, &root) || !root.is_object()) {
        klog::warn("backup", "backups.json is not a JSON object, read as empty");
        return nlohmann::json::object();
    }
    *newer = json_util::newer_schema(root, CHOICE_SCHEMA);
    if (!*newer) return root;
    klog::warn("backup", "backups.json is of a newer version, left alone");
    return nlohmann::json::object();
}
}   // namespace

std::string choice_file() { return paths::data_dir() + "/backups.json"; }

BackupChoice load_choice()
{
    bool         newer = false;
    const auto   root = read(&newer);
    BackupChoice c;
    c.server = json_util::string_at(root, "server");
    c.sent   = json_util::integer_or(root, "sent");
    c.print  = json_util::string_at(root, "print");
    klog::verbose("backup", "choice read: agreed {}, last sent {}", !c.server.empty(), c.sent);
    return c;
}

bool save_choice(const BackupChoice& choice, std::string* why)
{
    bool newer = false;
    auto root = read(&newer);
    if (newer) {
        *why = "backups.json is of a newer version";
        return false;
    }
    root["schema"] = CHOICE_SCHEMA;
    root["server"] = choice.server;
    root["sent"]   = choice.sent;
    root["print"]  = choice.print;
    if (!paths::ensure_dir(paths::data_dir())) {
        *why = "cannot create the data folder";
        return false;
    }
    if (!paths::atomic_write(choice_file(), root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n", why)) {
        klog::warn("backup", "backups.json not written: {}", *why);
        return false;
    }
    klog::debug("backup", "choice saved: agreed {}", !choice.server.empty());
    return true;
}

}   // namespace lantern_kit
