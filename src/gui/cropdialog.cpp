// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Crop Picture: drag a box over the picture to choose the part to keep.
#include <cmath>

#include "gui/app.h"
#include "site/imagefx.h"
#include "site/model.h"

namespace wm::gui {

using model::gs;

class CropDialog {
public:
    CropDialog(App* app, Json el);
    ~CropDialog();

private:
    App* app_;
    Json el_;
    GtkWidget *win_, *area_, *sizeLbl_, *shape_;
    cairo_surface_t *photo_ = nullptr, *dim_ = nullptr;
    int sw_, sh_, dw_, dh_;
    const int m_ = 10;
    double box_[4];
    struct Act {
        std::string mode;
        double sx, sy, b[4];
    };
    std::optional<Act> act_;

    double ratio() const;
    void applyAspect();
    void whole();
    void clamp(double* b, bool move);
    void draw(cairo_t* cr);
    void updateLabel();
    std::string where(double ex, double ey) const;
    void ok();
    void close() { gtk_widget_destroy(win_); }
};

CropDialog::CropDialog(App* app, Json el) : app_(app), el_(std::move(el)) {
    art::Anim a = imagefx::load(gs(el_, "src"));
    Image pic = a.frames.at(0).convert(Mode::RGBA);
    sw_ = pic.w;
    sh_ = pic.h;
    double k = std::min({520.0 / sw_, 390.0 / sh_, 4.0});
    dw_ = std::max(1, (int)(sw_ * k));
    dh_ = std::max(1, (int)(sh_ * k));
    Image shown(Mode::RGBA, dw_, dh_, rgb(192, 192, 192));
    shown.alphaComposite(pic.resize(dw_, dh_, Filter::Lanczos));
    photo_ = toSurface(shown);
    dim_ = toSurface(blend(shown.convert(Mode::RGB), Image(Mode::RGB, dw_, dh_, rgb(0, 0, 0)), .55));

    win_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win_), "Crop Picture");
    gtk_window_set_transient_for(GTK_WINDOW(win_), app->window());
    gtk_window_set_modal(GTK_WINDOW(win_), TRUE);
    gtk_window_set_resizable(GTK_WINDOW(win_), FALSE);
    gtk_window_set_position(GTK_WINDOW(win_), GTK_WIN_POS_CENTER_ON_PARENT);
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(win_), box);
    GtkWidget* lbl = gtk_label_new(
        "Drag the box or its corners to choose the part of the picture to keep. Drag outside the box to draw a new one.");
    gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(lbl), 1);
    gtk_widget_set_size_request(lbl, dw_ + 20, -1);
    gtk_label_set_xalign(GTK_LABEL(lbl), 0);
    gtk_widget_set_margin_start(lbl, 10);
    gtk_widget_set_margin_end(lbl, 10);
    gtk_widget_set_margin_top(lbl, 8);
    gtk_widget_set_margin_bottom(lbl, 4);
    gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
    area_ = gtk_drawing_area_new();
    gtk_widget_set_size_request(area_, dw_ + 2 * m_, dh_ + 2 * m_);
    gtk_widget_set_halign(area_, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(area_, 10);
    gtk_widget_set_margin_end(area_, 10);
    gtk_widget_add_events(area_, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    gtk_box_pack_start(GTK_BOX(box), area_, FALSE, FALSE, 0);
    sizeLbl_ = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(sizeLbl_), 0);
    gtk_widget_set_margin_start(sizeLbl_, 10);
    gtk_widget_set_margin_top(sizeLbl_, 4);
    gtk_box_pack_start(GTK_BOX(box), sizeLbl_, FALSE, FALSE, 0);
    GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_set_margin_start(bar, 10);
    gtk_widget_set_margin_end(bar, 10);
    gtk_widget_set_margin_top(bar, 8);
    gtk_widget_set_margin_bottom(bar, 8);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), gtk_label_new("Shape:"), FALSE, FALSE, 0);
    shape_ = gtk_combo_box_text_new();
    for (const char* s : {"Free", "Square", "4:3", "3:4", "16:9", "88x31"})
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(shape_), s, s);
    gtk_combo_box_set_active(GTK_COMBO_BOX(shape_), 0);
    gtk_box_pack_start(GTK_BOX(bar), shape_, FALSE, FALSE, 6);
    g_signal_connect(shape_, "changed", WMCB(+[](GtkComboBox*, gpointer d) { ((CropDialog*)d)->applyAspect(); }), this);
    gtk_box_pack_start(GTK_BOX(bar), bevelButton("Whole picture", [this] { whole(); }), FALSE, FALSE, 0);
    GtkWidget* cancel = bevelButton("Cancel", [this] { close(); });
    GtkWidget* okb = bevelButton("OK", [this] { ok(); });
    gtk_widget_set_size_request(cancel, 80, -1);
    gtk_widget_set_size_request(okb, 80, -1);
    gtk_box_pack_end(GTK_BOX(bar), cancel, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(bar), okb, FALSE, FALSE, 4);

    Json c = el_.get("crop");
    double cr[4] = {0, 0, 1, 1};
    if (c.truthy() && c.isArray() && c.size() == 4)
        for (int i = 0; i < 4; i++) cr[i] = c.at(i).asDouble();
    box_[0] = cr[0] * dw_;
    box_[1] = cr[1] * dh_;
    box_[2] = cr[2] * dw_;
    box_[3] = cr[3] * dh_;

    g_signal_connect(area_, "draw", WMCB(+[](GtkWidget*, cairo_t* cr, gpointer d) -> gboolean {
                         ((CropDialog*)d)->draw(cr);
                         return TRUE;
                     }),
                     this);
    g_signal_connect(area_, "button-press-event", WMCB(+[](GtkWidget*, GdkEventButton* e, gpointer d) -> gboolean {
                         auto* self = (CropDialog*)d;
                         if (e->button != 1) return FALSE;
                         Act a{self->where(e->x, e->y), e->x - self->m_, e->y - self->m_, {}};
                         std::copy(self->box_, self->box_ + 4, a.b);
                         self->act_ = a;
                         return TRUE;
                     }),
                     this);
    g_signal_connect(area_, "button-release-event", WMCB(+[](GtkWidget*, GdkEventButton*, gpointer d) -> gboolean {
                         ((CropDialog*)d)->act_.reset();
                         return TRUE;
                     }),
                     this);
    g_signal_connect(area_, "motion-notify-event", WMCB(+[](GtkWidget* w, GdkEventMotion* e, gpointer d) -> gboolean {
                         auto* self = (CropDialog*)d;
                         if (!self->act_) {
                             std::string wh = self->where(e->x, e->y);
                             const char* name = wh == "nw" ? "nw-resize" : wh == "ne" ? "ne-resize" : wh == "sw" ? "sw-resize"
                                                : wh == "se" ? "se-resize" : wh == "move" ? "move" : "crosshair";
                             GdkCursor* cur = gdk_cursor_new_from_name(gtk_widget_get_display(w), name);
                             gdk_window_set_cursor(gtk_widget_get_window(w), cur);
                             if (cur) g_object_unref(cur);
                             return TRUE;
                         }
                         Act& a = *self->act_;
                         double x = std::max(0.0, std::min((double)self->dw_, e->x - self->m_));
                         double y = std::max(0.0, std::min((double)self->dh_, e->y - self->m_));
                         if (a.mode == "move") {
                             double dx = x - a.sx, dy = y - a.sy;
                             double nb[4] = {a.b[0] + dx, a.b[1] + dy, a.b[2] + dx, a.b[3] + dy};
                             self->clamp(nb, true);
                             std::copy(nb, nb + 4, self->box_);
                         } else {
                             double ax, ay;
                             if (a.mode == "new") {
                                 ax = a.sx;
                                 ay = a.sy;
                             } else {  // the opposite corner stays put
                                 ax = a.mode.find('w') != std::string::npos ? a.b[2] : a.b[0];
                                 ay = a.mode.find('n') != std::string::npos ? a.b[3] : a.b[1];
                             }
                             double r = self->ratio();
                             if (r) {
                                 double rd = r * self->dh_ / self->dw_ * self->sw_ / self->sh_;
                                 double ww = std::fabs(x - ax), hh = std::fabs(y - ay);
                                 if (ww / std::max(1.0, hh) > rd)
                                     ww = hh * rd;
                                 else
                                     hh = ww / rd;
                                 x = ax + (x >= ax ? ww : -ww);
                                 y = ay + (y >= ay ? hh : -hh);
                             }
                             double nb[4] = {std::min(ax, x), std::min(ay, y), std::max(ax, x), std::max(ay, y)};
                             self->clamp(nb, false);
                             std::copy(nb, nb + 4, self->box_);
                         }
                         self->updateLabel();
                         gtk_widget_queue_draw(self->area_);
                         return TRUE;
                     }),
                     this);
    g_signal_connect(win_, "key-press-event", WMCB(+[](GtkWidget*, GdkEventKey* e, gpointer d) -> gboolean {
                         auto* self = (CropDialog*)d;
                         if (e->keyval == GDK_KEY_Return || e->keyval == GDK_KEY_KP_Enter) {
                             self->ok();
                             return TRUE;
                         }
                         if (e->keyval == GDK_KEY_Escape) {
                             self->close();
                             return TRUE;
                         }
                         return FALSE;
                     }),
                     this);
    g_signal_connect(win_, "destroy", WMCB(+[](GtkWidget*, gpointer d) { delete (CropDialog*)d; }), this);
    updateLabel();
    gtk_widget_show_all(win_);
}

