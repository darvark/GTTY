// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gtty contributors
#include "xyscope.h"

#include <algorithm>
#include <cmath>

namespace gtty {

XyScope::XyScope() {
  stack_ = gtk_stack_new();
  gtk_widget_set_halign(stack_, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(stack_, GTK_ALIGN_START);
  g_object_add_weak_pointer(G_OBJECT(stack_), reinterpret_cast<gpointer*>(&stack_));
  area_ = gtk_drawing_area_new();
  g_object_add_weak_pointer(G_OBJECT(area_), reinterpret_cast<gpointer*>(&area_));
  gtk_widget_set_size_request(area_, kSize, kSize);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area_), draw, this, nullptr);
  gtk_stack_add_named(GTK_STACK(stack_), area_, "scope");
  GtkWidget* placeholder = gtk_label_new("Scope in\nseparate window");
  gtk_widget_add_css_class(placeholder, "caption");
  gtk_stack_add_named(GTK_STACK(stack_), placeholder, "detached");
  detachAction_ = g_simple_action_new_stateful("detach-xy-scope", nullptr, g_variant_new_boolean(FALSE));
  g_signal_connect(detachAction_, "activate", G_CALLBACK(+[](GSimpleAction*, GVariant*, gpointer p) {
    auto* self = static_cast<XyScope*>(p);
    self->setDetached(!self->detachedWindow_);
  }), this);
  g_signal_connect(detachAction_, "change-state", G_CALLBACK(+[](GSimpleAction*, GVariant* state, gpointer p) {
    static_cast<XyScope*>(p)->setDetached(g_variant_get_boolean(state));
  }), this);
}

XyScope::~XyScope() {
  closeDetached();
  g_signal_handlers_disconnect_by_data(detachAction_, this);
  g_object_unref(detachAction_);
  if (area_) {
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area_), nullptr, nullptr, nullptr);
    g_object_remove_weak_pointer(G_OBJECT(area_), reinterpret_cast<gpointer*>(&area_));
  }
  if (stack_) g_object_remove_weak_pointer(G_OBJECT(stack_), reinterpret_cast<gpointer*>(&stack_));
}

void XyScope::setDetached(bool detached) {
  if (detached && !detachedWindow_) detach();
  else if (!detached && detachedWindow_) closeDetached();
}

void XyScope::detach() {
  GtkRoot* root = gtk_widget_get_root(stack_);
  if (!GTK_IS_WINDOW(root)) {
    g_warning("Cannot detach scope without a parent window");
    return;
  }
  detachedWindow_ = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(detachedWindow_), "gtty - Scope");
  gtk_window_set_default_size(GTK_WINDOW(detachedWindow_), 360, 360);
  gtk_window_set_transient_for(GTK_WINDOW(detachedWindow_), GTK_WINDOW(root));
  gtk_window_set_destroy_with_parent(GTK_WINDOW(detachedWindow_), TRUE);
  detachedArea_ = gtk_drawing_area_new();
  g_object_add_weak_pointer(G_OBJECT(detachedArea_), reinterpret_cast<gpointer*>(&detachedArea_));
  gtk_widget_set_size_request(detachedArea_, kSize, kSize);
  gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(detachedArea_), draw, this, nullptr);
  gtk_widget_set_tooltip_text(detachedArea_, gtk_widget_get_tooltip_text(area_));
  gtk_window_set_child(GTK_WINDOW(detachedWindow_), detachedArea_);
  g_signal_connect(detachedWindow_, "close-request", G_CALLBACK(+[](GtkWindow*, gpointer p) -> gboolean {
    static_cast<XyScope*>(p)->closeDetached();
    return TRUE;
  }), this);
  g_signal_connect(detachedWindow_, "destroy", G_CALLBACK(+[](GtkWidget*, gpointer p) {
    static_cast<XyScope*>(p)->detachedDestroyed();
  }), this);
  gtk_stack_set_visible_child_name(GTK_STACK(stack_), "detached");
  g_simple_action_set_state(detachAction_, g_variant_new_boolean(TRUE));
  gtk_window_present(GTK_WINDOW(detachedWindow_));
}

void XyScope::detachedDestroyed() {
  detachedWindow_ = nullptr;
  if (detachedArea_) {
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(detachedArea_), nullptr, nullptr, nullptr);
    g_object_remove_weak_pointer(G_OBJECT(detachedArea_), reinterpret_cast<gpointer*>(&detachedArea_));
    detachedArea_ = nullptr;
  }
  if (stack_) gtk_stack_set_visible_child_name(GTK_STACK(stack_), "scope");
  g_simple_action_set_state(detachAction_, g_variant_new_boolean(FALSE));
  if (area_) gtk_widget_queue_draw(area_);
}

void XyScope::closeDetached() {
  if (!detachedWindow_) return;
  GtkWidget* window = detachedWindow_;
  g_signal_handlers_disconnect_by_data(window, this);
  detachedDestroyed();
  gtk_window_destroy(GTK_WINDOW(window));
}

void XyScope::queueDraw() {
  if (area_) gtk_widget_queue_draw(area_);
  if (detachedArea_) gtk_widget_queue_draw(detachedArea_);
}

void XyScope::addPoints(const std::vector<ScopePoint>& pts) {
  for (const auto& p : pts) pts_.push_back(p);
  const size_t keep = mode_ == Mode::Phase ? kMaxVectors : kMaxPoints;
  while (pts_.size() > keep) pts_.pop_front();
  queueDraw();
}

