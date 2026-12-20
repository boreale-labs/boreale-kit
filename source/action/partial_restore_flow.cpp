// Copyright (C) 2026 JigSawFr.  GPLv3-or-later (see LICENSE).
#include "action/partial_restore_flow.hpp"

#include <aurore.hpp>
#include <memory>
#include <utility>

#include "kit_text.hpp"
#include "ui/haptics.hpp"
#include "ui/ui.hpp"
#include "util/critical_section.hpp"
#include "util/klog.hpp"

namespace partial_restore_flow
{

namespace
{
struct State
{
    Request                 request;
    partial_restore::Plan   plan;
    int                     focus = 0;
};

void show(const std::shared_ptr<State>& st);

void confirm(const std::shared_ptr<State>& st)
{
    const auto& plan = st->plan;
    if (plan.chosen_count() == 0) {
        klog::debug("restore", "apply asked with nothing chosen");
        ui::notify(kit_text::str("restore/none_chosen"));
        show(st);
        return;
    }
    std::string names;
    for (size_t i = 0; i < plan.size(); i++)
        if (plan.chosen(i)) names += (names.empty() ? "" : "\n") + std::string("• ") + plan.items()[i].label;
    klog::info("restore", "confirmation for {} of {} item(s)", plan.chosen_count(), plan.writable());
    ui::confirm(
        kit_text::str("restore/confirm_body", names), kit_text::str("restore/confirm_button"),
        [st]() {
            const auto ids = st->plan.chosen_ids();
            klog::info("restore", "restoring {} item(s)", ids.size());
            ui::haptic(haptics::Event::CONFIRM);
            // Not closed from the HOME menu while the values are written.
            critical_section::Guard critical("partial restore");
            if (st->request.apply) st->request.apply(ids);
        },
        [st]() { show(st); }, true);
}

void show(const std::shared_ptr<State>& st)
{
    const auto&              plan = st->plan;
    const std::string        unknown = kit_text::str("restore/unknown");
    const std::string        same = kit_text::str("restore/same");
    std::vector<std::string> labels, details, icons;
    for (size_t i = 0; i < plan.size(); i++) {
        const auto& it = plan.items()[i];
        labels.push_back(it.label);
        std::string d = partial_restore::detail(it, unknown, same);
        if (it.differs() && !it.restorable && !it.note.empty()) d += " · " + it.note;
        details.push_back(d);
        icons.push_back(plan.chosen(i) ? "check" : "");
    }
    const int toggle_all = (int)plan.size();
    const int apply      = toggle_all + 1;
    labels.push_back(kit_text::str(plan.all_chosen() ? "restore/choose_none" : "restore/choose_all"));
    labels.push_back(kit_text::str("restore/apply", std::to_string(plan.chosen_count())));
    details.insert(details.end(), 2, "");
    icons.insert(icons.end(), 2, "");

    ui::pick(
        st->request.title.empty() ? kit_text::str("restore/title") : st->request.title, labels, st->focus,
        [st, toggle_all, apply](int index) {
            if (index == apply) {
                st->focus = apply;
                return confirm(st);
            }
            if (index == toggle_all) {
                if (st->plan.all_chosen()) st->plan.choose_none();
                else st->plan.choose_all();
            } else if (!st->plan.toggle((size_t)index)) {
                klog::verbose("restore", "row {} is not writable, nothing to flip", index);
            }
            st->focus = index;
            show(st);
        },
        false, details, icons);
}
}   // namespace

void run(Request request)
{
    auto st     = std::make_shared<State>();
    st->request = std::move(request);
    st->plan    = partial_restore::Plan(st->request.items);
    klog::info("restore", "partial restore opened: {} item(s), {} differ", st->plan.size(), st->plan.differing());
    if (st->plan.nothing_to_write()) {
        klog::info("restore", "nothing to write, the device already holds the backup's values");
        if (st->request.nothing_to_write) st->request.nothing_to_write();
        else ui::info(kit_text::str("restore/nothing_differs"));
        return;
    }
    show(st);
}

}   // namespace partial_restore_flow
