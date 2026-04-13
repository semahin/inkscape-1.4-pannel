// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 * @brief Dockable panel for editing custom SCADA SVG attributes.
 */

#ifndef INKSCAPE_UI_DIALOG_SCADA_PANEL_H
#define INKSCAPE_UI_DIALOG_SCADA_PANEL_H

#include <vector>

#include <gdkmm/rgba.h>
#include <gtkmm/box.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/comboboxtext.h>
#include <gtkmm/drawingarea.h>
#include <gtkmm/entry.h>
#include <gtkmm/frame.h>
#include <gtkmm/grid.h>
#include <gtkmm/label.h>

#include "util-string/context-string.h"
#include "ui/dialog/dialog-base.h"

class SPItem;

namespace Inkscape::UI::Dialog {

class ScadaPanel final : public DialogBase
{
public:
    ScadaPanel();
    ~ScadaPanel() override = default;

    void selectionChanged(Inkscape::Selection *selection) override;
    void selectionModified(Inkscape::Selection *selection, guint flags) override;
    void documentReplaced() override;

private:
    static bool is_supported_mode(Glib::ustring const &mode);
    static bool is_supported_logic(Glib::ustring const &logic);
    static std::vector<Glib::ustring> parse_kks_tokens(Glib::ustring const &text);

    void refresh();
    void set_controls_sensitive(bool sensitive);
    void load_from_item(SPItem *item);
    void clear_form(char const *message);
    void apply_mode();
    void apply_kks();
    void apply_logic();
    void apply_invert();
    void apply_active_color();
    void apply_inactive_color();
    void apply_attribute(char const *name,
                         char const *value,
                         char const *undo_key,
                         Inkscape::Util::Internal::ContextString undo_label);
    void rebuild_debug_inputs();
    void update_preview();
    SPItem *get_single_selected_item() const;
    void ensure_scada_namespace() const;

    Gtk::Label _status;
    Gtk::Grid _grid;
    Gtk::Label _mode_label;
    Gtk::ComboBoxText _mode;
    Gtk::Label _kks_label;
    Gtk::Entry _kks;
    Gtk::Label _logic_label;
    Gtk::ComboBoxText _logic;
    Gtk::CheckButton _invert;
    Gtk::Label _active_color_label;
    Gtk::Entry _active_color;
    Gtk::Label _inactive_color_label;
    Gtk::Entry _inactive_color;

    Gtk::Frame _debug_frame;
    Gtk::Box _debug_box;
    Gtk::Label _debug_help;
    Gtk::Box _signals_box;
    Gtk::Label _preview_state;
    Gtk::DrawingArea _preview_swatch;
    std::vector<Gtk::CheckButton *> _signal_toggles;
    Gdk::RGBA _preview_rgba;

    SPItem *_current_item = nullptr;
    bool _updating = false;
};

} // namespace Inkscape::UI::Dialog

#endif // INKSCAPE_UI_DIALOG_SCADA_PANEL_H