void XyScope::setMode(Mode m) {
  if (m == mode_) return;
  mode_ = m;
  pts_.clear();
  tones_.clear();
  const char* tooltip = m == Mode::Phase
      ? "Phase scope: a signal tuned in draws an upright line; a leaning one is off frequency, a fan is noise"
      : m == Mode::Tones
      ? "Tones: a signal tuned in fills the marked places, one for each tone. Bars between the marks or outside them: off frequency, or another number of tones or bandwidth"
      : nullptr;
  gtk_widget_set_tooltip_text(area_, tooltip);
  if (detachedArea_) gtk_widget_set_tooltip_text(detachedArea_, tooltip);
  queueDraw();
}

void XyScope::setTones(const std::vector<float>& levels, int margin) {
  tones_ = levels;
  toneMargin_ = margin;
  queueDraw();
}

void XyScope::draw(GtkDrawingArea*, cairo_t* cr, int w, int h, gpointer p) {
  auto* self = static_cast<XyScope*>(p);
  int s = std::min(w, h);
  double cx = w / 2.0, cy = h / 2.0, r = s / 2.0 - 2;
  cairo_set_source_rgb(cr, 0.05, 0.08, 0.05);
  cairo_rectangle(cr, 0, 0, w, h);
  cairo_fill(cr);
  if (self->mode_ == Mode::Tones) {
    const int n = static_cast<int>(self->tones_.size());
    const double top = 6, bottom = h - 14, left = 4, step = n > 0 ? (w - 2.0 * left) / n : 0;
    for (int i = 0; i < n; ++i) {
      const bool tone = i % 2 == 0 && i >= 2 * self->toneMargin_ && i < n - 2 * self->toneMargin_;
      const double x = left + i * step, v = std::clamp(self->tones_[i], 0.f, 1.f);
      if (tone) {   // where a tone belongs
        cairo_set_source_rgba(cr, 0.3, 0.6, 0.3, 0.35);
        cairo_rectangle(cr, x, top, std::max(1.0, step - 1), bottom - top);
        cairo_fill(cr);
        cairo_set_source_rgba(cr, 0.4, 1.0, 0.4, 0.95);
      } else {
        cairo_set_source_rgba(cr, 1.0, 0.7, 0.2, 0.95);
      }
      cairo_rectangle(cr, x, bottom - v * (bottom - top), std::max(1.0, step - 1), v * (bottom - top));
      cairo_fill(cr);
    }
    cairo_set_source_rgba(cr, 1, 0.3, 0.3, 0.9);
    cairo_rectangle(cr, 4, h - 8, (w - 8) * std::clamp(self->mark_, 0.f, 1.f), 3);
    cairo_fill(cr);
    return;
  }
  // graticule
  cairo_set_source_rgba(cr, 0.3, 0.6, 0.3, 0.5);
  cairo_set_line_width(cr, 1);
  cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
  cairo_stroke(cr);
  cairo_move_to(cr, cx - r, cy); cairo_line_to(cr, cx + r, cy);
  cairo_move_to(cr, cx, cy - r); cairo_line_to(cr, cx, cy + r);
  cairo_stroke(cr);
  // trace with fading persistence
  size_t n = self->pts_.size();
  if (self->mode_ == Mode::Phase) {
    cairo_set_line_width(cr, 1.5);
    size_t i = 0;
    for (const auto& pt : self->pts_) {
      double a = 0.1 + 0.9 * (static_cast<double>(++i) / n);
      cairo_set_source_rgba(cr, 0.4, 1.0, 0.4, a);
      cairo_move_to(cr, cx, cy);
      cairo_line_to(cr, cx + std::clamp(pt.x, -1.f, 1.f) * r, cy - std::clamp(pt.y, -1.f, 1.f) * r);
      cairo_stroke(cr);
    }
  } else if (n > 1) {
    cairo_set_line_width(cr, 1.2);
    size_t i = 0;
    for (auto it = self->pts_.begin(); std::next(it) != self->pts_.end(); ++it, ++i) {
      double a = 0.15 + 0.85 * (static_cast<double>(i) / n);
      cairo_set_source_rgba(cr, 0.4, 1.0, 0.4, a);
      auto nx = std::next(it);
      cairo_move_to(cr, cx + std::clamp(it->x, -1.2f, 1.2f) * r, cy - std::clamp(it->y, -1.2f, 1.2f) * r);
      cairo_line_to(cr, cx + std::clamp(nx->x, -1.2f, 1.2f) * r, cy - std::clamp(nx->y, -1.2f, 1.2f) * r);
      cairo_stroke(cr);
    }
  }
  // mark / space level bars along the bottom
  double bw = w - 8;
  cairo_set_source_rgba(cr, 1, 0.3, 0.3, 0.9);
  cairo_rectangle(cr, 4, h - 8, bw * std::clamp(self->mark_, 0.f, 1.f), 3);
  cairo_fill(cr);
  if (self->mode_ == Mode::Phase) return;   // one signal level, no second channel
  cairo_set_source_rgba(cr, 0.3, 0.6, 1, 0.9);
  cairo_rectangle(cr, 4, h - 4, bw * std::clamp(self->space_, 0.f, 1.f), 3);
  cairo_fill(cr);
}

}  // namespace gtty
