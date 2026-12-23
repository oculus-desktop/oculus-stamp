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

#include <libecal/libecal.h>
#include <libedataserver/libedataserver.h>

#include "stamp-ask-items.h"

G_BEGIN_DECLS

/* Stores one item in the person's default calendar (an event) or default task list (a task) through Evolution Data Server.
 * Only called when they press the button for that item. */
void stamp_ask_item_add_async (ESourceRegistry    *registry,
                               const StampAskItem *item,
                               GCancellable       *cancellable,
                               GAsyncReadyCallback callback,
                               gpointer            user_data);

/* The UID of what was stored */
gchar *stamp_ask_item_add_finish (GAsyncResult  *result,
                                  GError       **error);

void stamp_ask_item_remove_async (ESourceRegistry    *registry,
                                  const gchar        *id,
                                  GCancellable       *cancellable,
                                  GAsyncReadyCallback callback,
                                  gpointer            user_data);

gboolean stamp_ask_item_remove_finish (GAsyncResult  *result,
                                       GError       **error);

G_END_DECLS