CropDialog::~CropDialog() {
    if (photo_) cairo_surface_destroy(photo_);
    if (dim_) cairo_surface_destroy(dim_);
}

double CropDialog::ratio() const {
    gchar* s = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(shape_));
    std::string v = s ? s : "";
    g_free(s);
    if (v == "Square") return 1;
    if (v == "4:3") return 4.0 / 3;
    if (v == "3:4") return 3.0 / 4;
    if (v == "16:9") return 16.0 / 9;
    if (v == "88x31") return 88.0 / 31;
    return 0;
}

void CropDialog::applyAspect() {
    double r = ratio();
    if (!r) return;
    double x0 = box_[0], y0 = box_[1], x1 = box_[2], y1 = box_[3];
    double rd = r * dh_ / dw_ * sw_ / sh_;  // ratio in screen pixels
    double w = x1 - x0, h = y1 - y0;
    if (w / std::max(1.0, h) > rd)
        w = h * rd;
    else
        h = w / rd;
    double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    double nb[4] = {cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2};
    clamp(nb, true);
    std::copy(nb, nb + 4, box_);
    updateLabel();
    gtk_widget_queue_draw(area_);
}

void CropDialog::whole() {
    gtk_combo_box_set_active(GTK_COMBO_BOX(shape_), 0);
    box_[0] = box_[1] = 0;
    box_[2] = dw_;
    box_[3] = dh_;
    updateLabel();
    gtk_widget_queue_draw(area_);
}

