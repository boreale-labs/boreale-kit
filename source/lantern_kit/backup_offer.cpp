// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#if __has_include(<lantern/client.hpp>)   // an app without the SDK compiles this file to nothing

#include "lantern_kit/backup_offer.hpp"

#include <algorithm>
#include <span>
#include <string_view>

#include "util/klog.hpp"

namespace lantern_kit
{
using app_backup::Offer;

namespace
{
constexpr std::string_view RIGHT = "app_backups";

bool holds(const lantern::Vector<lantern::String>& scopes, std::string_view scope)
{
    return std::ranges::any_of(scopes, [&](const lantern::String& s) { return std::string_view(s) == scope; });
}
}   // namespace

Offer offer_of(lantern::Client& client)
{
    if (client.offers(lantern::Family::app_backups) > 0) return client.app_backups_open() ? Offer::OPEN : Offer::CLOSED;
    // Not to this console. The account's own rights say whether signing in
    // again would change that; only an access with `account` reads them.
    if (client.offers(lantern::Family::account) == 0) return Offer::NONE;
    if (!client.server() || !holds(client.server()->account.scopes, "account")) return Offer::OLD_ACCESS;
    const auto account = client.account();
    if (!account || !*account) {
        klog::debug("backup", "the account's rights are not known");
        return Offer::NONE;
    }
    const bool mine = holds((*account)->scopes, RIGHT);
    // An access that has the right already: the server's owner turned it off.
    return mine && !holds(client.server()->account.scopes, RIGHT) ? Offer::PAIR_AGAIN : Offer::NONE;
}

}   // namespace lantern_kit

#endif
