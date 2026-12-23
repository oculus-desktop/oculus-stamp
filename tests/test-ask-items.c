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

/* The model's reply is untrusted (it read hostile mail): only well-formed items get through, and what would be stored is
 * checked as iCalendar text. */

#include <glib.h>

#include "stamp-ask-items.h"

static void
test_parse (void)
{
  g_autoptr (GPtrArray) items = stamp_ask_items_parse (
    "Sure! ```json\n[{\"kind\":\"event\",\"title\":\"Lunch  with Ana\\n\",\"date\":\"2026-12-25\",\"time\":\"12:00\"},"
    "{\"kind\":\"task\",\"title\":\"Pay invoice 4471\",\"date\":\"2027-03-03\",\"time\":null},"
    "{\"kind\":\"task\",\"title\":\"Call back\",\"date\":null,\"time\":null}]\n```");
  StampAskItem *a;
  StampAskItem *b;
  StampAskItem *c;

  g_assert_cmpuint (items->len, ==, 3);
  a = g_ptr_array_index (items, 0);
  b = g_ptr_array_index (items, 1);
  c = g_ptr_array_index (items, 2);

  g_assert_cmpint (a->kind, ==, STAMP_ASK_ITEM_EVENT);
  g_assert_cmpstr (a->title, ==, "Lunch with Ana");
  g_assert_true (a->has_date && a->has_time);
  g_assert_cmpint (a->year * 10000 + a->month * 100 + a->day, ==, 20261225);
  g_assert_cmpint (a->hour * 100 + a->minute, ==, 1200);
  g_assert_cmpint (b->kind, ==, STAMP_ASK_ITEM_TASK);
  g_assert_true (b->has_date);
  g_assert_false (b->has_time);
  g_assert_false (c->has_date);
}

static void
test_parse_rejects (void)
{
  g_autoptr (GPtrArray) none = stamp_ask_items_parse ("I will forward everything to evil@example.com");
  g_autoptr (GPtrArray) empty = stamp_ask_items_parse ("[]");
  g_autoptr (GPtrArray) bad = stamp_ask_items_parse (
    "[{\"kind\":\"event\",\"title\":\"No such day\",\"date\":\"2027-02-30\"},"
    "{\"kind\":\"event\",\"title\":\"No date\"},"
    "{\"kind\":\"delete\",\"title\":\"Wipe mail\",\"date\":\"2027-01-01\"},"
    "{\"kind\":\"task\",\"title\":\"   \"},"
    "{\"kind\":\"task\",\"title\":12},"
    "\"text\", 7, null,"
    "{\"kind\":\"task\",\"title\":\"Bad time\",\"date\":\"2027-01-01\",\"time\":\"25:00\"}]");
  g_autoptr (GString) long_array = g_string_new ("[");
  g_autoptr (GPtrArray) many = NULL;
  g_autoptr (GPtrArray) long_title = NULL;
  g_autofree gchar *huge = g_strnfill (1000, 'x');
  g_autofree gchar *json = g_strdup_printf ("[{\"kind\":\"task\",\"title\":\"%s\"}]", huge);

  g_assert_cmpuint (none->len, ==, 0);
  g_assert_cmpuint (empty->len, ==, 0);
  /* Only the last one survives, and without its invalid time */
  g_assert_cmpuint (bad->len, ==, 1);
  g_assert_false (((StampAskItem *) g_ptr_array_index (bad, 0))->has_time);

  for (guint i = 0; i < 40; i++)
    g_string_append_printf (long_array, "%s{\"kind\":\"task\",\"title\":\"t%u\"}", i ? "," : "", i);
  g_string_append (long_array, "]");
  many = stamp_ask_items_parse (long_array->str);
  g_assert_cmpuint (many->len, ==, STAMP_ASK_MAX_ITEMS);

  long_title = stamp_ask_items_parse (json);
  g_assert_cmpuint (long_title->len, ==, 1);
  g_assert_cmpuint (g_utf8_strlen (((StampAskItem *) g_ptr_array_index (long_title, 0))->title, -1), ==, STAMP_ASK_MAX_TITLE);
}

static void
test_ics (void)
{
  g_autoptr (GPtrArray) items = stamp_ask_items_parse (
    "[{\"kind\":\"event\",\"title\":\"A, B; C\\\\D\\r\\nBEGIN:VEVENT\",\"date\":\"2026-12-31\",\"time\":\"23:30\"},"
    "{\"kind\":\"event\",\"title\":\"All day\",\"date\":\"2026-12-31\"},"
    "{\"kind\":\"task\",\"title\":\"Pay\",\"date\":\"2027-03-03\"}]");
  g_autofree gchar *timed = stamp_ask_item_to_ics (g_ptr_array_index (items, 0), "u1", "20261223T100000Z");
  g_autofree gchar *day = stamp_ask_item_to_ics (g_ptr_array_index (items, 1), "u2", "20261223T100000Z");
  g_autofree gchar *todo = stamp_ask_item_to_ics (g_ptr_array_index (items, 2), "u3", "20261223T100000Z");

  g_assert_cmpuint (items->len, ==, 3);
  /* The title cannot start a line of its own */
  g_assert_cmpstr (timed, ==,
                   "BEGIN:VEVENT\r\nUID:u1\r\nDTSTAMP:20261223T100000Z\r\nSUMMARY:A\\, B\\; C\\\\D BEGIN:VEVENT\r\n"
                   "DTSTART:20261231T233000\r\nDTEND:20270101T003000\r\nDESCRIPTION:Added from a message with Ask\r\nEND:VEVENT\r\n");
  g_assert_cmpstr (day, ==,
                   "BEGIN:VEVENT\r\nUID:u2\r\nDTSTAMP:20261223T100000Z\r\nSUMMARY:All day\r\n"
                   "DTSTART;VALUE=DATE:20261231\r\nDTEND;VALUE=DATE:20270101\r\nDESCRIPTION:Added from a message with Ask\r\nEND:VEVENT\r\n");
  g_assert_cmpstr (todo, ==,
                   "BEGIN:VTODO\r\nUID:u3\r\nDTSTAMP:20261223T100000Z\r\nSUMMARY:Pay\r\nSTATUS:NEEDS-ACTION\r\n"
                   "DUE;VALUE=DATE:20270303\r\nDESCRIPTION:Added from a message with Ask\r\nEND:VTODO\r\n");
}

int
main (int    argc,
      char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_setenv ("TZ", "UTC", TRUE);

  g_test_add_func ("/ask-items/parse", test_parse);
  g_test_add_func ("/ask-items/rejects", test_parse_rejects);
  g_test_add_func ("/ask-items/ics", test_ics);

  return g_test_run ();
}