void CropDialog::clamp(double* b, bool move) {
    if (move) {  // keep the size, slide back inside
        double w = std::min(b[2] - b[0], (double)dw_), h = std::min(b[3] - b[1], (double)dh_);
        double x0 = std::max(0.0, std::min(b[0], dw_ - w)), y0 = std::max(0.0, std::min(b[1], dh_ - h));
        b[0] = x0;
        b[1] = y0;
        b[2] = x0 + w;
        b[3] = y0 + h;
        return;
    }
    b[0] = std::max(0.0, std::min(b[0], (double)dw_));
    b[1] = std::max(0.0, std::min(b[1], (double)dh_));
    b[2] = std::max(0.0, std::min(b[2], (double)dw_));
    b[3] = std::max(0.0, std::min(b[3], (double)dh_));
}

void CropDialog::updateLabel() {
    int x0 = pyRound(box_[0]), y0 = pyRound(box_[1]), x1 = pyRound(box_[2]), y1 = pyRound(box_[3]);
    double sx = (double)sw_ / dw_, sy = (double)sh_ / dh_;
    std::string t = "Keeping " + std::to_string(pyRound((x1 - x0) * sx)) + " x " + std::to_string(pyRound((y1 - y0) * sy)) +
                    " pixels of " + std::to_string(sw_) + " x " + std::to_string(sh_);
    gtk_label_set_text(GTK_LABEL(sizeLbl_), t.c_str());
}

