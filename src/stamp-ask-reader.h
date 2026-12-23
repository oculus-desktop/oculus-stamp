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
#include <libedataserver/libedataserver.h>
#include <marble-7.h>

G_BEGIN_DECLS

#define STAMP_TYPE_ASK_READER (stamp_ask_reader_get_type ())

G_DECLARE_FINAL_TYPE (StampAskReader, stamp_ask_reader, STAMP, ASK_READER, GtkBox)

/* `from` and `subject` are the newest message's, and `known` (NULL-terminated, or NULL) the names and addresses in the headers
 * of the messages: what the program knows, not what the text says. `secure` is set when a message is signed or encrypted: the
 * question is then about private content. */
typedef void (*StampAskTextDone) (const gchar         *text,
                                  const gchar         *from,
                                  const gchar         *subject,
                                  const gchar * const *known,
                                  gboolean             secure,
                                  gpointer             user_data);

/* Gives the panel the text it is asked about, when the person asks and not before. `latest_only` is for the question
 * about one message; otherwise it is the whole conversation. The text can be handed over later (it is read from the
 * messages), once, from the main loop. */
typedef void (*StampAskSourceFunc) (gboolean          latest_only,
                                    StampAskTextDone  done,
                                    gpointer          done_data,
                                    gpointer          user_data);

typedef enum {
  STAMP_ASK_READER_CONVERSATION,
  STAMP_ASK_READER_MESSAGE,
  STAMP_ASK_READER_REPLY,
} StampAskReaderMode;

/* The Ask panel next to a conversation. It reads, explains and drafts, and has no tools: it cannot send, move, delete or
 * change mail. A drafted reply is only handed over with "reply-drafted", for the app to open in the compose window. */
GtkWidget *stamp_ask_reader_new (StampAskSourceFunc source,
                                 gpointer           user_data);

void stamp_ask_reader_set_mode (StampAskReader     *self,
                                StampAskReaderMode  mode);

MarbleAskPanel *stamp_ask_reader_get_panel (StampAskReader *self);

/* Where the dates and tasks it finds can be added, when the person presses the button next to one */
void stamp_ask_reader_set_registry (StampAskReader *self,
                                    ESourceRegistry *registry);

/* A different conversation was opened: whatever was answered is not about it */
void stamp_ask_reader_reset (StampAskReader *self);

/* Signal: "reply-drafted" (const gchar *text) */

G_END_DECLS
