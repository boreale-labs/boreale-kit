# boreale-kit's host tests: `make test` builds and runs every suite in
# parallel with the sanitizers, as CI does (gcc and clang). The library itself
# is built by each app from source/ (its own toolchain, flags and list of
# files); `make check` also runs the layer rules (tools/check_sources.py), the
# string catalogs and the tests of the tools the apps share (tools/README.md).
#
# A suite is three variables: <name>_SRC (its sources, the test last),
# <name>_FLAGS (the standard, defines, include paths; a C++ suite without one
# gets TEST_CXXFLAGS) and an optional <name>_LIBS; the test source's suffix
# picks the compiler. An optional <name>_CSRC (C files, with <name>_CFLAGS) is
# built by $(CC) and linked into a C++ suite; one that links util/date.cpp
# gets CALENDAR_C when it names none. Each suite's output is in
# build/host-tests/<name>.log, and <name>.ok marks a passed one.

BUILD   := build
CC      ?= gcc
CXX     ?= g++
TESTOUT := $(BUILD)/host-tests
JOBS    ?= $(shell nproc 2>/dev/null || echo 4)
SAN     ?= -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined
COV     ?=
# -Itests: check.h, the CHECK() every suite uses; -Itests/stub: the app_id.h
# of the app the tests stand in for. _GLIBCXX_ASSERTIONS: libstdc++ checks
# what the sanitizers cannot see.
CWARN   := -Wall -Wextra -Wshadow -Werror -D_GLIBCXX_ASSERTIONS $(SAN) $(COV) -Itests -Itests/stub
JSON_HPP := library/aurore/library/include/aurore/extern/nlohmann/json.hpp

.PHONY: clean test check FORCE

# Aurore's headers (nlohmann/json) as system headers: their warnings are not
# the kit's.
# SWITCH: Aurore defines it on the console, so no name of the kit can be it.
TEST_CXXFLAGS   := -std=c++23 -DSWITCH -Isource -Ilibrary/boreale-link/source -isystem library/aurore/library/include
CALENDAR_C      := source/core/calendar.c
CALENDAR_CFLAGS := -std=gnu11 -Isource/core

