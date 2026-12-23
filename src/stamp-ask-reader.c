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

struct _StampAskReader {
  GtkBox parent_instance;

  MarbleAskPanel *panel;
  GtkWidget *mode_buttons[3];

  /* Dates and tasks: found by the model, added one by one by the person */
  GtkWidget *items_section;
  GtkWidget *items_button;
  GtkWidget *items_status;
  GtkWidget *items_list;
  GtkWidget *items_scroll;
  GCancellable *items_cancel;
  MarbleModelsClient *client;
  ESourceRegistry *registry;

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
  MarbleAskPanelContextDone done;
  gpointer done_target;
} PendingContext;

static void
on_source_text (const gchar *text,
                gpointer     user_data)
{
  PendingContext *pending = user_data;

  /* With nothing to read the model would answer from nothing: say so, so it does not make something up */
  pending->done ((text && *text) ? text : "(No message text is available.)", pending->done_target);
  g_free (pending);
}

static void
on_context (MarbleAskPanelContextDone done,
            gpointer                  done_target,
            gpointer                  user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);
  PendingContext *pending = g_new0 (PendingContext, 1);

  pending->done = done;
  pending->done_target = done_target;

  if (!self->source) {
    on_source_text (NULL, pending);
    return;
  }

  self->source (self->mode == STAMP_ASK_READER_MESSAGE, on_source_text, pending, self->source_data);
}

static void
on_accepted (MarbleAskPanel *panel,
             const gchar    *text,
             gpointer        user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);

  if (self->mode == STAMP_ASK_READER_REPLY)
    g_signal_emit (self, signals[REPLY_DRAFTED], 0, text);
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

/* Dates and tasks. The model reads the messages and suggests entries; each one has its own button, and only that button
 * puts anything in the calendar or in Tasks. */

static void
clear_items (StampAskReader *self)
{
  GtkWidget *child;

  if (self->items_cancel)
    g_cancellable_cancel (self->items_cancel);
  g_clear_object (&self->items_cancel);

  if (!self->items_list)
    return;

  while ((child = gtk_widget_get_first_child (self->items_list)))
    gtk_list_box_remove (GTK_LIST_BOX (self->items_list), child);

  gtk_widget_set_visible (self->items_scroll, FALSE);
  gtk_widget_set_visible (self->items_status, FALSE);
  gtk_widget_set_sensitive (self->items_button, TRUE);
}

static void
set_items_status (StampAskReader *self,
                  const gchar    *text)
{
  gtk_label_set_label (GTK_LABEL (self->items_status), text);
  gtk_widget_set_visible (self->items_status, text && *text);
}

typedef struct {
  StampAskReader *self;
  GtkWidget *button;
  GtkWidget *note;
} AddRequest;

static void
on_item_added (GObject      *source,
               GAsyncResult *res,
               gpointer      user_data)
{
  AddRequest *request = user_data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *uid = stamp_ask_item_add_finish (res, &error);

  if (uid) {
    gtk_button_set_label (GTK_BUTTON (request->button), _("Added"));
  } else if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
    gtk_widget_set_sensitive (request->button, TRUE);
    gtk_label_set_label (GTK_LABEL (request->note), error->message);
    gtk_widget_set_visible (request->note, TRUE);
  }

  g_object_unref (request->button);
  g_object_unref (request->note);
  g_object_unref (request->self);
  g_free (request);
}

static void
on_item_button_clicked (GtkButton *button,
                        gpointer   user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);
  StampAskItem *item = g_object_get_data (G_OBJECT (button), "item");
  AddRequest *request;

  gtk_widget_set_sensitive (GTK_WIDGET (button), FALSE);
  request = g_new0 (AddRequest, 1);
  request->self = g_object_ref (self);
  request->button = GTK_WIDGET (g_object_ref (button));
  request->note = GTK_WIDGET (g_object_ref (g_object_get_data (G_OBJECT (button), "note")));
  gtk_widget_set_visible (request->note, FALSE);
  stamp_ask_item_add_async (self->registry, item, NULL, on_item_added, request);
}

