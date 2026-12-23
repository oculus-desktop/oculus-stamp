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

#include "stamp-ask-reader.h"

#include <glib/gi18n.h>
#include <marble-core.h>

#include "stamp-ask-items-eds.h"
#include "stamp-ask-items.h"
#include "stamp-ask-text.h"
#include "stamp-ask-tools.h"

struct _StampAskReader {
  GtkBox parent_instance;

  MarbleAskPanel *panel;
  GtkWidget *mode_buttons[3];

  /* Where dates and tasks the person allows go */
  ESourceRegistry *registry;
  /* The message being answered, as the headers say */
  StampAskReplyTarget *reply_target;

  StampAskSourceFunc source;
  gpointer source_data;
  StampAskReaderMode mode;
};

G_DEFINE_FINAL_TYPE (StampAskReader, stamp_ask_reader, GTK_TYPE_BOX);

enum {
  REPLY_DRAFTED,
  LAST_SIGNAL
};

static guint signals[LAST_SIGNAL] = { 0 };

typedef struct {
  StampAskReader *self;
  MarbleAskPanelContextDone done;
  gpointer done_target;
} PendingContext;

static void
on_source_text (const gchar         *text,
                const gchar         *from,
                const gchar         *subject,
                const gchar * const *known,
                gboolean             secure,
                gpointer             user_data)
{
  PendingContext *pending = user_data;
  StampAskReader *self = pending->self;

  g_autoptr (GDateTime) today = g_date_time_new_now_local ();
  g_autofree gchar *day = g_date_time_format (today, "%A %Y-%m-%d");
  /* With nothing to read the model would answer from nothing: say so, so it does not make something up. Today's date is given so
   * "tomorrow" and "next Friday" mean something. */
  g_autofree gchar *full = g_strdup_printf ("Today is %s.\n\n%s", day, (text && *text) ? text : "(No message text is available.)");

  /* A message is outside text: a turn that read it gets no standing permissions, and nothing in it vouches for an address. The
   * sender and recipients are what the headers say. */
  g_object_set (self->reply_target, "from", from ? from : "", "subject", subject ? subject : "", "known", known, NULL);
  marble_ask_panel_set_context_known (self->panel, (gchar **) known, known ? g_strv_length ((gchar **) known) : 0);
  marble_ask_panel_set_context_source (self->panel, "a message");
  /* A signed or encrypted message is private content: the model service keeps it on this computer */
  marble_ask_panel_set_private_content (self->panel, secure);

  pending->done (full, pending->done_target);
  g_free (pending);
}

static void
on_context (MarbleAskPanelContextDone done,
            gpointer                  done_target,
            gpointer                  user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);
  PendingContext *pending = g_new0 (PendingContext, 1);

  pending->self = self;
  pending->done = done;
  pending->done_target = done_target;

  if (!self->source) {
    on_source_text (NULL, NULL, NULL, NULL, FALSE, pending);
    return;
  }

  self->source (self->mode == STAMP_ASK_READER_MESSAGE, on_source_text, pending, self->source_data);
}

/* The person accepted a reply on its card: it only opens in the compose window, addressed as an ordinary reply. They read it,
 * change it and send it themselves; no tool sends anything. */
static void
open_reply (const gchar *to,
            const gchar *cc,
            const gchar *subject,
            const gchar *body,
            gpointer     user_data)
{
  g_signal_emit (STAMP_ASK_READER (user_data), signals[REPLY_DRAFTED], 0, body);
}

static void
add_quick_ask (MarbleAskPanel *panel,
               const gchar    *label,
               const gchar    *question,
               gboolean        applies)
{
  gboolean needs = FALSE;

  marble_ask_panel_add_quick_ask (panel, label, question, applies, NULL, &needs);
}

/* Dates and tasks: the model asks Marble's calendar tools; each is a card the person allows or turns down, and can undo. These
 * add to (and take back from) the default calendar and task list through Evolution Data Server. */

typedef struct {
  StampAskAddDoneFunc done;
  gpointer done_target;
} AddRequest;

static void
on_item_added (GObject      *source,
               GAsyncResult *res,
               gpointer      user_data)
{
  AddRequest *request = user_data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *uid = stamp_ask_item_add_finish (res, &error);

  request->done (uid, uid ? NULL : error->message, request->done_target);
  g_free (request);
}

