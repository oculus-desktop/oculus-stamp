/*
 * Copyright 2026 Oculus Desktop
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <adwaita.h>
#include <marble-7.h>

#include "stamp-webview.h"

G_BEGIN_DECLS

#define STAMP_TYPE_ASK_WRITER (stamp_ask_writer_get_type ())

G_DECLARE_FINAL_TYPE (StampAskWriter, stamp_ask_writer, STAMP, ASK_WRITER, GtkBox)

/* The Ask panel in the compose window: shorten, fix grammar, change the tone of the selected text, or write a reply from
 * an instruction. The model only suggests. Its text goes into the message when the person presses the accept button, as
 * one editor command (so Undo takes it back); nothing is sent, saved or changed otherwise. */
GtkWidget *stamp_ask_writer_new (StampWebView *web_view);

MarbleAskPanel *stamp_ask_writer_get_panel (StampAskWriter *self);

/* The message is being signed or encrypted: what the panel sends is private content (the service keeps it on this
 * computer), the same as for a signed or encrypted message in the reader. */
void stamp_ask_writer_set_private (StampAskWriter *self,
                                   gboolean        is_private);

G_END_DECLS
