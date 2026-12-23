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

#include "stamp-ask-items.h"

#include <glib/gi18n.h>
#include <json-glib/json-glib.h>
#include <string.h>

void
stamp_ask_item_free (StampAskItem *item)
{
  if (!item)
    return;

  g_free (item->title);
  g_free (item);
}

static gchar *
clean_title (const gchar *text)
{
  GString *out = g_string_new (NULL);
  gboolean space = FALSE;
  g_autofree gchar *clipped = NULL;
  glong length;

  if (!text || !g_utf8_validate (text, -1, NULL))
    return g_string_free (out, FALSE);

  for (const gchar *p = text; *p; p = g_utf8_next_char (p)) {
    gunichar c = g_utf8_get_char (p);

    if (g_unichar_isspace (c) || g_unichar_iscntrl (c)) {
      space = out->len > 0;
      continue;
    }

    if (space)
      g_string_append_c (out, ' ');
    space = FALSE;
    g_string_append_unichar (out, c);
  }

  length = g_utf8_strlen (out->str, -1);
  if (length > STAMP_ASK_MAX_TITLE) {
    clipped = g_strndup (out->str, g_utf8_offset_to_pointer (out->str, STAMP_ASK_MAX_TITLE) - out->str);
    g_string_assign (out, clipped);
  }

  return g_string_free (out, FALSE);
}

static gboolean
parse_digits (const gchar *text,
              gint         digits,
              gint        *value)
{
  *value = 0;

  for (gint i = 0; i < digits; i++) {
    if (!g_ascii_isdigit (text[i]))
      return FALSE;
    *value = *value * 10 + (text[i] - '0');
  }

  return TRUE;
}

static gboolean
parse_date (const gchar *text,
            StampAskItem *item)
{
  if (!text || strlen (text) != 10 || text[4] != '-' || text[7] != '-')
    return FALSE;

  if (!parse_digits (text, 4, &item->year) || !parse_digits (text + 5, 2, &item->month) || !parse_digits (text + 8, 2, &item->day))
    return FALSE;

  return item->year >= 1970 && item->year <= 2200 && g_date_valid_dmy (item->day, item->month, item->year);
}

static gboolean
parse_time (const gchar *text,
            StampAskItem *item)
{
  if (!text || strlen (text) != 5 || text[2] != ':')
    return FALSE;

  if (!parse_digits (text, 2, &item->hour) || !parse_digits (text + 3, 2, &item->minute))
    return FALSE;

  return item->hour < 24 && item->minute < 60;
}

static const gchar *
member_string (JsonObject *object,
               const gchar *name)
{
  JsonNode *node = json_object_get_member (object, name);

  if (!node || json_node_get_node_type (node) != JSON_NODE_VALUE || json_node_get_value_type (node) != G_TYPE_STRING)
    return NULL;

  return json_node_get_string (node);
}

GPtrArray *
stamp_ask_items_parse (const gchar *reply)
{
  GPtrArray *items = g_ptr_array_new_with_free_func ((GDestroyNotify) stamp_ask_item_free);
  g_autoptr (JsonParser) parser = json_parser_new ();
  g_autofree gchar *slice = NULL;
  const gchar *start;
  const gchar *end;
  JsonNode *root;
  JsonArray *array;

  if (!reply)
    return items;

  start = strchr (reply, '[');
  end = strrchr (reply, ']');
  if (!start || !end || end < start)
    return items;

  slice = g_strndup (start, end - start + 1);
  if (!json_parser_load_from_data (parser, slice, -1, NULL))
    return items;

  root = json_parser_get_root (parser);
  if (!root || json_node_get_node_type (root) != JSON_NODE_ARRAY)
    return items;

  array = json_node_get_array (root);
  for (guint i = 0; i < json_array_get_length (array) && items->len < STAMP_ASK_MAX_ITEMS; i++) {
    JsonNode *node = json_array_get_element (array, i);
    JsonObject *object;
    const gchar *kind;
    const gchar *date;
    const gchar *time;
    StampAskItem *item;

    if (json_node_get_node_type (node) != JSON_NODE_OBJECT)
      continue;

    object = json_node_get_object (node);
    kind = member_string (object, "kind");
    date = member_string (object, "date");
    time = member_string (object, "time");

    item = g_new0 (StampAskItem, 1);
    if (g_strcmp0 (kind, "event") == 0)
      item->kind = STAMP_ASK_ITEM_EVENT;
    else if (g_strcmp0 (kind, "task") == 0)
      item->kind = STAMP_ASK_ITEM_TASK;
    else {
      stamp_ask_item_free (item);
      continue;
    }

    item->title = clean_title (member_string (object, "title"));
    item->has_date = parse_date (date, item);
    item->has_time = item->has_date && parse_time (time, item);

    /* An event is something at a date; a title is needed for anything */
    if (!*item->title || (item->kind == STAMP_ASK_ITEM_EVENT && !item->has_date)) {
      stamp_ask_item_free (item);
      continue;
    }

    g_ptr_array_add (items, item);
  }

  return items;
}