static void
add_item (gboolean            event,
          const gchar        *title,
          const gchar        *when,
          StampAskAddDoneFunc done,
          gpointer            done_target,
          gpointer            user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);
  g_autoptr (StampAskItem) item = NULL;
  g_autoptr (GError) error = NULL;
  AddRequest *request;

  item = stamp_ask_item_new (event ? STAMP_ASK_ITEM_EVENT : STAMP_ASK_ITEM_TASK, title, when, &error);
  if (!item) {
    done (NULL, error->message, done_target);
    return;
  }

  request = g_new0 (AddRequest, 1);
  request->done = done;
  request->done_target = done_target;
  stamp_ask_item_add_async (self->registry, item, NULL, on_item_added, request);
}

typedef struct {
  StampAskDoneFunc done;
  gpointer done_target;
} RemoveRequest;

static void
on_item_removed (GObject      *source,
                 GAsyncResult *res,
                 gpointer      user_data)
{
  RemoveRequest *request = user_data;

  request->done (stamp_ask_item_remove_finish (res, NULL), request->done_target);
  g_free (request);
}

static void
remove_item (const gchar      *id,
             StampAskDoneFunc  done,
             gpointer          done_target,
             gpointer          user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);
  RemoveRequest *request = g_new0 (RemoveRequest, 1);

  request->done = done;
  request->done_target = done_target;
  stamp_ask_item_remove_async (self->registry, id, NULL, on_item_removed, request);
}

void
stamp_ask_reader_set_registry (StampAskReader  *self,
                               ESourceRegistry *registry)
{
  g_return_if_fail (STAMP_IS_ASK_READER (self));

  g_set_object (&self->registry, registry);
}

static void
apply_mode (StampAskReader     *self,
            StampAskReaderMode  mode)
{
  self->mode = mode;
  marble_ask_panel_clear (self->panel);
  marble_ask_panel_clear_quick_asks (self->panel);

  if (mode == STAMP_ASK_READER_REPLY) {
    marble_ask_panel_set_read_only (self->panel, FALSE);
    marble_ask_panel_set_system_prompt (self->panel, STAMP_ASK_REPLY_PROMPT);
    marble_ask_panel_set_hint (self->panel, _("What should the reply say?"));
    /* A reply is Marble's mail.draft_reply: a card whose Accept opens the compose window. Nothing is sent. */
    marble_ask_panel_use_tools (self->panel, stamp_ask_tools_for_reply (open_reply, self, NULL, self->reply_target), "com.oculusdesktop.stamp",
                                "mail.draft_reply", "body");
    add_quick_ask (self->panel, _("Say yes"), _("Say yes, and thank them."), TRUE);
    add_quick_ask (self->panel, _("Say no"), _("Politely say no."), TRUE);
    add_quick_ask (self->panel, _("Need more time"), _("Say I need a little more time and will get back to them."), TRUE);
    add_quick_ask (self->panel, _("Ask a question"), _("Ask what else I need to know before I can answer."), TRUE);
  } else {
    marble_ask_panel_set_read_only (self->panel, TRUE);
    /* Reading: the only things the model can ask for are dates and tasks, each as a card */
    marble_ask_panel_use_tools (self->panel, stamp_ask_tools_for_reading (add_item, self, NULL, remove_item, self, NULL),
                                "com.oculusdesktop.stamp", NULL, "text");
    marble_ask_panel_set_system_prompt (self->panel, STAMP_ASK_READ_PROMPT);
    marble_ask_panel_set_hint (self->panel, mode == STAMP_ASK_READER_MESSAGE ? _("Ask about this message…") : _("Ask about this conversation…"));
    add_quick_ask (self->panel, _("Summarize"),
                   mode == STAMP_ASK_READER_MESSAGE ? _("Summarize this message in a few sentences.") : _("Summarize this conversation in a few sentences."),
                   FALSE);
    add_quick_ask (self->panel, _("Translate"), _("Translate the latest message into English."), FALSE);
    add_quick_ask (self->panel, _("Is it safe?"), _("Does the latest message look like a scam or phishing? Give the reasons."), FALSE);
    {
      gboolean needs = FALSE;

      marble_ask_panel_add_quick_ask (self->panel, _("Dates and tasks"),
                                      _("Find the dates and tasks in these messages and add each one."), FALSE, STAMP_ASK_ITEMS_PROMPT, &needs);
    }
  }
}