paths_SRC      := source/util/paths.cpp tests/paths/test.cpp
migrations_SRC := source/util/paths.cpp source/util/date.cpp source/util/update.cpp source/util/migrations.cpp tests/migrations/test.cpp
app_rename_SRC := source/util/app_rename.cpp source/util/secret_box.cpp source/util/aes.cpp source/util/sha256.cpp source/util/paths.cpp source/sim/sim_device_key.cpp tests/app_rename/test.cpp
app_nro_SRC := source/util/app_nro.cpp source/util/paths.cpp source/util/date.cpp source/util/update.cpp tests/app_nro/test.cpp
critical_section_SRC := source/util/critical_section.cpp tests/critical_section/test.cpp
keep_awake_SRC := source/util/keep_awake.cpp tests/keep_awake/test.cpp
direct_link_SRC := source/util/direct_link.cpp source/util/direct_link_page.cpp source/util/keep_awake.cpp tests/direct_link/test.cpp
appearance_SRC := source/util/appearance.cpp tests/appearance/test.cpp
settings_lines_SRC := source/util/settings_lines.cpp tests/settings_lines/test.cpp
sim_range_SRC := tests/sim_range/test.cpp
server_list_SRC := source/util/server_list.cpp tests/server_list/test.cpp
synced_SRC := source/util/paths.cpp source/util/synced.cpp tests/synced/test.cpp
clear_link_SRC := source/util/clear_link.cpp tests/clear_link/test.cpp
clear_link_CSRC := library/boreale-link/source/bl_address.c
look_extra_SRC := source/util/look_extra.cpp tests/look_extra/test.cpp
look_palette_SRC := source/util/look_palette.cpp tests/look_palette/test.cpp
sign_in_SRC := library/aurore/library/lib/cadran/util/safe_text.cpp source/util/sign_in.cpp source/util/sharing.cpp tests/sign_in/test.cpp
server_space_SRC := library/aurore/library/lib/cadran/util/safe_text.cpp source/util/rich_message.cpp source/util/server_space.cpp tests/server_space/test.cpp
server_space_LIBS := -lz
rich_message_SRC := library/aurore/library/lib/cadran/util/safe_text.cpp source/util/rich_message.cpp tests/rich_message/test.cpp
message_settings_SRC := library/aurore/library/lib/cadran/util/safe_text.cpp source/util/paths.cpp source/util/rich_message.cpp source/util/message_settings.cpp tests/message_settings/test.cpp
sealed_box_SRC := source/util/aes.cpp source/util/sha256.cpp tests/sealed_box/test.cpp
sealed_box_CSRC := source/core/sealed_box.c
sealed_box_CFLAGS := -std=gnu11 -Isource/core
outbox_SRC := source/core/outbox.c tests/outbox/test.c
outbox_CSRC := library/boreale-link/source/bl_jread.c library/boreale-link/source/bl_json.c
outbox_FLAGS := -std=gnu11 -Isource -Isource/core -Ilibrary/boreale-link/source
outbox_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
write_guard_SRC := source/core/write_guard.c tests/write_guard/test.c
write_guard_FLAGS := -std=gnu11 -Isource/core
dev_builds_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/date.cpp source/util/update.cpp library/aurore/library/lib/cadran/util/safe_text.cpp source/util/dev_builds.cpp source/util/component.cpp source/util/zip_read.cpp source/util/github_auth.cpp source/util/secret_box.cpp source/util/aes.cpp source/sim/sim_device_key.cpp tests/dev_builds/test.cpp
dev_builds_LIBS := -lz
dev_builds_net_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/date.cpp source/util/update.cpp library/aurore/library/lib/cadran/util/safe_text.cpp source/util/dev_builds.cpp source/util/component.cpp source/util/zip_read.cpp source/util/github_auth.cpp source/util/secret_box.cpp source/util/aes.cpp source/sim/sim_device_key.cpp source/util/http_logic.cpp source/util/http_cache.cpp source/util/zip_write.cpp source/sim/sim_net.cpp source/sim/sim_env.cpp source/util/dev_builds_net.cpp source/util/worker_threads.cpp tests/dev_builds_net/test.cpp
dev_builds_net_LIBS := -lz -pthread
ntp_servers_SRC := source/util/ntp_servers.cpp tests/ntp_servers/test.cpp
partial_restore_SRC := source/util/partial_restore.cpp tests/partial_restore/test.cpp
klog_SRC := tests/klog/test.cpp
session_log_SRC := source/util/paths.cpp source/util/log_files.cpp source/util/session_log.cpp source/util/crash_report.cpp tests/session_log/test.cpp
session_log_CFLAGS := -std=gnu11 -Isource/util -Ilibrary/boreale-link/source
session_log_CSRC := source/util/crash_dump.c library/boreale-link/source/bl_log.c
report_parts_SRC := source/util/perf.cpp source/util/report_parts.cpp tests/report_parts/test.cpp
report_parts_LIBS := -pthread
diagnostics_logic_SRC := source/util/paths.cpp source/util/patches.cpp source/util/diagnostics_logic.cpp tests/diagnostics_logic/test.cpp
update_SRC := source/util/date.cpp source/util/update.cpp tests/update/test.cpp
frame_stats_SRC := source/util/paths.cpp source/util/frame_stats.cpp tests/frame_stats/test.cpp
rollback_SRC := source/util/paths.cpp source/util/rollback.cpp tests/rollback/test.cpp
sysmodule_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/sysmodule.cpp source/util/update.cpp source/util/date.cpp tests/sysmodule/test.cpp
kaihen_plugin_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/sysmodule.cpp source/util/update.cpp source/util/date.cpp source/util/kaihen_plugin.cpp tests/kaihen_plugin/test.cpp
sysmodule_flow_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/sysmodule.cpp source/util/update.cpp source/util/date.cpp source/action/sysmodule_flow.cpp source/util/keep_awake.cpp source/util/critical_section.cpp tests/sysmodule_flow/test.cpp
agent_release_SRC := source/util/agent_release.cpp source/util/component.cpp source/util/component_install.cpp source/util/paths.cpp source/util/sha256.cpp source/util/sysmodule.cpp source/util/update.cpp source/util/date.cpp tests/agent_release/test.cpp
compat_SRC := source/util/compat.cpp source/util/component.cpp source/util/update.cpp source/util/date.cpp tests/compat/test.cpp
component_SRC := source/util/component.cpp source/util/update.cpp source/util/date.cpp tests/component/test.cpp
component_logic_SRC := source/action/component_logic.cpp source/util/paths.cpp source/util/sha256.cpp source/util/date.cpp source/util/update.cpp source/util/sysmodule.cpp library/aurore/library/lib/cadran/util/safe_text.cpp source/util/dev_builds.cpp source/util/component.cpp source/util/compat.cpp source/util/agent_release.cpp tests/component_logic/test.cpp
component_install_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/date.cpp source/util/update.cpp source/util/sysmodule.cpp library/aurore/library/lib/cadran/util/safe_text.cpp source/util/dev_builds.cpp source/util/component.cpp source/util/compat.cpp source/util/component_install.cpp source/util/component_install_net.cpp source/util/agent_release.cpp source/util/agent_release_net.cpp source/util/dev_builds_net.cpp source/util/zip_read.cpp source/util/zip_write.cpp source/util/github_auth.cpp source/util/secret_box.cpp source/util/aes.cpp source/sim/sim_device_key.cpp source/util/http_logic.cpp source/util/http_cache.cpp source/sim/sim_net.cpp source/sim/sim_env.cpp source/util/worker_threads.cpp tests/component_install/test.cpp
component_install_LIBS := -lz -pthread
agent_manage_logic_SRC := source/util/paths.cpp source/util/sha256.cpp source/util/sysmodule.cpp source/util/update.cpp source/util/date.cpp source/action/agent_manage_logic.cpp tests/agent_manage_logic/test.cpp
link_conf_logic_SRC := source/util/paths.cpp source/util/secret_box.cpp source/util/aes.cpp source/util/sha256.cpp source/action/link_conf_logic.cpp tests/link_conf_logic/test.cpp
link_conf_logic_CSRC := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_link_conf.c
link_conf_logic_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
sysmodule_nx_SRC := tests/sysmodule_nx/test.cpp source/sim/sim_env.cpp
sysmodule_nx_CSRC := source/sim/sim_sysmodule.c
sysmodule_nx_CFLAGS := -std=gnu11 -Isource/core -Itests/stub
date_SRC := source/util/date.cpp tests/date/test.cpp
festive_SRC := source/util/festive.cpp tests/festive/test.cpp
feasts_SRC := source/util/feasts.cpp tests/feasts/test.cpp
haptics_SRC := source/util/haptics.cpp tests/haptics/test.cpp
nacp_SRC := source/core/nacp.c tests/nacp/test.c
nacp_FLAGS := -std=gnu11 -Isource/core
nacp_LIBS := -lz
# The reader of a game's control data and size, against a fake ns and set.
game_control_SRC := source/core/game_control.c source/core/nacp.c source/core/nacp_read.c library/boreale-link/source/bl_trace.c tests/game_control/test.c
game_control_FLAGS := -std=gnu11 -DNX_HOST_TEST -Itests/game_control -Isource -Isource/core -Ilibrary/boreale-link/source
game_control_LIBS := -lz
icon_cache_SRC := source/util/icon_cache.cpp tests/icon_cache/test.cpp
# stb_image is Aurore's: the stb fork, a submodule of its nanovg since Aurore#354.
STB_INCLUDES := $(addprefix -isystem library/aurore/library/,include/aurore/extern/nanovg lib/extern/nanovg/src lib/extern/nanovg/extern/stb)
icon_decode_SRC := source/util/icon_cache.cpp source/util/icon_decode.cpp tests/icon_decode/test.cpp
icon_decode_FLAGS := $(TEST_CXXFLAGS) $(STB_INCLUDES)
led_pattern_SRC := source/util/led_pattern.c tests/led_pattern/test.c
led_pattern_FLAGS := -std=gnu11 -Isource/util
led_SRC := source/core/led.c source/util/led_pattern.c tests/led/test.c
led_FLAGS := -std=gnu11 -Isource -Isource/core
package3_SRC := source/util/package3.cpp tests/package3/test.cpp
sys_platform_SRC := source/core/sys_platform.c tests/sys_platform/test.c
sys_platform_FLAGS := -std=gnu11 -Isource/core
title_id_SRC := source/util/title_id.c tests/title_id/test.c
title_id_FLAGS := -std=gnu11 -Isource/util
shown_kinds_SRC := tests/shown_kinds/test.cpp
shown_kinds_CSRC := source/util/title_id.c
shown_kinds_CFLAGS := -std=gnu11 -Isource
shown_kinds_FLAGS := -std=c++23 -Isource
capabilities_SRC := source/core/capabilities.c source/core/sys_platform.c tests/capabilities/test.c
capabilities_FLAGS := -std=gnu11 -Isource/core
startup_SRC := source/util/startup.c tests/startup/test.c
startup_FLAGS := -std=gnu11 -Isource/util
crash_dump_FLAGS := -std=c11 -Isource/util
crash_dump_SRC := source/util/crash_dump.c tests/crash_dump/test.c
text_util_SRC := tests/text_util/test.cpp
worker_threads_SRC := source/util/worker_threads.cpp tests/worker_threads/test.cpp
worker_threads_LIBS := -pthread
# The sealed bytes are the app's: the suite runs once under each real app_id.h.
secret_box_playshelf_SRC   := source/util/secret_box.cpp source/util/aes.cpp source/sim/sim_device_key.cpp source/util/sha256.cpp source/util/paths.cpp tests/secret_box/test.cpp
secret_box_playshelf_FLAGS := -std=c++23 -Itests/stub/playshelf -Isource -isystem library/aurore/library/include
secret_box_playguard_SRC   := source/util/secret_box.cpp source/util/aes.cpp source/sim/sim_device_key.cpp source/util/sha256.cpp source/util/paths.cpp tests/secret_box/test.cpp
secret_box_playguard_FLAGS := -std=c++23 -Itests/stub/playguard -Isource -isystem library/aurore/library/include
# An export carries the app's name: the suite runs once under each real app_id.h.
table_export_SRC_ALL := $(addprefix source/util/,paths.cpp zip_write.cpp table_export.cpp table_export_csv.cpp table_export_json.cpp table_export_xlsx.cpp table_export_pdf.cpp) tests/table_export/test.cpp
table_export_playguard_SRC   := $(table_export_SRC_ALL)
table_export_playguard_FLAGS := -Itests/stub/playguard $(TEST_CXXFLAGS)
table_export_playguard_LIBS  := -lz
table_export_playshelf_SRC   := $(table_export_SRC_ALL)
table_export_playshelf_FLAGS := -Itests/stub/playshelf $(TEST_CXXFLAGS)
table_export_playshelf_LIBS  := -lz
data_cleanup_SRC := source/util/data_cleanup.cpp tests/data_cleanup/test.cpp
launcher_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source -Isource/core
launcher_SRC := source/util/paths.cpp source/util/launcher.cpp tests/launcher/test.cpp
sphaira_entry_SRC := source/util/paths.cpp source/util/sphaira_entry.cpp tests/sphaira_entry/test.cpp
pack_keep_SRC := source/util/paths.cpp source/util/pack_keep.cpp tests/pack_keep/test.cpp
launcher_CSRC := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_json.c library/boreale-link/source/bl_jread.c library/boreale-link/source/bl_app.c library/boreale-link/source/bl_notices.c library/boreale-link/source/bl_updates.c source/core/calendar.c
http_logic_SRC := source/util/http_logic.cpp tests/http_logic/test.cpp
http_cache_SRC := source/util/paths.cpp source/util/http_cache.cpp tests/http_cache/test.cpp
changelog_SRC := source/util/date.cpp source/util/changelog.cpp source/util/update.cpp tests/changelog/test.cpp
changelog_digest_SRC := source/util/date.cpp source/util/changelog.cpp source/util/changelog_digest.cpp source/util/update.cpp tests/changelog_digest/test.cpp
perf_SRC := source/util/perf.cpp tests/perf/test.cpp
perf_LIBS := -pthread
crypto_SRC := source/util/crypto_backend.cpp source/util/crypto_bench.cpp source/util/crypto_hw.cpp source/util/aes.cpp source/util/sha256.cpp tests/crypto/test.cpp
log_config_SRC := source/util/session_log.cpp source/util/paths.cpp source/util/log_files.cpp source/util/crash_report.cpp source/util/log_config.cpp tests/log_config/test.cpp
log_config_CFLAGS := -std=gnu11 -Isource/util -Ilibrary/boreale-link/source
log_config_CSRC := source/util/crash_dump.c library/boreale-link/source/bl_log.c
screen_name_logic_SRC := source/action/screen_name_logic.cpp tests/screen_name_logic/test.cpp
sidebar_logic_SRC := source/action/sidebar_logic.cpp tests/sidebar_logic/test.cpp
notice_logic_SRC := source/util/date.cpp source/action/notice_logic.cpp tests/notice_logic/test.cpp
log_logic_SRC := source/action/log_logic.cpp source/util/log_tail.cpp tests/log_logic/test.cpp
log_logic_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
log_logic_CSRC := library/boreale-link/source/bl_log.c
log_files_SRC := source/util/paths.cpp source/util/log_files.cpp tests/log_files/test.cpp
log_upload_SRC := source/util/paths.cpp source/util/log_files.cpp source/util/log_upload.cpp tests/log_upload/test.cpp
privacy_SRC := source/util/privacy.cpp tests/privacy/test.cpp
outgoing_SRC := source/util/paths.cpp source/util/log_files.cpp source/util/log_upload.cpp source/util/privacy.cpp source/util/outgoing.cpp tests/outgoing/test.cpp
outgoing_CSRC := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_link_conf.c
outgoing_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
calendar_FLAGS := -std=gnu11 -Isource/core
calendar_SRC := source/core/calendar.c tests/calendar/test.c
support_SRC := source/util/date.cpp source/util/support.cpp tests/support/test.cpp
patches_SRC := source/util/paths.cpp source/util/patches.cpp tests/patches/test.cpp
number_SRC := tests/number/test.cpp
dev_presses_SRC := tests/dev_presses/test.cpp
listeners_SRC := tests/listeners/test.cpp
error_hint_logic_SRC := source/action/error_hint_logic.cpp tests/error_hint_logic/test.cpp
write_queue_logic_SRC := source/action/write_queue_logic.cpp tests/write_queue_logic/test.cpp
write_queue_logic_LIBS := -pthread
sim_local_time_SRC := source/sim/sim_env.cpp tests/sim_local_time/test.cpp
sim_local_time_CSRC := source/sim/sim_local_time.c source/core/calendar.c
sim_local_time_CFLAGS := -std=gnu11 -Isource/core
shared_bell_logic_SRC   := source/action/shared_bell_logic.cpp source/util/date.cpp source/util/update.cpp tests/shared_bell_logic/test.cpp
shared_bell_logic_CSRC  := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_json.c library/boreale-link/source/bl_jread.c library/boreale-link/source/bl_app.c library/boreale-link/source/bl_notices.c library/boreale-link/source/bl_updates.c $(CALENDAR_C)
shared_bell_logic_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source -Isource/core
kit_settings_SRC := tests/kit_settings/test.cpp
shared_look_SRC   := source/action/shared_look.cpp tests/shared_look/test.cpp
shared_look_CSRC  := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_prefs.c
shared_look_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
sites_SRC := source/util/sites.cpp tests/sites/test.cpp
works_with_SRC := source/util/paths.cpp source/util/works_with.cpp tests/works_with/test.cpp
boreale_apps_logic_SRC   := source/action/boreale_apps_logic.cpp source/action/shared_bell_logic.cpp source/util/date.cpp source/util/update.cpp tests/boreale_apps_logic/test.cpp
boreale_apps_logic_CSRC  := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_json.c library/boreale-link/source/bl_jread.c library/boreale-link/source/bl_app.c library/boreale-link/source/bl_notices.c library/boreale-link/source/bl_updates.c $(CALENDAR_C)
boreale_apps_logic_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source -Isource/core
linked_apps_logic_SRC := library/aurore/library/lib/cadran/util/safe_text.cpp source/util/paths.cpp source/util/log_tail.cpp source/action/log_logic.cpp source/action/linked_apps_logic.cpp tests/linked_apps_logic/test.cpp
linked_apps_logic_CSRC := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_json.c library/boreale-link/source/bl_jread.c library/boreale-link/source/bl_app.c library/boreale-link/source/bl_grants.c library/boreale-link/source/bl_log.c
linked_apps_logic_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
updates_for_all_SRC   := source/action/updates_for_all.cpp source/action/boreale_apps_logic.cpp source/action/shared_bell_logic.cpp source/util/paths.cpp source/util/date.cpp source/util/update.cpp tests/updates_for_all/test.cpp
updates_for_all_CSRC  := $(boreale_apps_logic_CSRC)
updates_for_all_CFLAGS := $(boreale_apps_logic_CFLAGS)

