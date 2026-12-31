// backup_choice — which server the person agreed to send this app's backups to
// and what was last sent there, in backups.json of the app's data folder.
// The yes is for one server, by its uid: another one is another question
// (SPEC.md § 9.5). schema 1: a newer file is read as no yes at all, so nothing
// is sent, and never written over; the keys this build does not know are kept.
// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace lantern_kit
{

constexpr int CHOICE_SCHEMA = 1;

struct BackupChoice
{
    std::string server{};     // its uid; "": none agreed
    int64_t     sent = 0;     // the last backup sent there (POSIX), 0: none
    std::string print{};      // what the app said that one held (AppBackupFlow's `print`)
    // Whether that server is told what the backups hold, and what it asked when they answered
    // (app_backup::name, "": never asked). Another server is another question.
    std::string answered{};
    bool        tell = false;
    // The parts the backups leave out, whatever the server.
    std::vector<std::string> left_out{};
    // What the backup left in the outbox holds, known by when it was made (0: none).
    int64_t                  boxed = 0;
    std::vector<std::string> boxed_parts{};
    std::string              boxed_version{};
};

std::string  choice_file();
BackupChoice load_choice();
bool         save_choice(const BackupChoice& choice, std::string* why);

}   // namespace lantern_kit
