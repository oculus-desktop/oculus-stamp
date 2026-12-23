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

#include "stamp-ask-writer.h"

#include <glib/gi18n.h>
#include <marble-core.h>
#include <jsc/jsc.h>

#include "stamp-ask-text.h"

struct _StampAskWriter {
  GtkBox parent_instance;

  MarbleAskPanel *panel;
  GWeakRef web_view;

  /* What was asked about, so a suggestion is not put somewhere else when the selection moved in the meantime */
  gboolean asked_about_selection;
  gchar *asked_selection;
};

G_DEFINE_FINAL_TYPE (StampAskWriter, stamp_ask_writer, GTK_TYPE_BOX);

typedef struct {
  StampAskWriter *self;
  MarbleAskPanelContextDone done;
  gpointer done_target;
} ContextRequest;

static void
context_request_finish (ContextRequest *request,
                        const gchar    *text)
{
  if (request->self->asked_about_selection) {
    g_free (request->self->asked_selection);
    request->self->asked_selection = g_strdup (text);
  }

  request->done (text, request->done_target);
  g_object_unref (request->self);
  g_free (request);
}

static void
on_selection_read (GObject      *source,
                   GAsyncResult *res,
                   gpointer      user_data)
{
  ContextRequest *request = user_data;
  g_autoptr (JSCValue) value = webkit_web_view_evaluate_javascript_finish (WEBKIT_WEB_VIEW (source), res, NULL);
  g_autofree gchar *text = NULL;

  if (value && jsc_value_is_string (value))
    text = jsc_value_to_string (value);

  context_request_finish (request, text ? text : "");
}

static void
on_body_read (GObject      *source,
              GAsyncResult *res,
              gpointer      user_data)
{
  ContextRequest *request = user_data;
  g_autofree gchar *plain = NULL;
  g_autofree gchar *html = stamp_webview_get_body_html_finish (STAMP_WEB_VIEW (source), res, &plain, NULL);
  g_autofree gchar *clean = stamp_ask_neutralise (plain);

  context_request_finish (request, g_strstrip (clean));
}

static void
on_context (MarbleAskPanelContextDone done,
            gpointer                  done_target,
            gpointer                  user_data)
{
  StampAskWriter *self = STAMP_ASK_WRITER (user_data);
  g_autoptr (StampWebView) web_view = g_weak_ref_get (&self->web_view);
  ContextRequest *request = g_new0 (ContextRequest, 1);

  request->self = g_object_ref (self);
  request->done = done;
  request->done_target = done_target;

  self->asked_about_selection = marble_ask_panel_get_needs_selection (self->panel);
  g_clear_pointer (&self->asked_selection, g_free);

  if (!web_view) {
    context_request_finish (request, "");
    return;
  }

  if (self->asked_about_selection) {
    /* Only the selection: the rest of the message is not read */
    webkit_web_view_evaluate_javascript (WEBKIT_WEB_VIEW (web_view),
                                         "(window.getSelection() || '').toString();", -1,
                                         NULL, NULL, NULL, on_selection_read, request);
  } else {
    /* To write something to go with the message: its text, which has the original quoted in a reply */
    stamp_webview_get_body_html (web_view, NULL, on_body_read, request);
  }
}

static void
put_in_message (StampAskWriter *self,
                const gchar    *text)
{
  g_autoptr (StampWebView) web_view = g_weak_ref_get (&self->web_view);
  g_autofree gchar *html = NULL;

  if (!web_view)
    return;

  html = stamp_ask_text_to_html (text);
  gtk_widget_grab_focus (GTK_WIDGET (web_view));
  stamp_web_view_execute_editor_command (web_view, "insertHTML", html);
}

typedef struct {
  StampAskWriter *self;
  gchar *text;
} Suggestion;

