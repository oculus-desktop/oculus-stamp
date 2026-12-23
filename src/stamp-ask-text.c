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

#include "stamp-ask-text.h"

#include <string.h>

gchar *
stamp_ask_clip_text (const gchar *text,
                     gsize        max_chars)
{
  if (!text)
    return g_strdup ("");

  if (g_utf8_strlen (text, -1) <= (glong) max_chars)
    return g_strdup (text);

  return g_strndup (text, g_utf8_offset_to_pointer (text, max_chars) - text);
}

static gboolean
is_separator_line (const gchar *line)
{
  g_autofree gchar *stripped = g_strstrip (g_strdup (line));

  if (g_str_has_prefix (stripped, "==="))
    return TRUE;

  if (strlen (stripped) >= 3) {
    for (const gchar *c = stripped; *c; c++) {
      if (*c != '-')
        return FALSE;
    }
    return TRUE;
  }

  return FALSE;
}

gchar *
stamp_ask_neutralise (const gchar *body)
{
  g_auto (GStrv) lines = NULL;
  GString *out = g_string_new (NULL);

  if (!body)
    return g_string_free (out, FALSE);

  lines = g_strsplit (body, "\n", -1);
  for (guint i = 0; lines[i]; i++) {
    if (i > 0)
      g_string_append_c (out, '\n');

    if (is_separator_line (lines[i]))
      g_string_append (out, "| ");
    g_string_append (out, lines[i]);
  }

  return g_string_free (out, FALSE);
}

gchar *
stamp_ask_format_message (const gchar *from,
                          const gchar *date,
                          const gchar *subject,
                          const gchar *body)
{
  g_autofree gchar *clean = stamp_ask_neutralise (body);
  g_autofree gchar *clipped = stamp_ask_clip_text (g_strstrip (clean), STAMP_ASK_MAX_MESSAGE);

  /* Headers are one line each: a subject cannot carry a line break that starts something of its own */
  g_autofree gchar *from_line = g_strdelimit (g_strdup (from ? from : ""), "\r\n", ' ');
  g_autofree gchar *date_line = g_strdelimit (g_strdup (date ? date : ""), "\r\n", ' ');
  g_autofree gchar *subject_line = g_strdelimit (g_strdup (subject ? subject : ""), "\r\n", ' ');

  return g_strdup_printf ("=== Message ===\nFrom: %s\nDate: %s\nSubject: %s\n\n%s",
                          from_line, date_line, subject_line, clipped);
}

gchar *
stamp_ask_join_messages (const gchar * const *messages)
{
  GPtrArray *kept = g_ptr_array_new ();
  gsize total = 0;
  GString *out = g_string_new (NULL);
  guint n = messages ? g_strv_length ((GStrv) messages) : 0;

  /* Newest first, until the room is used */
  for (guint i = n; i > 0; i--) {
    gsize len = g_utf8_strlen (messages[i - 1], -1);

    if (kept->len > 0 && total + len > STAMP_ASK_MAX_TOTAL)
      break;

    g_ptr_array_add (kept, (gpointer) messages[i - 1]);
    total += len;
  }

  for (guint i = kept->len; i > 0; i--) {
    if (out->len > 0)
      g_string_append (out, "\n\n");
    g_string_append (out, g_ptr_array_index (kept, i - 1));
  }

  g_ptr_array_free (kept, TRUE);
  return g_string_free (out, FALSE);
}

gchar *
stamp_ask_text_to_html (const gchar *text)
{
  g_auto (GStrv) lines = NULL;
  GString *out = g_string_new (NULL);

  if (!text)
    return g_string_free (out, FALSE);

  lines = g_strsplit (text, "\n", -1);
  for (guint i = 0; lines[i]; i++) {
    g_autofree gchar *escaped = g_markup_escape_text (g_strchomp (lines[i]), -1);

    if (i > 0)
      g_string_append (out, "<br/>");
    g_string_append (out, escaped);
  }

  return g_string_free (out, FALSE);
}
