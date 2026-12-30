// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 gtty contributors
#pragma once
#include <adwaita.h>

#include <functional>

#include "core/log/logbook.h"

namespace gtty {

// Shows (or raises) the non-modal logbook viewer and editor window.
// `onChanged` runs after a QSO is updated or deleted.
GtkWidget* showLogDialog(GtkWidget* parent, Logbook& log, std::function<void()> onChanged);

// Reloads the QSO list in an open logbook window (e.g. after logging a new QSO).
void refreshLogDialog(GtkWidget* win);

}  // namespace gtty