void CropDialog::draw(cairo_t* cr) {
    setRgb(cr, "#808080");
    cairo_paint(cr);
    cairo_set_source_surface(cr, dim_, m_, m_);
    cairo_paint(cr);
    int x0 = pyRound(box_[0]), y0 = pyRound(box_[1]), x1 = pyRound(box_[2]), y1 = pyRound(box_[3]);
    if (x1 - x0 >= 1 && y1 - y0 >= 1) {  // the kept part shows bright; the rest stays dimmed
        cairo_save(cr);
        cairo_rectangle(cr, m_ + x0, m_ + y0, x1 - x0, y1 - y0);
        cairo_clip(cr);
        cairo_set_source_surface(cr, photo_, m_, m_);
        cairo_paint(cr);
        cairo_restore(cr);
    }
    cairo_set_line_width(cr, 1);
    setRgb(cr, "#ffffff");
    cairo_rectangle(cr, m_ + x0 + 0.5, m_ + y0 + 0.5, x1 - x0, y1 - y0);
    cairo_stroke(cr);
    setRgb(cr, "#000000");
    double dash[] = {4, 4};
    cairo_set_dash(cr, dash, 2, 0);
    cairo_rectangle(cr, m_ + x0 + 0.5, m_ + y0 + 0.5, x1 - x0, y1 - y0);
    cairo_stroke(cr);
    cairo_set_dash(cr, nullptr, 0, 0);
    for (auto [hx, hy] : {std::pair{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}}) {
        cairo_rectangle(cr, m_ + hx - 4 + 0.5, m_ + hy - 4 + 0.5, 8, 8);
        setRgb(cr, NAVY);
        cairo_fill_preserve(cr);
        setRgb(cr, WHITE);
        cairo_stroke(cr);
    }
}

std::string CropDialog::where(double ex, double ey) const {
    double x = ex - m_, y = ey - m_;
    double x0 = box_[0], y0 = box_[1], x1 = box_[2], y1 = box_[3];
    std::pair<const char*, std::pair<double, double>> cs[] = {
        {"nw", {x0, y0}}, {"ne", {x1, y0}}, {"sw", {x0, y1}}, {"se", {x1, y1}}};
    for (auto& [name, pt] : cs)
        if (std::fabs(x - pt.first) <= 7 && std::fabs(y - pt.second) <= 7) return name;
    if (x0 < x && x < x1 && y0 < y && y < y1) return "move";
    return "new";
}

static double round4(double v) { return std::nearbyint(v * 10000) / 10000; }

void CropDialog::ok() {
    double x0 = box_[0], y0 = box_[1], x1 = box_[2], y1 = box_[3];
    if (x1 - x0 < 2 || y1 - y0 < 2) {
        gtk_widget_error_bell(win_);
        return;
    }
    Json crop = Json::array({round4(x0 / dw_), round4(y0 / dh_), round4(x1 / dw_), round4(y1 / dh_)});
    if (crop.at(2).asDouble() > .999 && crop.at(3).asDouble() > .999 && crop.at(0).asDouble() < .001 &&
        crop.at(1).asDouble() < .001)
        crop = Json::array({0, 0, 1, 1});
    Json el = el_;
    App* app = app_;
    close();  // deletes this
    Json old = el.get("crop");
    if (!old.truthy()) old = Json::array({0, 0, 1, 1});
    if (crop == old) return;
    app->pushUndo();
    el.set("crop", crop);
    app->keepShape(el);
    app->grow(el);
    app->markDirty();
    app->redraw();
    g_idle_add(
        [](gpointer d) -> gboolean {
            ((App*)d)->showProps();
            return G_SOURCE_REMOVE;
        },
        app);
    app->hint("Cropped. (Ctrl+Z to undo, or Crop... > Whole picture)");
}

void openCropDialog(App* app, Json el) {
    try {
        new CropDialog(app, std::move(el));
    } catch (const std::exception& ex) {
        showError(app->window(), std::string("Couldn't open that picture:\n") + ex.what());
    }
}

}  // namespace wm::gui
