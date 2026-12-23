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

#include "stamp-ask-items-eds.h"

#include <glib/gi18n.h>

typedef struct {
  ESourceRegistry *registry;
  StampAskItem item;
} AddData;

static void
add_data_free (AddData *data)
{
  g_clear_object (&data->registry);
  g_free (data->item.title);
  g_free (data);
}

static void
add_in_thread (GTask        *task,
               gpointer      source_object,
               gpointer      task_data,
               GCancellable *cancellable)
{
  AddData *data = task_data;
  gboolean event = data->item.kind == STAMP_ASK_ITEM_EVENT;
  g_autoptr (ESource) source = event ? e_source_registry_ref_default_calendar (data->registry)
                                     : e_source_registry_ref_default_task_list (data->registry);
  g_autoptr (EClient) client = NULL;
  g_autoptr (GError) error = NULL;
  g_autoptr (ICalComponent) component = NULL;
  g_autoptr (GDateTime) now = g_date_time_new_now_utc ();
  g_autofree gchar *stamp = g_date_time_format (now, "%Y%m%dT%H%M%SZ");
  g_autofree gchar *uid = g_uuid_string_random ();
  g_autofree gchar *ics = NULL;
  g_autofree gchar *new_uid = NULL;

  if (!source) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                             event ? _("There is no calendar to add it to.") : _("There is no task list to add it to."));
    return;
  }

  client = e_cal_client_connect_sync (source, event ? E_CAL_CLIENT_SOURCE_TYPE_EVENTS : E_CAL_CLIENT_SOURCE_TYPE_TASKS,
                                      10, cancellable, &error);
  if (!client) {
    g_task_return_error (task, g_steal_pointer (&error));
    return;
  }

  ics = stamp_ask_item_to_ics (&data->item, uid, stamp);
  component = i_cal_component_new_from_string (ics);
  if (!component) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_FAILED, _("Could not make an entry from it."));
    return;
  }

  if (!e_cal_client_create_object_sync (E_CAL_CLIENT (client), component, E_CAL_OPERATION_FLAG_NONE, &new_uid, cancellable, &error)) {
    g_task_return_error (task, g_steal_pointer (&error));
    return;
  }

  /* The id says which list it is in, so taking it back needs nothing else */
  g_task_return_pointer (task, g_strdup_printf ("%s:%s", event ? "event" : "task", new_uid ? new_uid : uid), g_free);
}

void
stamp_ask_item_add_async (ESourceRegistry    *registry,
                          const StampAskItem *item,
                          GCancellable       *cancellable,
                          GAsyncReadyCallback callback,
                          gpointer            user_data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancellable, callback, user_data);
  AddData *data;

  if (!registry) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, _("Calendars are not ready yet."));
    return;
  }

  data = g_new0 (AddData, 1);
  data->registry = g_object_ref (registry);
  data->item = *item;
  data->item.title = g_strdup (item->title);
  g_task_set_task_data (task, data, (GDestroyNotify) add_data_free);
  g_task_run_in_thread (task, add_in_thread);
}

gchar *
stamp_ask_item_add_finish (GAsyncResult  *result,
                           GError       **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}

/* Taking back what was added ("event:UID" or "task:UID"): the entry is removed, nothing else */
static void
remove_in_thread (GTask        *task,
                  gpointer      source_object,
                  gpointer      task_data,
                  GCancellable *cancellable)
{
  ESourceRegistry *registry = source_object;
  const gchar *id = task_data;
  gboolean event = g_str_has_prefix (id, "event:");
  const gchar *uid = strchr (id, ':');
  g_autoptr (ESource) source = event ? e_source_registry_ref_default_calendar (registry)
                                     : e_source_registry_ref_default_task_list (registry);
  g_autoptr (EClient) client = NULL;
  g_autoptr (GError) error = NULL;

  if (!source || !uid || !(event || g_str_has_prefix (id, "task:"))) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, _("It could not be found."));
    return;
  }

  client = e_cal_client_connect_sync (source, event ? E_CAL_CLIENT_SOURCE_TYPE_EVENTS : E_CAL_CLIENT_SOURCE_TYPE_TASKS,
                                      10, cancellable, &error);
  if (!client || !e_cal_client_remove_object_sync (E_CAL_CLIENT (client), uid + 1, NULL, E_CAL_OBJ_MOD_THIS,
                                                   E_CAL_OPERATION_FLAG_NONE, cancellable, &error)) {
    g_task_return_error (task, g_steal_pointer (&error));
    return;
  }

  g_task_return_boolean (task, TRUE);
}

void
stamp_ask_item_remove_async (ESourceRegistry    *registry,
                             const gchar        *id,
                             GCancellable       *cancellable,
                             GAsyncReadyCallback callback,
                             gpointer            user_data)
{
  g_autoptr (GTask) task = g_task_new (registry, cancellable, callback, user_data);

  if (!registry) {
    g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, _("Calendars are not ready yet."));
    return;
  }

  g_task_set_task_data (task, g_strdup (id), g_free);
  g_task_run_in_thread (task, remove_in_thread);
}

gboolean
stamp_ask_item_remove_finish (GAsyncResult  *result,
                              GError       **error)
{
  return g_task_propagate_boolean (G_TASK (result), error);
}
