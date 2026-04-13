// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 * @brief Dockable panel for editing custom SCADA SVG attributes.
 */

#include "ui/dialog/scada-panel.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include <glibmm/i18n.h>
#include "document-undo.h"
#include "document.h"
#include "object/sp-item.h"
#include "object/sp-object.h"
#include "object/sp-root.h"
#include "selection.h"
#include "ui/icon-names.h"
#include "xml/node.h"

namespace Inkscape::UI::Dialog {

namespace {

constexpr char const *SCADA_NAMESPACE_URI = "http://www.inkscape.org/namespaces/scada";
constexpr char const *DEFAULT_ACTIVE_COLOR = "#00ff00";
constexpr char const *DEFAULT_INACTIVE_COLOR = "#808080";

char const *attribute_or_default(SPItem *item, char const *name, char const *fallback = "")
{
    if (!item) {
        return fallback;
    }

    if (auto repr = item->getRepr()) {
        if (auto value = repr->attribute(name)) {
            return value;
        }
    }

    return fallback;
}

bool same_value(char const *lhs, char const *rhs)
{
    auto const left = lhs ? lhs : "";
    auto const right = rhs ? rhs : "";
    return std::strcmp(left, right) == 0;
}

Glib::ustring trim_token(Glib::ustring const &text)
{
    auto begin = text.begin();
    auto end = text.end();

    while (begin != end && std::isspace(static_cast<unsigned char>(*begin))) {
        ++begin;
    }

    while (begin != end) {
        auto last = end;
        --last;
        if (!std::isspace(static_cast<unsigned char>(*last))) {
            break;
        }
        end = last;
    }

    return Glib::ustring(begin, end);
}

Gdk::RGBA parse_color_or_default(Glib::ustring const &value, char const *fallback)
{
    Gdk::RGBA color;
    if (!value.empty() && color.set(value)) {
        return color;
    }

    color.set(fallback);
    return color;
}

} // namespace

ScadaPanel::ScadaPanel()
    : DialogBase("/dialogs/scada-properties", "ScadaProperties")
    , _mode_label(_("Mode"))
    , _kks_label(_("KKS"))
    , _logic_label(_("Logic"))
    , _invert(_("Invert"))
    , _active_color_label(_("Active Color"))
    , _inactive_color_label(_("Inactive Color"))
    , _debug_frame(_("Debug Preview"))
    , _debug_box(Gtk::Orientation::VERTICAL, 6)
    , _signals_box(Gtk::Orientation::VERTICAL, 4)
{
    set_spacing(8);
    set_margin_top(8);
    set_margin_bottom(8);
    set_margin_start(8);
    set_margin_end(8);

    _status.set_wrap(true);
    _status.set_xalign(0);
    append(_status);

    _grid.set_column_spacing(8);
    _grid.set_row_spacing(6);
    _grid.set_hexpand(true);
    _grid.set_vexpand(false);
    append(_grid);

    _mode.append("bool");
    _mode.append("show");
    _mode.append("logic");

    _logic.append("AND");
    _logic.append("OR");

    _kks.set_hexpand(true);
    _active_color.set_hexpand(true);
    _inactive_color.set_hexpand(true);

    _grid.attach(_mode_label,  0, 0, 1, 1);
    _grid.attach(_mode,        1, 0, 1, 1);
    _grid.attach(_kks_label,   0, 1, 1, 1);
    _grid.attach(_kks,         1, 1, 1, 1);
    _grid.attach(_logic_label, 0, 2, 1, 1);
    _grid.attach(_logic,       1, 2, 1, 1);
    _grid.attach(_invert,      1, 3, 1, 1);
    _grid.attach(_active_color_label,   0, 4, 1, 1);
    _grid.attach(_active_color,         1, 4, 1, 1);
    _grid.attach(_inactive_color_label, 0, 5, 1, 1);
    _grid.attach(_inactive_color,       1, 5, 1, 1);

    _mode.signal_changed().connect(sigc::mem_fun(*this, &ScadaPanel::apply_mode));
    _kks.signal_changed().connect(sigc::mem_fun(*this, &ScadaPanel::apply_kks));
    _logic.signal_changed().connect(sigc::mem_fun(*this, &ScadaPanel::apply_logic));
    _invert.signal_toggled().connect(sigc::mem_fun(*this, &ScadaPanel::apply_invert));
    _active_color.signal_changed().connect(sigc::mem_fun(*this, &ScadaPanel::apply_active_color));
    _inactive_color.signal_changed().connect(sigc::mem_fun(*this, &ScadaPanel::apply_inactive_color));

    _debug_help.set_wrap(true);
    _debug_help.set_xalign(0);
    _debug_help.set_text(_("Toggle each KKS signal to simulate a 0/1 input and preview the resulting state."));
    _debug_box.set_margin_top(6);
    _debug_box.set_margin_bottom(6);
    _debug_box.set_margin_start(6);
    _debug_box.set_margin_end(6);
    _debug_box.append(_debug_help);
    _debug_box.append(_signals_box);

    _preview_state.set_wrap(true);
    _preview_state.set_xalign(0);
    _debug_box.append(_preview_state);

    _preview_swatch.set_content_width(120);
    _preview_swatch.set_content_height(48);
    _preview_swatch.set_draw_func([this](auto const &cr, int width, int height) {
        cr->set_source_rgba(_preview_rgba.get_red(), _preview_rgba.get_green(), _preview_rgba.get_blue(), _preview_rgba.get_alpha());
        cr->rectangle(0, 0, width, height);
        cr->fill();
    });
    _debug_box.append(_preview_swatch);

    _debug_frame.set_child(_debug_box);
    append(_debug_frame);

    clear_form(_("Select exactly one object to edit SCADA properties."));
}

bool ScadaPanel::is_supported_mode(Glib::ustring const &mode)
{
    return mode == "bool" || mode == "show" || mode == "logic";
}

bool ScadaPanel::is_supported_logic(Glib::ustring const &logic)
{
    return logic == "AND" || logic == "OR";
}

std::vector<Glib::ustring> ScadaPanel::parse_kks_tokens(Glib::ustring const &text)
{
    std::vector<Glib::ustring> tokens;
    std::size_t start = 0;

    while (start <= text.size()) {
        auto const end = text.find(',', start);
        auto token = trim_token(text.substr(start, end == Glib::ustring::npos ? text.size() - start : end - start));
        if (!token.empty()) {
            tokens.emplace_back(std::move(token));
        }

        if (end == Glib::ustring::npos) {
            break;
        }
        start = end + 1;
    }

    return tokens;
}

void ScadaPanel::documentReplaced()
{
    refresh();
}

void ScadaPanel::selectionChanged(Inkscape::Selection * /*selection*/)
{
    refresh();
}

void ScadaPanel::selectionModified(Inkscape::Selection * /*selection*/, guint flags)
{
    if (!(flags & (SP_OBJECT_MODIFIED_FLAG |
                   SP_OBJECT_CHILD_MODIFIED_FLAG |
                   SP_OBJECT_PARENT_MODIFIED_FLAG |
                   SP_OBJECT_STYLE_MODIFIED_FLAG)))
    {
        return;
    }

    refresh();
}

void ScadaPanel::refresh()
{
    auto item = get_single_selected_item();
    _current_item = item;

    if (!item) {
        auto selection = getSelection();
        if (selection && selection->size() > 1) {
            clear_form(_("SCADA Properties supports only a single selected object in this MVP."));
        } else {
            clear_form(_("Select exactly one object to edit SCADA properties."));
        }
        return;
    }

    load_from_item(item);
}

SPItem *ScadaPanel::get_single_selected_item() const
{
    auto selection = getSelection();
    if (!selection || selection->size() != 1) {
        return nullptr;
    }

    return selection->singleItem();
}

void ScadaPanel::set_controls_sensitive(bool sensitive)
{
    _grid.set_sensitive(sensitive);
    _debug_frame.set_sensitive(sensitive);
}

void ScadaPanel::clear_form(char const *message)
{
    _updating = true;
    _status.set_text(message);
    _mode.set_active_text("bool");
    _kks.set_text("");
    _logic.set_active_text("AND");
    _invert.set_active(false);
    _active_color.set_text("");
    _inactive_color.set_text("");
    rebuild_debug_inputs();
    set_controls_sensitive(false);
    _updating = false;
    update_preview();
}

void ScadaPanel::load_from_item(SPItem *item)
{
    _updating = true;

    auto const id = item->getId();
    if (id && *id) {
        _status.set_text(Glib::ustring::compose(_("Editing SCADA properties for: %1"), id));
    } else {
        _status.set_text(_("Editing SCADA properties for the selected object."));
    }

    auto const mode = Glib::ustring{attribute_or_default(item, "scada:mode", "bool")};
    _mode.set_active_text(is_supported_mode(mode) ? mode : "bool");
    _kks.set_text(attribute_or_default(item, "scada:kks"));
    auto const logic = Glib::ustring{attribute_or_default(item, "scada:logic", "AND")};
    _logic.set_active_text(is_supported_logic(logic) ? logic : "AND");
    _invert.set_active(Glib::ustring{attribute_or_default(item, "scada:invert", "false")} == "true");
    _active_color.set_text(attribute_or_default(item, "scada:active-color"));
    _inactive_color.set_text(attribute_or_default(item, "scada:inactive-color"));

    rebuild_debug_inputs();
    set_controls_sensitive(true);
    _updating = false;
    update_preview();
}

void ScadaPanel::ensure_scada_namespace() const
{
    auto document = getDocument();
    if (!document) {
        return;
    }

    auto root = document->getRoot();
    if (!root) {
        return;
    }

    auto repr = root->getRepr();
    if (!repr) {
        return;
    }

    if (!repr->attribute("xmlns:scada")) {
        repr->setAttribute("xmlns:scada", SCADA_NAMESPACE_URI);
    }
}

void ScadaPanel::apply_attribute(char const *name,
                                 char const *value,
                                 char const *undo_key,
                                 Inkscape::Util::Internal::ContextString undo_label)
{
    if (_updating) {
        return;
    }

    auto item = get_single_selected_item();
    if (!item) {
        refresh();
        return;
    }

    auto repr = item->getRepr();
    auto document = getDocument();
    if (!repr || !document) {
        return;
    }

    if (same_value(repr->attribute(name), value)) {
        return;
    }

    ensure_scada_namespace();
    repr->setAttribute(name, value && *value ? value : nullptr);
    Inkscape::DocumentUndo::maybeDone(document, undo_key, undo_label, INKSCAPE_ICON("dialog-object-properties"));
}

void ScadaPanel::apply_mode()
{
    auto value = _mode.get_active_text();
    if (!value.empty()) {
        apply_attribute("scada:mode", value.c_str(), "scada-panel-mode", RC_("Undo", "Set SCADA mode"));
    }
    update_preview();
}

void ScadaPanel::apply_kks()
{
    auto value = _kks.get_text();
    apply_attribute("scada:kks", value.c_str(), "scada-panel-kks", RC_("Undo", "Set SCADA KKS"));
    rebuild_debug_inputs();
    update_preview();
}

void ScadaPanel::apply_logic()
{
    auto value = _logic.get_active_text();
    if (!value.empty()) {
        apply_attribute("scada:logic", value.c_str(), "scada-panel-logic", RC_("Undo", "Set SCADA logic"));
    }
    update_preview();
}

void ScadaPanel::apply_invert()
{
    apply_attribute("scada:invert",
                    _invert.get_active() ? "true" : "false",
                    "scada-panel-invert",
                    RC_("Undo", "Set SCADA invert"));
    update_preview();
}

void ScadaPanel::apply_active_color()
{
    auto value = _active_color.get_text();
    apply_attribute("scada:active-color",
                    value.c_str(),
                    "scada-panel-active-color",
                    RC_("Undo", "Set SCADA active color"));
    update_preview();
}

void ScadaPanel::apply_inactive_color()
{
    auto value = _inactive_color.get_text();
    apply_attribute("scada:inactive-color",
                    value.c_str(),
                    "scada-panel-inactive-color",
                    RC_("Undo", "Set SCADA inactive color"));
    update_preview();
}

void ScadaPanel::rebuild_debug_inputs()
{
    while (auto *child = _signals_box.get_first_child()) {
        _signals_box.remove(*child);
    }
    _signal_toggles.clear();

    auto const tokens = parse_kks_tokens(_kks.get_text());
    if (tokens.empty()) {
        auto *label = Gtk::make_managed<Gtk::Label>(_("No KKS signals configured."));
        label->set_xalign(0);
        _signals_box.append(*label);
        return;
    }

    for (auto const &token : tokens) {
        auto *toggle = Gtk::make_managed<Gtk::CheckButton>(token);
        toggle->set_halign(Gtk::Align::START);
        toggle->signal_toggled().connect(sigc::mem_fun(*this, &ScadaPanel::update_preview));
        _signal_toggles.push_back(toggle);
        _signals_box.append(*toggle);
    }
}

void ScadaPanel::update_preview()
{
    auto const mode = _mode.get_active_text();
    auto const logic = _logic.get_active_text();
    auto const tokens = parse_kks_tokens(_kks.get_text());

    bool result = false;
    if (!tokens.empty() && !_signal_toggles.empty()) {
        if (mode == "logic") {
            result = logic == "AND";
            for (auto *toggle : _signal_toggles) {
                if (logic == "AND") {
                    result = result && toggle->get_active();
                } else {
                    result = result || toggle->get_active();
                }
            }
        } else {
            result = _signal_toggles.front()->get_active();
        }
    }

    if (_invert.get_active()) {
        result = !result;
    }

    auto const active_color = _active_color.get_text();
    auto const inactive_color = _inactive_color.get_text();
    _preview_rgba = parse_color_or_default(result ? active_color : inactive_color,
                                           result ? DEFAULT_ACTIVE_COLOR : DEFAULT_INACTIVE_COLOR);
    _preview_swatch.queue_draw();

    if (tokens.empty()) {
        _preview_state.set_text(_("Preview result: no KKS signals configured."));
        return;
    }

    auto const mode_name = mode.empty() ? Glib::ustring{"bool"} : mode;
    auto const state_name = result ? _("ACTIVE / 1") : _("INACTIVE / 0");
    auto const color_name = result
        ? (active_color.empty() ? Glib::ustring{DEFAULT_ACTIVE_COLOR} : active_color)
        : (inactive_color.empty() ? Glib::ustring{DEFAULT_INACTIVE_COLOR} : inactive_color);

    if (mode_name == "logic") {
        _preview_state.set_text(Glib::ustring::compose(_("Preview result: %1 (mode=%2, logic=%3, color=%4)"),
                                                       state_name,
                                                       mode_name,
                                                       logic.empty() ? Glib::ustring{"AND"} : logic,
                                                       color_name));
    } else {
        _preview_state.set_text(Glib::ustring::compose(_("Preview result: %1 (mode=%2, source=%3, color=%4)"),
                                                       state_name,
                                                       mode_name,
                                                       tokens.front(),
                                                       color_name));
    }
}

} // namespace Inkscape::UI::Dialog