# The Lantern SDK (library/lantern-sdk), built once for the host suites: its
# client library as a static archive, without an adapter (the suites script the
# transport).
LANTERN_HOST := $(BUILD)/lantern-host
LANTERN_LIB  := $(LANTERN_HOST)/liblantern.a
LANTERN_INC  := -isystem library/lantern-sdk/cpp/include
$(LANTERN_LIB):
	@mkdir -p $(BUILD)
	@test -f library/lantern-sdk/cpp/CMakeLists.txt || { echo "the Lantern SDK is missing: run git submodule update --init"; exit 1; }
	cmake -S library/lantern-sdk/cpp -B $(LANTERN_HOST) -DCMAKE_BUILD_TYPE=Release -DLANTERN_BUILD_TESTS=OFF -DLANTERN_BUILD_EXAMPLES=OFF -DLANTERN_INSTALL=OFF -DLANTERN_CURL=OFF -DLANTERN_MBEDTLS=OFF > $(LANTERN_HOST).log 2>&1 || { cat $(LANTERN_HOST).log; exit 1; }
	cmake --build $(LANTERN_HOST) --target lantern -j$(JOBS) > $(LANTERN_HOST).log 2>&1 || { tail -n 30 $(LANTERN_HOST).log; exit 1; }
SAFE_TEXT  := library/aurore/library/lib/cadran/util/safe_text.cpp
SECRET_BOX := source/util/secret_box.cpp source/util/aes.cpp source/util/sha256.cpp source/util/paths.cpp source/sim/sim_device_key.cpp
MAINTENANCE := source/util/maintenance.cpp source/lantern_kit/maintenance.cpp source/util/date.cpp
LINE        := source/util/waiting_line.cpp source/lantern_kit/line.cpp
SESSION    := source/lantern_kit/session.cpp source/lantern_kit/server.cpp source/lantern_kit/servers.cpp $(MAINTENANCE) $(LINE) $(SAFE_TEXT)
# With a console of their own (tests/fake_device_key.hpp): one key for each app.
github_token_SRC     := source/util/github_auth.cpp $(SAFE_TEXT) $(filter-out source/sim/sim_device_key.cpp,$(SECRET_BOX)) tests/github_token/test.cpp
developer_mode_SRC   := source/util/developer_mode.cpp source/util/paths.cpp tests/developer_mode/test.cpp
server_address_SRC   := source/util/server_address.cpp source/util/paths.cpp source/util/privacy.cpp source/util/outgoing.cpp tests/server_address/test.cpp
server_address_CSRC  := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_link_conf.c
server_address_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source
lantern_servers_SRC   := source/lantern_kit/servers.cpp source/lantern_kit/server.cpp $(SAFE_TEXT) source/util/paths.cpp tests/lantern_servers/test.cpp
lantern_store_SRC     := source/lantern_kit/credential_store.cpp $(SECRET_BOX) tests/lantern_store/test.cpp
shared_servers_SRC    := source/lantern_kit/shared_servers.cpp source/lantern_kit/servers.cpp source/lantern_kit/server.cpp $(SAFE_TEXT) $(filter-out source/sim/sim_device_key.cpp,$(SECRET_BOX)) tests/shared_servers/test.cpp
lantern_session_SRC   := $(SESSION) source/lantern_kit/server_probe.cpp source/lantern_kit/backup_offer.cpp source/util/app_backup.cpp source/util/server_list.cpp source/util/paths.cpp tests/lantern_session/test.cpp
maintenance_SRC       := source/util/maintenance.cpp source/util/date.cpp $(SAFE_TEXT) tests/maintenance/test.cpp
waiting_line_SRC      := source/util/waiting_line.cpp tests/waiting_line/test.cpp
lantern_line_SRC      := $(SESSION) source/util/paths.cpp tests/lantern_line/test.cpp
lantern_maintenance_SRC := source/lantern_kit/leaving.cpp source/lantern_kit/credential_store.cpp $(filter-out source/sim/sim_device_key.cpp,$(SECRET_BOX)) $(SESSION) tests/lantern_maintenance/test.cpp
lantern_sign_in_SRC   := source/lantern_kit/sign_in_attempt.cpp source/lantern_kit/telemetry_words.cpp source/util/sharing.cpp $(SESSION) source/util/paths.cpp tests/lantern_sign_in/test.cpp
lantern_companions_SRC := source/lantern_kit/companions.cpp source/lantern_kit/sign_in_attempt.cpp source/lantern_kit/telemetry_words.cpp source/util/sharing.cpp source/util/server_address.cpp source/util/privacy.cpp source/util/outgoing.cpp $(SESSION) source/util/paths.cpp tests/lantern_companions/test.cpp
lantern_companions_CSRC := library/boreale-link/source/bl_kv.c library/boreale-link/source/bl_link_conf.c source/core/calendar.c
lantern_companions_CFLAGS := -std=gnu11 -Ilibrary/boreale-link/source -Isource/core
# The flow alone, its screens and servers faked by the suite (tests/companion_flow/stub).
companion_flow_SRC   := source/action/companion_flow.cpp source/util/services.cpp source/util/paths.cpp source/util/settings_lines.cpp tests/companion_flow/test.cpp
companion_flow_FLAGS := -Itests/companion_flow/stub $(TEST_CXXFLAGS) $(LANTERN_INC)
lantern_system_SRC    := source/lantern_kit/system.cpp tests/lantern_system/test.cpp
lantern_discovery_SRC := source/lantern_kit/discovery.cpp $(SAFE_TEXT) tests/lantern_discovery/test.cpp
key_vault_SRC         := source/lantern_kit/key_vault.cpp $(filter-out source/sim/sim_device_key.cpp,$(SECRET_BOX)) tests/key_vault/test.cpp
app_backups_SRC       := source/lantern_kit/app_backups.cpp source/lantern_kit/outbox_box.cpp source/lantern_kit/backup_offer.cpp source/lantern_kit/key_vault.cpp source/lantern_kit/backup_choice.cpp source/util/app_backup.cpp source/util/backup_pack.cpp source/util/zip_write.cpp source/util/recovery_phrase.cpp source/util/rich_message.cpp source/util/server_space.cpp $(SESSION) $(SECRET_BOX) tests/app_backups/test.cpp
app_backups_CSRC      := source/core/outbox.c library/boreale-link/source/bl_jread.c library/boreale-link/source/bl_json.c $(CALENDAR_C)
app_backups_CFLAGS    := -std=gnu11 -Isource -Isource/core -Ilibrary/boreale-link/source
message_parts_SRC     := source/lantern_kit/message_parts.cpp source/util/rich_message.cpp source/util/message_settings.cpp source/util/date.cpp source/util/paths.cpp $(SAFE_TEXT) tests/message_parts/test.cpp
server_messages_SRC   := source/lantern_kit/server_messages.cpp source/lantern_kit/message_parts.cpp source/lantern_kit/session.cpp source/lantern_kit/server.cpp source/util/rich_message.cpp $(MAINTENANCE) $(LINE) $(SAFE_TEXT) tests/server_messages/test.cpp
lantern_sharing_SRC   := source/lantern_kit/sharing.cpp source/lantern_kit/telemetry_words.cpp source/util/sharing.cpp source/util/server_space.cpp source/util/rich_message.cpp source/util/sha256.cpp $(SESSION) source/util/paths.cpp tests/lantern_sharing/test.cpp
LANTERN_SUITES := lantern_companions lantern_line lantern_maintenance message_parts server_messages lantern_store lantern_session lantern_sign_in lantern_system lantern_discovery key_vault app_backups lantern_sharing
$(foreach s,$(LANTERN_SUITES),$(eval $s_FLAGS := $(TEST_CXXFLAGS) $(LANTERN_INC))$(eval $s_LIBS := $(LANTERN_LIB) -lz))
$(addprefix $(TESTOUT)/,$(LANTERN_SUITES)): $(LANTERN_LIB)
seen_messages_SRC   := source/util/paths.cpp source/util/seen_messages.cpp tests/seen_messages/test.cpp
sharing_SRC         := source/util/sharing.cpp tests/sharing/test.cpp
services_SRC        := source/util/services.cpp source/util/paths.cpp tests/services/test.cpp
app_backup_SRC      := source/util/app_backup.cpp $(SAFE_TEXT) tests/app_backup/test.cpp
recovery_phrase_SRC := source/util/recovery_phrase.cpp tests/recovery_phrase/test.cpp
backup_choice_SRC   := source/lantern_kit/backup_choice.cpp source/util/paths.cpp tests/backup_choice/test.cpp
backup_pack_SRC  := source/util/sha256.cpp source/util/zip_write.cpp source/util/backup_pack.cpp tests/backup_pack/test.cpp
backup_pack_LIBS := -lz

