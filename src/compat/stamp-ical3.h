/* libical 4 declares these cleanup functions itself; the Oculus runtime's Evolution Data Server is built on libical 3. */
#pragma once

#ifndef LIBICAL_GLIB_UNSTABLE_API
#define LIBICAL_GLIB_UNSTABLE_API 1
#endif
#include <libical-glib/libical-glib.h>

#if !ICAL_CHECK_VERSION (3, 99, 0)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ICalComponent, g_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ICalDuration, g_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ICalParameter, g_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ICalProperty, g_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC (ICalTime, g_object_unref)
#define i_cal_duration_as_seconds i_cal_duration_as_int
#endif