static void
on_selection_checked (GObject      *source,
                      GAsyncResult *res,
                      gpointer      user_data)
{
  Suggestion *suggestion = user_data;
  StampAskWriter *self = suggestion->self;
  g_autoptr (JSCValue) value = webkit_web_view_evaluate_javascript_finish (WEBKIT_WEB_VIEW (source), res, NULL);
  g_autofree gchar *now = NULL;

  if (value && jsc_value_is_string (value))
    now = jsc_value_to_string (value);

  if (g_strcmp0 (now ? now : "", self->asked_selection ? self->asked_selection : "") != 0)
    marble_ask_panel_notice (self->panel, _("The selection changed, so the suggestion was not used. Ask again."));
  else
    put_in_message (self, suggestion->text);

  g_object_unref (self);
  g_free (suggestion->text);
  g_free (suggestion);
}

static void
on_accepted (MarbleAskPanel *panel,
             const gchar    *text,
             gpointer        user_data)
{
  StampAskWriter *self = STAMP_ASK_WRITER (user_data);
  g_autoptr (StampWebView) web_view = g_weak_ref_get (&self->web_view);
  Suggestion *suggestion;

  if (!web_view)
    return;

  if (!self->asked_about_selection) {
    put_in_message (self, text);
    return;
  }

  /* If they changed the selection since asking, it is not applied, because it would land on something else */
  suggestion = g_new0 (Suggestion, 1);
  suggestion->self = g_object_ref (self);
  suggestion->text = g_strdup (text);
  webkit_web_view_evaluate_javascript (WEBKIT_WEB_VIEW (web_view), "(window.getSelection() || '').toString();", -1,
                                       NULL, NULL, NULL, on_selection_checked, suggestion);
}

MarbleAskPanel *
stamp_ask_writer_get_panel (StampAskWriter *self)
{
  g_return_val_if_fail (STAMP_IS_ASK_WRITER (self), NULL);

  return self->panel;
}

static void
stamp_ask_writer_dispose (GObject *object)
{
  StampAskWriter *self = STAMP_ASK_WRITER (object);

  g_weak_ref_clear (&self->web_view);
  g_clear_pointer (&self->asked_selection, g_free);

  G_OBJECT_CLASS (stamp_ask_writer_parent_class)->dispose (object);
}

static void
stamp_ask_writer_class_init (StampAskWriterClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = stamp_ask_writer_dispose;
}

static void
stamp_ask_writer_init (StampAskWriter *self)
{
  gboolean needs = FALSE;

  gtk_orientable_set_orientation (GTK_ORIENTABLE (self), GTK_ORIENTATION_VERTICAL);
  gtk_widget_add_css_class (GTK_WIDGET (self), "stamp-ask");
  g_weak_ref_init (&self->web_view, NULL);

  /* The panel hides itself when AI is off */
  self->panel = marble_ask_panel_new ();
  marble_ask_panel_set_hint (self->panel, _("Ask about your message…"));
  marble_ask_panel_set_accept_label (self->panel, _("Insert"));
  marble_ask_panel_set_needs_context (self->panel, TRUE);
  marble_ask_panel_set_no_context_message (self->panel, _("Select the text you want to change first."));
  marble_ask_panel_set_system_prompt (self->panel, STAMP_ASK_REWRITE_PROMPT);
  {
    const gchar *quick[] = { _("Shorten"), _("Fix grammar"), _("More formal"), _("Friendlier"), NULL };

    marble_ask_panel_set_quick_asks (self->panel, (gchar **) quick, 4);
  }
  marble_ask_panel_add_quick_ask (self->panel, _("Write a reply"),
                                  _("Write a short, polite reply to the message above."), TRUE,
                                  STAMP_ASK_COMPOSE_PROMPT, &needs);
  marble_ask_panel_set_context_func (self->panel, on_context, self);
  g_signal_connect (self->panel, "accepted", G_CALLBACK (on_accepted), self);

  gtk_widget_set_vexpand (GTK_WIDGET (self->panel), TRUE);
  gtk_box_append (GTK_BOX (self), GTK_WIDGET (self->panel));
}

GtkWidget *
stamp_ask_writer_new (StampWebView *web_view)
{
  StampAskWriter *self = g_object_new (STAMP_TYPE_ASK_WRITER, NULL);

  g_weak_ref_set (&self->web_view, web_view);
  g_object_bind_property (marble_ai_gate_get_default (), "available", self, "visible", G_BINDING_SYNC_CREATE);

  return GTK_WIDGET (self);
}