# The suites of what reads a server's address: util/clear_link says which may go without encryption.
CLEAR_SUITES := server_address lantern_servers shared_servers lantern_sign_in lantern_companions server_messages \
    app_backups lantern_session lantern_sharing lantern_line lantern_maintenance
$(foreach s,$(CLEAR_SUITES),\
    $(eval $s_CSRC := $(or $($s_CSRC),$(if $(filter source/util/date.cpp,$($s_SRC)),$(CALENDAR_C))) library/boreale-link/source/bl_address.c)\
    $(eval $s_CFLAGS := $(or $($s_CFLAGS),$(CALENDAR_CFLAGS)))\
    $(eval $s_SRC := source/util/clear_link.cpp $($s_SRC)))

# ---------------------------------------------------------------- the runner
TESTS := $(sort $(patsubst %_SRC,%,$(filter %_SRC,$(.VARIABLES))))
TEST_PROGRAMS := $(addprefix $(TESTOUT)/,$(TESTS))
TEST_OKS := $(addsuffix .ok,$(TEST_PROGRAMS))
# Every header: a suite is rebuilt when one changes (coarse, but a suite
# compiles in seconds and CI always starts cold).
TEST_HEADERS := $(wildcard tests/*.h tests/*.hpp tests/*/*.h tests/*/*.hpp source/*.h source/*.hpp source/*/*.h source/*/*.hpp)

$(TESTOUT):
	@mkdir -p $@

# make only compares dates: this file is rewritten when the compiler or the
# flags change (CC=clang, SAN=, COV=--coverage), so the suites are rebuilt.
TEST_FLAGS_FILE := $(TESTOUT)/flags
$(TEST_FLAGS_FILE): FORCE | $(TESTOUT)
	@echo "$(CC) $(CXX) $(CWARN)" | cmp -s - $@ || echo "$(CC) $(CXX) $(CWARN)" > $@
FORCE:

test_flags  = $(or $($1_FLAGS),$(if $(filter %.cpp,$($1_SRC)),$(TEST_CXXFLAGS)))
test_csrc   = $(or $($1_CSRC),$(if $(filter source/util/date.cpp,$($1_SRC)),$(CALENDAR_C)))
test_cflags = $(if $($1_CSRC),$($1_CFLAGS),$(CALENDAR_CFLAGS))
# util/secret_box.cpp opens through core/sealed_box.c: a suite that links it
# gets that C file too.
SEALED_C := source/core/sealed_box.c
sealed_c  = $(if $(filter source/util/secret_box.cpp,$($1_SRC)),$(filter-out $(call test_csrc,$1),$(SEALED_C)))

# Most sources belong to many suites (paths.cpp to nearly fifty): each is
# compiled once per compiler command, into a directory named after that
# command's checksum, and the suites that share it link the same object. A
# suite with its own defines or include paths gets its own objects.
OBJ := $(TESTOUT)/obj
obj_dir = $(OBJ)/$(firstword $(shell echo "$(strip $1)" | cksum))

define obj_rule
$1/%.o: % $$(TEST_HEADERS)
	@mkdir -p $$(@D)
	$2 -c $$< -o $$@
OBJ_DIRS += $1
endef
# $1: a compiler command, $2: sources. Gives their objects, and adds the
# directory's rule the first time the command is seen.
objs     = $(call objs_in,$(call obj_dir,$1),$(strip $1),$2)
objs_in  = $(if $(filter $1,$(OBJ_DIRS)),,$(eval $(call obj_rule,$1,$2)))$(patsubst %,$1/%.o,$3)

define suite_rule
$1_LD   := $$(if $$(filter %.cpp,$$($1_SRC)),$$(CXX),$$(CC))
$1_OBJS := $$(call objs,$$($1_LD) $$(call test_flags,$1) $$(CWARN),$$($1_SRC))
$1_OBJS += $$(if $$(call test_csrc,$1),$$(call objs,$$(CC) $$(call test_cflags,$1) $$(CWARN),$$(call test_csrc,$1)))
$1_OBJS += $$(if $$(call sealed_c,$1),$$(call objs,$$(CC) -std=gnu11 $$(CWARN),$$(call sealed_c,$1)))
$$(TESTOUT)/$1: $$($1_OBJS) $$(TEST_FLAGS_FILE) | $$(TESTOUT)
	$$($1_LD) $$(call test_flags,$1) $$(CWARN) $$($1_OBJS) $$($1_LIBS) -o $$@
endef
OBJ_DIRS :=
$(foreach s,$(TESTS),$(eval $(call suite_rule,$s)))

# Running it: the output goes to <name>.log and the terminal; <name>.ok only
# when it passed.
$(TEST_OKS): $(TESTOUT)/%.ok: $(TESTOUT)/%
	@rm -f $@
	@$< > $<.log 2>&1; r=$$?; cat $<.log; if [ $$r -eq 0 ]; then touch $@; else echo "$*: exit status $$r" >&2; exit $$r; fi

# All of them, in parallel, and every failing one reported, not the first.
test:
	@test -f $(JSON_HPP) || { echo "Aurore is missing (nlohmann/json for the tests): run git submodule update --init"; exit 1; }
	@rm -f $(TEST_OKS)
	@$(MAKE) --no-print-directory -k $(if $(findstring -j,$(MAKEFLAGS)),,-j$(JOBS)) -Otarget $(TEST_OKS)
	@set -- *_data; test ! -e "$$1" || { echo "$$*: written here by a suite, which may hold a key: it needs TempDir::Enter (tests/temp_dir.hpp); remove it and run again" >&2; exit 1; }

check: test
	python3 tools/check_sources.py --allow-unreleased .
	python3 tools/check_resources.py .
	python3 tools/check_icons.py .
	python3 -m unittest discover -s tests/tools
	node --test tests/web/*.test.js

clean:
	rm -rf $(BUILD)
