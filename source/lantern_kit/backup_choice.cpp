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
std::vector<std::string> strings_at(const nlohmann::json& root, const char* key)
{
    std::vector<std::string> out;
    const auto               found = root.find(key);
    if (found == root.end() || !found->is_array()) return out;
    for (const auto& one : *found)
        if (one.is_string()) out.push_back(one.get<std::string>());
    return out;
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
    c.print         = json_util::string_at(root, "print");
    c.answered      = json_util::string_at(root, "answered");
    c.tell          = root.value("tell", nlohmann::json()) == true;
    c.left_out      = strings_at(root, "left_out");
    c.boxed         = json_util::integer_or(root, "boxed");
    c.boxed_parts   = strings_at(root, "boxed_parts");
    c.boxed_version = json_util::string_at(root, "boxed_version");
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
    root["answered"]      = choice.answered;
    root["tell"]          = choice.tell;
    root["left_out"]      = choice.left_out;
    root["boxed"]         = choice.boxed;
    root["boxed_parts"]   = choice.boxed_parts;
    root["boxed_version"] = choice.boxed_version;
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