static GtkWidget *
make_item_row (StampAskReader *self,
               StampAskItem   *item)
{
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *text = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  GtkWidget *title = gtk_label_new (item->title);
  GtkWidget *note = gtk_label_new ("");
  g_autofree gchar *when = stamp_ask_item_describe_when (item);
  GtkWidget *button = gtk_button_new_with_label (item->kind == STAMP_ASK_ITEM_EVENT ? _("Add to Calendar") : _("Add to Tasks"));

  gtk_widget_set_margin_top (row, 6);
  gtk_widget_set_margin_bottom (row, 6);
  gtk_widget_set_margin_start (row, 4);
  gtk_widget_set_margin_end (row, 4);
  gtk_widget_set_hexpand (text, TRUE);
  gtk_label_set_xalign (GTK_LABEL (title), 0);
  gtk_label_set_wrap (GTK_LABEL (title), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (title), PANGO_WRAP_WORD_CHAR);
  gtk_box_append (GTK_BOX (text), title);

  if (*when) {
    g_autofree gchar *line = item->kind == STAMP_ASK_ITEM_TASK ? g_strdup_printf (_("Due %s"), when) : g_strdup (when);
    GtkWidget *label = gtk_label_new (line);

    gtk_label_set_xalign (GTK_LABEL (label), 0);
    gtk_widget_add_css_class (label, "dim-label");
    gtk_widget_add_css_class (label, "caption");
    gtk_box_append (GTK_BOX (text), label);
  }

  gtk_label_set_xalign (GTK_LABEL (note), 0);
  gtk_label_set_wrap (GTK_LABEL (note), TRUE);
  gtk_widget_add_css_class (note, "error");
  gtk_widget_add_css_class (note, "caption");
  gtk_widget_set_visible (note, FALSE);
  gtk_box_append (GTK_BOX (text), note);

  gtk_widget_set_valign (button, GTK_ALIGN_CENTER);
  g_object_set_data_full (G_OBJECT (button), "item", item, (GDestroyNotify) stamp_ask_item_free);
  g_object_set_data (G_OBJECT (button), "note", note);
  g_signal_connect (button, "clicked", G_CALLBACK (on_item_button_clicked), self);

  gtk_box_append (GTK_BOX (row), text);
  gtk_box_append (GTK_BOX (row), button);
  return row;
}

static void
show_items (StampAskReader *self,
            const gchar    *reply)
{
  g_autoptr (GPtrArray) items = stamp_ask_items_parse (reply);

  gtk_widget_set_sensitive (self->items_button, TRUE);

  if (items->len == 0) {
    set_items_status (self, _("Nothing to add was found."));
    return;
  }

  set_items_status (self, NULL);
  for (guint i = 0; i < items->len; i++) {
    /* The row owns the item from here */
    StampAskItem *item = g_ptr_array_steal_index (items, 0);

    gtk_list_box_append (GTK_LIST_BOX (self->items_list), make_item_row (self, item));
  }
  gtk_widget_set_visible (self->items_scroll, TRUE);
}

typedef struct {
  StampAskReader *self;
  GCancellable *cancel;
  gchar *prompt;
} FindRequest;

static void
find_request_free (FindRequest *request)
{
  g_object_unref (request->self);
  g_object_unref (request->cancel);
  g_free (request->prompt);
  g_free (request);
}

static void
on_items_answer (GObject      *source,
                 GAsyncResult *res,
                 gpointer      user_data)
{
  FindRequest *request = user_data;
  StampAskReader *self = request->self;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *reply = marble_models_client_ask_finish (MARBLE_MODELS_CLIENT (source), res, &error);

  if (g_cancellable_is_cancelled (request->cancel)) {
    find_request_free (request);
    return;
  }

  if (reply) {
    show_items (self, reply);
  } else {
    gtk_widget_set_sensitive (self->items_button, TRUE);
    set_items_status (self, error->message);
    if (g_error_matches (error, MARBLE_MODELS_ERROR, MARBLE_MODELS_ERROR_DISABLED))
      marble_ai_gate_refresh (marble_ai_gate_get_default ());
  }

  find_request_free (request);
}

static void
on_items_model (GObject      *source,
                GAsyncResult *res,
                gpointer      user_data)
{
  FindRequest *request = user_data;
  StampAskReader *self = request->self;
  g_autoptr (GError) error = NULL;
  g_autoptr (MarbleChatModel) model = marble_models_client_find_chat_model_finish (MARBLE_MODELS_CLIENT (source), res, &error);

  if (g_cancellable_is_cancelled (request->cancel)) {
    find_request_free (request);
    return;
  }

  if (!model) {
    gtk_widget_set_sensitive (self->items_button, TRUE);
    set_items_status (self, error->message);
    find_request_free (request);
    return;
  }

  /* Just the instructions and the text: the model is given no tools */
  marble_models_client_ask (self->client, model, STAMP_ASK_ITEMS_PROMPT, request->prompt, NULL, NULL, request->cancel,
                            on_items_answer, request);
}

static void
on_items_source_text (const gchar *text,
                      gpointer     user_data)
{
  FindRequest *request = user_data;
  StampAskReader *self = request->self;
  g_autoptr (GDateTime) today = g_date_time_new_now_local ();
  g_autofree gchar *day = g_date_time_format (today, "%A %Y-%m-%d");

  if (g_cancellable_is_cancelled (request->cancel)) {
    find_request_free (request);
    return;
  }

  request->prompt = g_strdup_printf ("Today is %s. List the dates and tasks in these messages.\n\n---\n%s", day,
                                     (text && *text) ? text : "(No message text is available.)");
  marble_models_client_find_chat_model (self->client, request->cancel, on_items_model, request);
}

static void
on_find_items (GtkButton *button,
               gpointer   user_data)
{
  StampAskReader *self = STAMP_ASK_READER (user_data);
  FindRequest *request;

  clear_items (self);
  self->items_cancel = g_cancellable_new ();
  gtk_widget_set_sensitive (self->items_button, FALSE);
  set_items_status (self, _("Looking…"));

  request = g_new0 (FindRequest, 1);
  request->self = g_object_ref (self);
  request->cancel = g_object_ref (self->items_cancel);

  if (self->source)
    self->source (self->mode == STAMP_ASK_READER_MESSAGE, on_items_source_text, request, self->source_data);
  else
    on_items_source_text (NULL, request);
}