void
stamp_ask_reader_set_mode (StampAskReader     *self,
                           StampAskReaderMode  mode)
{
  g_return_if_fail (STAMP_IS_ASK_READER (self));
  g_return_if_fail (mode >= STAMP_ASK_READER_CONVERSATION && mode <= STAMP_ASK_READER_REPLY);

  /* The switch applies it */
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (self->mode_buttons[mode]), TRUE);
}

void
stamp_ask_reader_reset (StampAskReader *self)
{
  g_return_if_fail (STAMP_IS_ASK_READER (self));

  marble_ask_panel_clear (self->panel);
}

MarbleAskPanel *
stamp_ask_reader_get_panel (StampAskReader *self)
{
  g_return_val_if_fail (STAMP_IS_ASK_READER (self), NULL);

  return self->panel;
}

static void
on_mode_toggled (GtkToggleButton *button,
                 gpointer         user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);

  if (!gtk_toggle_button_get_active (button))
    return;

  for (guint i = 0; i < G_N_ELEMENTS (self->mode_buttons); i++) {
    if (GTK_WIDGET (button) == self->mode_buttons[i])
      apply_mode (self, (StampAskReaderMode) i);
  }
}

static void
stamp_ask_reader_dispose (GObject *object)
{
  StampAskReader *self = STAMP_ASK_READER (object);

  g_clear_object (&self->registry);
  g_clear_object (&self->reply_target);

  G_OBJECT_CLASS (stamp_ask_reader_parent_class)->dispose (object);
}

static void
stamp_ask_reader_class_init (StampAskReaderClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = stamp_ask_reader_dispose;

  /**
   * StampAskReader::reply-drafted:
   * @text: the drafted reply, as plain text
   *
   * The person took the drafted reply. Nothing has been sent: the app opens it in the compose window.
   */
  signals[REPLY_DRAFTED] = g_signal_new ("reply-drafted", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
stamp_ask_reader_init (StampAskReader *self)
{
  gtk_orientable_set_orientation (GTK_ORIENTABLE (self), GTK_ORIENTATION_VERTICAL);
  gtk_widget_add_css_class (GTK_WIDGET (self), "stamp-ask");

  /* Which messages the question is about, or a reply: three linked buttons, one of them on */
  {
    const gchar *labels[] = { _("Conversation"), _("Message"), _("Reply") };
    GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);

    gtk_widget_add_css_class (row, "linked");
    gtk_widget_set_margin_top (row, 12);
    gtk_widget_set_margin_start (row, 12);
    gtk_widget_set_margin_end (row, 12);
    gtk_widget_set_hexpand (row, TRUE);
    for (guint i = 0; i < G_N_ELEMENTS (labels); i++) {
      self->mode_buttons[i] = gtk_toggle_button_new_with_label (labels[i]);
      gtk_widget_set_hexpand (self->mode_buttons[i], TRUE);
      if (i > 0)
        gtk_toggle_button_set_group (GTK_TOGGLE_BUTTON (self->mode_buttons[i]), GTK_TOGGLE_BUTTON (self->mode_buttons[0]));
      gtk_box_append (GTK_BOX (row), self->mode_buttons[i]);
    }
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (self->mode_buttons[0]), TRUE);
    for (guint i = 0; i < G_N_ELEMENTS (labels); i++)
      g_signal_connect (self->mode_buttons[i], "toggled", G_CALLBACK (on_mode_toggled), self);
    gtk_box_append (GTK_BOX (self), row);
  }

  /* The panel hides itself when AI is off; the mode switch goes with it (see stamp_ask_reader_new) */
  self->reply_target = stamp_ask_reply_target_new ();
  self->panel = marble_ask_panel_new ();
  gtk_widget_set_vexpand (GTK_WIDGET (self->panel), TRUE);
  gtk_box_append (GTK_BOX (self), GTK_WIDGET (self->panel));

  marble_ask_panel_set_context_func (self->panel, on_context, self);

  apply_mode (self, STAMP_ASK_READER_CONVERSATION);
}

GtkWidget *
stamp_ask_reader_new (StampAskSourceFunc source,
                      gpointer           user_data)
{
  StampAskReader *self = g_object_new (STAMP_TYPE_ASK_READER, NULL);

  self->source = source;
  self->source_data = user_data;

  /* With AI off nothing of this is shown */
  g_object_bind_property (marble_ai_gate_get_default (), "available", self, "visible", G_BINDING_SYNC_CREATE);

  return GTK_WIDGET (self);
}
