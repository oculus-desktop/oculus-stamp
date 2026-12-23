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

/* Dates and tasks the model asked the calendar tools for. */

#include <glib.h>

#include "stamp-ask-items.h"

static StampAskItem *
make (StampAskItemKind kind,
      const gchar     *title,
      const gchar     *when)
{
  g_autoptr (GError) error = NULL;
  StampAskItem *item = stamp_ask_item_new (kind, title, when, &error);

  g_assert_no_error (error);
  g_assert_nonnull (item);
  return item;
}

static gboolean
refused (StampAskItemKind kind,
         const gchar     *title,
         const gchar     *when)
{
  g_autoptr (GError) error = NULL;
  StampAskItem *item = stamp_ask_item_new (kind, title, when, &error);

  if (item) {
    stamp_ask_item_free (item);
    return FALSE;
  }
  g_assert_nonnull (error);
  return TRUE;
}

static void
test_new (void)
{
  g_autoptr (StampAskItem) a = make (STAMP_ASK_ITEM_EVENT, "Lunch  with Ana\n", "2026-12-25T12:00");
  g_autoptr (StampAskItem) b = make (STAMP_ASK_ITEM_TASK, "Pay invoice 4471", "2027-03-03");
  g_autoptr (StampAskItem) c = make (STAMP_ASK_ITEM_TASK, "Call back", "");
  g_autoptr (StampAskItem) d = make (STAMP_ASK_ITEM_EVENT, "With seconds and zone", "2026-12-25T12:30:15Z");

  g_assert_cmpint (a->kind, ==, STAMP_ASK_ITEM_EVENT);
  g_assert_cmpstr (a->title, ==, "Lunch with Ana");
  g_assert_true (a->has_date && a->has_time);
  g_assert_cmpint (a->year * 10000 + a->month * 100 + a->day, ==, 20261225);
  g_assert_cmpint (a->hour * 100 + a->minute, ==, 1200);
  g_assert_cmpint (b->kind, ==, STAMP_ASK_ITEM_TASK);
  g_assert_true (b->has_date);
  g_assert_false (b->has_time);
  g_assert_false (c->has_date);
  /* The local zone is UTC here */
  g_assert_cmpint (d->hour * 100 + d->minute, ==, 1230);
}

/* What reaches the tools comes from a model that read hostile mail: only well-formed items get through, and what would be
 * stored is checked as iCalendar text. */
static void
test_new_rejects (void)
{
  g_autofree gchar *huge = g_strnfill (1000, 'x');
  g_autoptr (StampAskItem) long_title = make (STAMP_ASK_ITEM_TASK, huge, NULL);

  g_assert_true (refused (STAMP_ASK_ITEM_EVENT, "No such day", "2027-02-30"));
  g_assert_true (refused (STAMP_ASK_ITEM_EVENT, "No date", ""));
  g_assert_true (refused (STAMP_ASK_ITEM_TASK, "   ", "2027-01-01"));
  g_assert_true (refused (STAMP_ASK_ITEM_TASK, NULL, "2027-01-01"));
  g_assert_true (refused (STAMP_ASK_ITEM_TASK, "Bad time", "2027-01-01T25:00"));
  g_assert_true (refused (STAMP_ASK_ITEM_TASK, "Not a date", "next friday"));
  g_assert_true (refused (STAMP_ASK_ITEM_TASK, "Far away", "9999-01-01"));
  g_assert_cmpuint (g_utf8_strlen (long_title->title, -1), ==, STAMP_ASK_MAX_TITLE);
}

static void
test_ics (void)
{
  g_autoptr (StampAskItem) first = make (STAMP_ASK_ITEM_EVENT, "A, B; C\\D\r\nBEGIN:VEVENT", "2026-12-31T23:30");
  g_autoptr (StampAskItem) second = make (STAMP_ASK_ITEM_EVENT, "All day", "2026-12-31");
  g_autoptr (StampAskItem) third = make (STAMP_ASK_ITEM_TASK, "Pay", "2027-03-03");
  g_autofree gchar *timed = stamp_ask_item_to_ics (first, "u1", "20261223T100000Z");
  g_autofree gchar *day = stamp_ask_item_to_ics (second, "u2", "20261223T100000Z");
  g_autofree gchar *todo = stamp_ask_item_to_ics (third, "u3", "20261223T100000Z");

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

  g_test_add_func ("/ask-items/new", test_new);
  g_test_add_func ("/ask-items/rejects", test_new_rejects);
  g_test_add_func ("/ask-items/ics", test_ics);

  return g_test_run ();
}