void
stamp_ask_reader_set_registry (StampAskReader  *self,
                               ESourceRegistry *registry)
{
  g_return_if_fail (STAMP_IS_ASK_READER (self));

  g_set_object (&self->registry, registry);
}

static void
build_items_section (StampAskReader *self)
{
  GtkWidget *head = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *title = gtk_label_new (_("Dates and tasks"));

  self->items_section = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_margin_start (self->items_section, 14);
  gtk_widget_set_margin_end (self->items_section, 14);
  gtk_widget_set_margin_bottom (self->items_section, 12);

  gtk_widget_add_css_class (title, "heading");
  gtk_widget_set_hexpand (title, TRUE);
  gtk_label_set_xalign (GTK_LABEL (title), 0);
  self->items_button = gtk_button_new_with_label (_("Find"));
  gtk_widget_set_tooltip_text (self->items_button, _("Find dates and tasks in these messages. Nothing is added until you press the button next to one."));
  g_signal_connect (self->items_button, "clicked", G_CALLBACK (on_find_items), self);
  gtk_box_append (GTK_BOX (head), title);
  gtk_box_append (GTK_BOX (head), self->items_button);

  self->items_status = gtk_label_new ("");
  gtk_label_set_xalign (GTK_LABEL (self->items_status), 0);
  gtk_label_set_wrap (GTK_LABEL (self->items_status), TRUE);
  gtk_widget_set_visible (self->items_status, FALSE);

  self->items_list = gtk_list_box_new ();
  gtk_list_box_set_selection_mode (GTK_LIST_BOX (self->items_list), GTK_SELECTION_NONE);
  gtk_widget_add_css_class (self->items_list, "boxed-list");
  self->items_scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (self->items_scroll), self->items_list);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (self->items_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (self->items_scroll), TRUE);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (self->items_scroll), 220);
  gtk_widget_set_visible (self->items_scroll, FALSE);

  gtk_box_append (GTK_BOX (self->items_section), head);
  gtk_box_append (GTK_BOX (self->items_section), self->items_status);
  gtk_box_append (GTK_BOX (self->items_section), self->items_scroll);
  gtk_box_append (GTK_BOX (self), self->items_section);
}


static void
apply_mode (StampAskReader     *self,
            StampAskReaderMode  mode)
{
  self->mode = mode;
  marble_ask_panel_clear (self->panel);
  if (self->items_section) {
    clear_items (self);
    gtk_widget_set_visible (self->items_section, mode != STAMP_ASK_READER_REPLY);
  }
  marble_ask_panel_clear_quick_asks (self->panel);

  if (mode == STAMP_ASK_READER_REPLY) {
    marble_ask_panel_set_read_only (self->panel, FALSE);
    marble_ask_panel_set_system_prompt (self->panel, STAMP_ASK_REPLY_PROMPT);
    marble_ask_panel_set_hint (self->panel, _("What should the reply say?"));
    marble_ask_panel_set_accept_label (self->panel, _("Open Reply"));
    add_quick_ask (self->panel, _("Say yes"), _("Say yes, and thank them."), TRUE);
    add_quick_ask (self->panel, _("Say no"), _("Politely say no."), TRUE);
    add_quick_ask (self->panel, _("Need more time"), _("Say I need a little more time and will get back to them."), TRUE);
    add_quick_ask (self->panel, _("Ask a question"), _("Ask what else I need to know before I can answer."), TRUE);
  } else {
    marble_ask_panel_set_read_only (self->panel, TRUE);
    marble_ask_panel_set_system_prompt (self->panel, STAMP_ASK_READ_PROMPT);
    marble_ask_panel_set_hint (self->panel, mode == STAMP_ASK_READER_MESSAGE ? _("Ask about this message…") : _("Ask about this conversation…"));
    add_quick_ask (self->panel, _("Summarize"),
                   mode == STAMP_ASK_READER_MESSAGE ? _("Summarize this message in a few sentences.") : _("Summarize this conversation in a few sentences."),
                   FALSE);
    add_quick_ask (self->panel, _("Translate"), _("Translate the latest message into English."), FALSE);
    add_quick_ask (self->panel, _("Is it safe?"), _("Does the latest message look like a scam or phishing? Give the reasons."), FALSE);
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
  clear_items (self);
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

  if (self->items_cancel)
    g_cancellable_cancel (self->items_cancel);
  g_clear_object (&self->items_cancel);
  g_clear_object (&self->client);
  g_clear_object (&self->registry);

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
  self->panel = marble_ask_panel_new ();
  gtk_widget_set_vexpand (GTK_WIDGET (self->panel), TRUE);
  gtk_box_append (GTK_BOX (self), GTK_WIDGET (self->panel));
  build_items_section (self);
  self->client = marble_models_client_new (NULL);

  marble_ask_panel_set_context_func (self->panel, on_context, self);
  g_signal_connect (self->panel, "accepted", G_CALLBACK (on_accepted), self);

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