gchar *
stamp_ask_item_describe_when (const StampAskItem *item)
{
  g_autoptr (GDateTime) when = NULL;

  if (!item->has_date)
    return g_strdup ("");

  when = g_date_time_new_local (item->year, item->month, item->day, item->has_time ? item->hour : 0, item->has_time ? item->minute : 0, 0);
  if (!when)
    return g_strdup ("");

  return item->has_time ? g_date_time_format (when, "%a %-e %b %Y, %H:%M") : g_date_time_format (when, "%a %-e %b %Y");
}

static gchar *
escape_text (const gchar *text)
{
  GString *out = g_string_new (NULL);

  for (const gchar *p = text; *p; p++) {
    if (*p == '\\' || *p == ';' || *p == ',')
      g_string_append_c (out, '\\');
    g_string_append_c (out, *p);
  }

  return g_string_free (out, FALSE);
}

gchar *
stamp_ask_item_to_ics (const StampAskItem *item,
                       const gchar        *uid,
                       const gchar        *stamp)
{
  g_autofree gchar *summary = escape_text (item->title);
  GString *ics = g_string_new (NULL);
  const gchar *component = item->kind == STAMP_ASK_ITEM_EVENT ? "VEVENT" : "VTODO";
  g_autofree gchar *day = item->has_date ? g_strdup_printf ("%04d%02d%02d", item->year, item->month, item->day) : NULL;
  g_autofree gchar *moment = item->has_time ? g_strdup_printf ("%sT%02d%02d00", day, item->hour, item->minute) : NULL;

  g_string_append_printf (ics, "BEGIN:%s\r\nUID:%s\r\nDTSTAMP:%s\r\nSUMMARY:%s\r\n", component, uid, stamp, summary);

  if (item->kind == STAMP_ASK_ITEM_EVENT) {
    if (item->has_time) {
      g_autoptr (GDateTime) begin = g_date_time_new_local (item->year, item->month, item->day, item->hour, item->minute, 0);
      g_autoptr (GDateTime) end = g_date_time_add_hours (begin, 1);
      g_autofree gchar *end_text = g_date_time_format (end, "%Y%m%dT%H%M%S");

      g_string_append_printf (ics, "DTSTART:%s\r\nDTEND:%s\r\n", moment, end_text);
    } else {
      g_autoptr (GDateTime) first = g_date_time_new_local (item->year, item->month, item->day, 0, 0, 0);
      g_autoptr (GDateTime) next = g_date_time_add_days (first, 1);
      g_autofree gchar *next_day = g_date_time_format (next, "%Y%m%d");

      g_string_append_printf (ics, "DTSTART;VALUE=DATE:%s\r\nDTEND;VALUE=DATE:%s\r\n", day, next_day);
    }
  } else {
    g_string_append (ics, "STATUS:NEEDS-ACTION\r\n");
    if (item->has_time)
      g_string_append_printf (ics, "DUE:%s\r\n", moment);
    else if (item->has_date)
      g_string_append_printf (ics, "DUE;VALUE=DATE:%s\r\n", day);
  }

  g_string_append (ics, "DESCRIPTION:Added from a message with Ask\r\n");
  g_string_append_printf (ics, "END:%s\r\n", component);

  return g_string_free (ics, FALSE);
}
