/*
 *  oFono - Open Source Telephony - binder based adaptation
 *
 *  Copyright (C) 2024-2026 Bardia Moshiri <bardia@furilabs.com>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 */

#include "binder_system_impl.h"

#include <upower.h>

#include <ofono/log.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>

/*
 * The display state comes from batman's screen file and the charger state
 * from UPower's display device, both polled.
 */

#define BATMAN_SCREEN_PATH "/var/lib/batman/screen"
#define BATMAN_UPOWER_PATH "/org/freedesktop/UPower/devices/DisplayDevice"
#define BATMAN_POLL_INTERVAL_SEC (5)

typedef BinderSystemClass BinderSystemBatmanClass;

typedef struct binder_system_batman {
    BinderSystem system;
    guint poll_id;
} BinderSystemBatman;

#define PARENT_TYPE BINDER_SYSTEM_TYPE
#define PARENT_CLASS binder_system_batman_parent_class
#define THIS_TYPE binder_system_batman_get_type()
#define THIS(obj) G_TYPE_CHECK_INSTANCE_CAST(obj, THIS_TYPE, BinderSystemBatman)

G_DEFINE_TYPE(BinderSystemBatman, binder_system_batman, PARENT_TYPE)

GType
binder_system_impl_get_type()
{
    return THIS_TYPE;
}

static
BINDER_CHARGER_STATE
binder_system_batman_charger_state(
    void)
{
    BINDER_CHARGER_STATE state = BINDER_CHARGER_STATE_UNKNOWN;
    UpDevice* device = up_device_new();

    if (up_device_set_object_path_sync(device, BATMAN_UPOWER_PATH,
        NULL, NULL)) {
        UpDeviceState up_state;
        gboolean power_supply;
        UpDeviceKind kind;

        g_object_get(device,
            "power-supply", &power_supply,
            "kind", &kind,
            "state", &up_state,
            NULL);

        if (power_supply && kind == UP_DEVICE_KIND_BATTERY) {
            switch (up_state) {
            case UP_DEVICE_STATE_CHARGING:
            case UP_DEVICE_STATE_FULLY_CHARGED:
                state = BINDER_CHARGER_STATE_ON;
                break;
            case UP_DEVICE_STATE_DISCHARGING:
                state = BINDER_CHARGER_STATE_OFF;
                break;
            default:
                break;
            }
        } else {
            DBG("no battery");
        }
    } else {
        DBG("Failed to set device object path");
    }

    g_object_unref(device);
    return state;
}

static
BINDER_DISPLAY_STATE
binder_system_batman_display_state(
    void)
{
    BINDER_DISPLAY_STATE state = BINDER_DISPLAY_STATE_OFF;

    /* would be nice to have a dbus system service that reports status of session instead of this */
    FILE* screen_file = fopen(BATMAN_SCREEN_PATH, "r");

    if (screen_file != NULL) {
        char screen_state[4];

        if (fgets(screen_state, sizeof(screen_state), screen_file) != NULL) {
            if (strncmp(screen_state, "yes", 3) == 0) {
                state = BINDER_DISPLAY_STATE_ON;
            }
        } else {
            DBG("Failed to read screen state");
        }
        fclose(screen_file);
    } else {
        DBG("Failed to open screen state file: %s", strerror(errno));
    }
    return state;
}

static
gboolean
binder_system_batman_poll(
    gpointer user_data)
{
    BinderSystemBatman* self = THIS(user_data);
    BinderSystem* system = &self->system;
    const BINDER_CHARGER_STATE charger = binder_system_batman_charger_state();
    const BINDER_DISPLAY_STATE display = binder_system_batman_display_state();

    if (system->charger_state != charger) {
        DBG("charger state %d -> %d", system->charger_state, charger);
        system->charger_state = charger;
        binder_system_impl_charger_state_changed(system);
    }
    if (system->display_state != display) {
        DBG("display state %d -> %d", system->display_state, display);
        system->display_state = display;
        binder_system_impl_display_state_changed(system);
    }
    return G_SOURCE_CONTINUE;
}

static
void
binder_system_batman_finalize(
    GObject* object)
{
    BinderSystemBatman* self = THIS(object);

    g_source_remove(self->poll_id);
    G_OBJECT_CLASS(PARENT_CLASS)->finalize(object);
}

static
void
binder_system_batman_init(
    BinderSystemBatman* self)
{
    BinderSystem* system = &self->system;

    /* The battery level isn't looked at, only whether it charges */
    system->battery_state = BINDER_BATTERY_STATE_OK;
    system->charger_state = binder_system_batman_charger_state();
    system->display_state = binder_system_batman_display_state();
    self->poll_id = g_timeout_add_seconds(BATMAN_POLL_INTERVAL_SEC,
        binder_system_batman_poll, self);
}

static
void
binder_system_batman_class_init(
    BinderSystemBatmanClass* klass)
{
    G_OBJECT_CLASS(klass)->finalize = binder_system_batman_finalize;
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
