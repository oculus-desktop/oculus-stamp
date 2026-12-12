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

#include "stamp-avatar-loader.h"

#include <gdk-pixbuf/gdk-pixbuf.h>

#define AVATAR_MAX_SIZE 192

typedef struct {
  GFunc callback;
  gpointer user_data;
} LookupData;

static GHashTable *textures;

static void
on_size_prepared (GdkPixbufLoader *loader,
                  gint             width,
                  gint             height,
                  gpointer         user_data)
{
  if (width > AVATAR_MAX_SIZE || height > AVATAR_MAX_SIZE) {
    gdouble scale = (gdouble)AVATAR_MAX_SIZE / MAX (width, height);

    gdk_pixbuf_loader_set_size (loader, MAX (1, width * scale), MAX (1, (height * scale)));
  }
}

GdkTexture *
stamp_avatar_texture_new_from_bytes (GBytes *bytes)
{
  g_autoptr (GdkPixbufLoader) loader = gdk_pixbuf_loader_new ();
  GdkPixbuf *pixbuf;
  gsize size;
  const guchar *data = g_bytes_get_data (bytes, &size);
  gboolean ok;
  g_autoptr (GBytes) pixels = NULL;

  g_signal_connect (loader, "size-prepared", G_CALLBACK (on_size_prepared), NULL);

  ok = gdk_pixbuf_loader_write (loader, data, size, NULL);
  ok = gdk_pixbuf_loader_close (loader, NULL) && ok;
  pixbuf = ok ? gdk_pixbuf_loader_get_pixbuf (loader) : NULL;

  if (!pixbuf)
    return gdk_texture_new_from_bytes (bytes, NULL);

  pixels = g_bytes_new_with_free_func (gdk_pixbuf_read_pixels (pixbuf),
                                       gdk_pixbuf_get_byte_length (pixbuf),
                                       g_object_unref, g_object_ref (pixbuf));

  return gdk_memory_texture_new (gdk_pixbuf_get_width (pixbuf), gdk_pixbuf_get_height (pixbuf),
                                 gdk_pixbuf_get_has_alpha (pixbuf) ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8,
                                 pixels, gdk_pixbuf_get_rowstride (pixbuf));
}

static void
on_texture_finalized (gpointer  data,
                      GObject  *where_the_object_was)
{
  GBytes *bytes = data;

  if (textures)
    g_hash_table_remove (textures, bytes);

  g_bytes_unref (bytes);
}

static GdkTexture *
get_texture (GBytes *bytes)
{
  GdkTexture *texture;

  if (!textures)
    textures = g_hash_table_new_full (g_bytes_hash, g_bytes_equal, (GDestroyNotify)g_bytes_unref, NULL);

  texture = g_hash_table_lookup (textures, bytes);
  if (texture)
    return g_object_ref (texture);

  texture = stamp_avatar_texture_new_from_bytes (bytes);
  if (texture) {
    g_hash_table_insert (textures, g_bytes_ref (bytes), texture);
    g_object_weak_ref (G_OBJECT (texture), on_texture_finalized, g_bytes_ref (bytes));
  }

  return texture;
}

static void
on_photo (gpointer photo,
          gpointer user_data)
{
  g_autofree LookupData *data = user_data;
  g_autoptr (GBytes) bytes = photo;
  g_autoptr (GdkTexture) texture = bytes ? get_texture (bytes) : NULL;

  data->callback (texture, data->user_data);
}

void
stamp_avatar_loader_lookup (StampAccount *account,
                            const gchar  *sender,
                            GCancellable *cancellable,
                            GFunc         callback,
                            gpointer      user_data)
{
  LookupData *data = g_new0 (LookupData, 1);

  data->callback = callback;
  data->user_data = user_data;

  stamp_account_get_photo (account, sender, cancellable, on_photo, data);
}
