/*
 * Copyright 2024-2026 Jan-Michael Brummer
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

#include "stamp-ui-helpers.h"

#include <gio/gdesktopappinfo.h>
#include <gtk/gtk.h>

static void
on_settings_launched (GObject      *source_object,
                      GAsyncResult *res,
                      gpointer      user_data)
{
  g_autoptr (GError) error = NULL;
  g_autoptr (GVariant) ret = NULL;

  ret = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source_object), res, &error);
  if (!ret)
    g_warning ("Could not open online accounts settings: %s", error->message);
}

static void
launch_goa_dbus (GDBusConnection *connection,
                 const gchar     *activation_token)
{
  GVariantBuilder parameters;
  GVariantBuilder platform_data;

  g_variant_builder_init (&parameters, G_VARIANT_TYPE ("av"));
  g_variant_builder_add (&parameters, "v", g_variant_new ("(sav)", "online-accounts", NULL)); /* codespell:ignore */

  g_variant_builder_init (&platform_data, G_VARIANT_TYPE_VARDICT);
  if (activation_token) {
    g_variant_builder_add (&platform_data, "{sv}", "activation-token", g_variant_new_string (activation_token));
    g_variant_builder_add (&platform_data, "{sv}", "desktop-startup-id", g_variant_new_string (activation_token));
  }

  g_dbus_connection_call (connection,
                          "org.gnome.Settings",
                          "/org/gnome/Settings",
                          "org.gtk.Actions",
                          "Activate",
                          g_variant_new ("(sava{sv})", "launch-panel", &parameters, &platform_data),
                          NULL,
                          G_DBUS_CALL_FLAGS_NONE,
                          -1,
                          NULL,
                          on_settings_launched,
                          NULL);
}

void
stamp_launch_goa (void)
{
  GApplication *application = g_application_get_default ();
  GtkWindow *window = gtk_application_get_active_window (GTK_APPLICATION (application));
  GdkDisplay *display = window ? gtk_widget_get_display (GTK_WIDGET (window)) : gdk_display_get_default ();
  g_autoptr (GdkAppLaunchContext) context = gdk_display_get_app_launch_context (display);

  if (g_getenv ("FLATPAK_ID")) {
    GDBusConnection *connection = g_application_get_dbus_connection (application);
    g_autofree char *token = NULL;

    if (!connection) {
      g_warning ("Could not open online accounts settings: No session bus connection");
      return;
    }

    token = g_app_launch_context_get_startup_notify_id (G_APP_LAUNCH_CONTEXT (context), NULL, NULL);
    launch_goa_dbus (connection, token);
  } else {
    g_autoptr (GError) error = NULL;
    g_autoptr (GDesktopAppInfo) app_info = g_desktop_app_info_new ("gnome-online-accounts-panel.desktop");

    if (!app_info) {
      g_warning ("Could not open online accounts settings: Settings panel not found");
      return;
    }

    if (!g_app_info_launch (G_APP_INFO (app_info), NULL, G_APP_LAUNCH_CONTEXT (context), &error))
      g_warning ("Could not open online accounts settings: %s", error->message);
  }
}
