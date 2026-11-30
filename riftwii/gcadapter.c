// SPDX-FileCopyrightText: 2026 RiftWii contributors
// SPDX-FileCopyrightText: 2017 Alex Chadwick (wup-028-bslug) <https://github.com/Chadderz121/wup-028-bslug>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "gcadapter.h"

#include <ogc/cache.h>
#include <ogc/ipc.h>
#include <ogc/ios.h>
#include <ogc/machine/processor.h>
#include <ogc/timesupp.h>
#include <ogc/usb.h>
#include <string.h>
#include <unistd.h>

#include "../gc_memory/MEM2.h"

enum { DEVICE_LIST_ENTRIES = 32, DEVICE_LIST_BYTES = 0x180 };
_Static_assert(sizeof(usb_device_entry) * DEVICE_LIST_ENTRIES == DEVICE_LIST_BYTES,
               "IOS v5 device entries must be 12 bytes");

struct adapter_memory {
    gcad driver;
    u8 probe_version[32] ATTRIBUTE_ALIGN(32);
};

_Static_assert(sizeof(struct adapter_memory) <= GCAD_MEM2_SIZE && GCAD_MEM2_OFFSET % 32 == 0,
               "The adapter needs a whole, 32-byte-aligned MEM2 state");
_Static_assert(sizeof(ioctlv) == 8, "The adapter reserves 16 bytes per vector pair");

static gcad* const adapter = &((struct adapter_memory*)GCAD_MEM2_LO)->driver;
static u8* const probe_version = ((struct adapter_memory*)GCAD_MEM2_LO)->probe_version;
static const char hid_path[] ATTRIBUTE_ALIGN(32) = "/dev/usb/hid";
static s32 raw_fd = -1;
static s32 shared_fd = -1;
static bool usb_ready;
static bool running;
static bool shared;

static gcad_pad pads[GCAD_PORTS];
static unsigned connected_ports;

static volatile bool notify_armed;
static volatile bool list_changed;
static u32 list_checked;
static u32 list_tag;
static void* list_out;
static usb_device_entry devices[DEVICE_LIST_ENTRIES];

// Each driver tag has at most one outstanding request. IPC callbacks only
// record completions, since submitting another USB request can allocate.
struct reply {
    u32 tag;
    s32 result;
};
static struct reply replies[GCAD_TAGS];

struct shared_op {
    u32 tag;
    u32 command;
    s32 device;
};
static struct shared_op shared_ops[GCAD_TAGS];

enum probe_step {
    PROBE_IDLE,
    PROBE_OPEN_V5,
    PROBE_VERSION_V5,
    PROBE_OPEN_V4,
    PROBE_VERSION_V4,
};
static enum probe_step probe_step;
static u32 probe_open_mode;
static u32 probe_list_checked;
static volatile bool probe_done;
static volatile s32 probe_result;

static u32 now(void) {
    return (u32)gettime();
}

static s32 on_probe_reply(s32 result, void* unused) {
    (void)unused;
    probe_result = result;
    probe_done = true;
    return 0;
}

static s32 on_reply(s32 result, void* context) {
    u32 tag = (u32)(uintptr_t)context;
    replies[tag & 15u] = (struct reply){tag, result};
    return 0;
}

static void answer(u32 tag, s32 result) {
    on_reply(result, (void*)(uintptr_t)tag);
}

static s32 on_usb_change(s32 result, void* unused) {
    (void)result;
    (void)unused;
    notify_armed = false;
    list_changed = true;
    return 0;
}

static bool arm_usb_change(void) {
    if (!usb_ready) return false;
    if (notify_armed) return true;
    notify_armed = true;
    if (USB_DeviceChangeNotifyAsync(USB_CLASS_HID, on_usb_change, NULL) >= 0) return true;
    notify_armed = false;
    return false;
}

static s32 shared_devices(void) {
    u8 count = 0;
    s32 result = USB_GetDeviceList(devices, DEVICE_LIST_ENTRIES, USB_CLASS_HID, &count);
    return result < 0 ? result : count;
}

static bool shared_adapter_listed(void) {
    if (!usb_ready) return false;
    s32 count = shared_devices();
    for (s32 i = 0; i < count; ++i) {
        // The legacy OH0 list has no v5 device IDs.
        if (devices[i].device_id >= 0x20 && devices[i].vid == (GCAD_VID_PID >> 16) &&
            devices[i].pid == (GCAD_VID_PID & 0xffffu)) return true;
    }
    return false;
}

static void close_raw(void) {
    if (raw_fd >= 0) IOS_Close(raw_fd);
    raw_fd = -1;
}

static void start_driver(unsigned version, bool use_shared) {
    shared = use_shared;
    list_changed = use_shared;
    gcad_init(adapter, NULL, use_shared ? -1 : raw_fd, version, TB_TIMER_CLOCK);
    running = true;
}

static void open_hid(enum probe_step step) {
    probe_step = step;
    probe_done = false;
    s32 result = IOS_OpenAsync(hid_path, probe_open_mode, on_probe_reply, NULL);
    if (result < 0) on_probe_reply(result, NULL);
}

static void probe_next_mode(void) {
    if (probe_open_mode == 0) {
        probe_open_mode = 1;
        open_hid(PROBE_OPEN_V5);
    } else if (shared_adapter_listed() || arm_usb_change()) {
        start_driver(5, true);
    }
}

static void service_probe(void) {
    if (probe_step == PROBE_IDLE) return;
    if (!probe_done) {
        // A second open can stall on some cIOS builds. Keep looking for
        // libogc's device ID without waiting for the probe to finish.
        const u32 time = now();
        if (!running && time - probe_list_checked >= TB_TIMER_CLOCK * 500u) {
            probe_list_checked = time;
            if (shared_adapter_listed()) start_driver(5, true);
        }
        return;
    }
    enum probe_step step = probe_step;
    s32 result = probe_result;
    probe_step = PROBE_IDLE;
    probe_done = false;
    if (running) {
        if (step == PROBE_OPEN_V5 || step == PROBE_OPEN_V4) raw_fd = result;
        close_raw();
        return;
    }

    switch (step) {
    case PROBE_OPEN_V5:
    case PROBE_OPEN_V4:
        if (result < 0) {
            probe_next_mode();
            break;
        }
        raw_fd = result;
        if (step == PROBE_OPEN_V5) {
            // The v4 version ioctl is AttachFinish on v5 and can spoil
            // this handle on Wii U IOS 58. Try it only on a fresh handle.
            probe_step = PROBE_VERSION_V5;
            memset(probe_version, 0, 32);
            result = IOS_IoctlAsync(raw_fd, GCAD_V5_GET_VERSION, NULL, 0,
                                    probe_version, 32, on_probe_reply, NULL);
        } else {
            probe_step = PROBE_VERSION_V4;
            result = IOS_IoctlAsync(raw_fd, GCAD_V4_GET_VERSION, NULL, 0,
                                    NULL, 0, on_probe_reply, NULL);
        }
        if (result < 0) on_probe_reply(result, NULL);
        break;
    case PROBE_VERSION_V5:
        DCInvalidateRange(probe_version, 32);
        if (result == 0 && gcad_get32(probe_version) == GCAD_V5_VERSION) {
            // An empty list is normal just after an IOS reload. If libogc
            // accepts a HID notification, let it discover the adapter.
            bool use_shared = shared_adapter_listed() || arm_usb_change();
            if (use_shared) close_raw();
            start_driver(5, use_shared);
        } else {
            close_raw();
            open_hid(PROBE_OPEN_V4);
        }
        break;
    case PROBE_VERSION_V4:
        if (result == GCAD_V4_VERSION) {
            start_driver(4, false);
        } else {
            close_raw();
            probe_next_mode();
        }
        break;
    case PROBE_IDLE:
        break;
    }
}

void gcadapter_start(void) {
    // USB storage may have initialized libogc already. Initialize it even
    // when Rift64 booted from SD so IOS 58 has a shared HID host.
    usb_ready = USB_Initialize() >= 0;
    if (shared_adapter_listed() || (IOS_GetVersion() == 58 && arm_usb_change())) {
        start_driver(5, true);
    } else {
        probe_list_checked = now();
        open_hid(PROBE_OPEN_V5);
    }
}

static void close_shared(void) {
    if (shared_fd < 0) return;
    // libogc2's v5 USB_CloseDevice clears removal callbacks but leaves
    // the interface resumed. Suspend it before handing the adapter on.
    USB_SuspendDevice(shared_fd);
    USB_CloseDevice(&shared_fd);
    shared_fd = -1;
}

static s32 resume_shared(s32 device) {
    if (shared_fd != device) close_shared();
    s32 fd = -1;
    s32 result = USB_OpenDevice(device, GCAD_VID_PID >> 16, GCAD_VID_PID & 0xffffu, &fd);
    if (result < 0) return result;
    if (fd != device) {
        // An unplug between the list and open can fall back to OH0.
        USB_CloseDevice(&fd);
        return IPC_ENOENT;
    }
    shared_fd = fd;
    return 0;
}

static bool pack_hid_interface(u8* out, const usb_interfacedesc* interface) {
    if (interface->bInterfaceClass != USB_CLASS_HID) return false;

    // Rebuild the padded 0x60-byte HID v5 reply the driver expects.
    out[36] = USB_DT_DEVICE_SIZE;
    out[37] = USB_DT_DEVICE;
    out[56] = USB_DT_CONFIG_SIZE;
    out[57] = USB_DT_CONFIG;
    memcpy(out + 68, interface, USB_DT_INTERFACE_SIZE);
    unsigned offset = 80;
    for (unsigned i = 0; i < interface->bNumEndpoints && offset + 8 <= 0x60; ++i) {
        const usb_endpointdesc* endpoint = &interface->endpoints[i];
        if ((endpoint->bmAttributes & 3u) != USB_ENDPOINT_INTERRUPT) continue;
        memcpy(out + offset, endpoint, USB_DT_ENDPOINT_SIZE);
        offset += 8;
    }
    return true;
}

static s32 shared_descriptors(s32 device) {
    if (device != shared_fd) return IPC_ENOENT;
    usb_devdesc description;
    s32 result = USB_GetDescriptors(device, &description);
    if (result < 0) return result;

    u8* out = adapter->setup_out;
    memset(out, 0, sizeof(adapter->setup_out));
    bool found = false;
    // libogc2 reports the interface for this v5 device ID in each config.
    for (unsigned c = 0; c < description.bNumConfigurations && !found; ++c) {
        const usb_configurationdesc* config = &description.configurations[c];
        for (unsigned i = 0; i < config->bNumInterfaces && !found; ++i) {
            found = pack_hid_interface(out, &config->interfaces[i]);
        }
    }
    USB_FreeDescriptors(&description);
    DCFlushRange(out, sizeof(adapter->setup_out));
    return found ? 0 : IPC_ENOENT;
}

static void service_shared_ops(void) {
    for (unsigned i = 0; i < GCAD_TAGS; ++i) {
        const struct shared_op op = shared_ops[i];
        if (!op.tag) continue;
        shared_ops[i].tag = 0;
        s32 result;
        switch (op.command) {
        case GCAD_V5_SUSPEND_RESUME:
            result = resume_shared(op.device);
            break;
        case GCAD_V5_GET_DEVICE_INFO:
            result = shared_descriptors(op.device);
            break;
        default:
            // libogc2 maps ClearHalt on a v5 handle to CancelEndpoint.
            result = USB_ClearHalt(op.device, 0);
            break;
        }
        answer(op.tag, result);
    }
}

static void service_shared_list(void) {
    if (!list_tag) return;

    const u32 time = now();
    u32 level;
    _CPU_ISR_Disable(level);
    bool changed = list_changed;
    list_changed = false;
    _CPU_ISR_Restore(level);
    if (!changed && time - list_checked < TB_TIMER_CLOCK * 1000u) return;

    // Arm before taking the snapshot so a change during the copy is seen
    // on the next request. Refresh periodically in case a notice was missed.
    arm_usb_change();
    list_checked = time;
    s32 count = shared_devices();
    if (count >= 0) {
        s32 listed = 0;
        bool have_open_device = false;
        for (s32 i = 0; i < count; ++i) {
            if (devices[i].device_id < 0x20) continue;
            if (devices[i].device_id == shared_fd) have_open_device = true;
            devices[listed++] = devices[i];
        }
        if (!have_open_device) close_shared();
        memset(list_out, 0, DEVICE_LIST_BYTES);
        memcpy(list_out, devices, listed * sizeof(devices[0]));
        DCFlushRange(list_out, DEVICE_LIST_BYTES);
        count = listed;
    } else {
        list_changed = true;  // The driver delays its next request after an error.
    }
    answer(list_tag, count);
    list_tag = 0;
}

static void service_driver(void) {
    if (shared) {
        service_shared_ops();
        service_shared_list();
    }

    struct reply completed[GCAD_TAGS];
    u32 level;
    _CPU_ISR_Disable(level);
    memcpy(completed, replies, sizeof(completed));
    memset(replies, 0, sizeof(replies));
    _CPU_ISR_Restore(level);

    const struct reply change = completed[GCAD_TAG_CHANGE];
    if (change.tag && change.result < 0 && !shared && adapter->version == 5 &&
        !adapter->stopping && !adapter->changes && (shared_adapter_listed() || arm_usb_change())) {
        // v5 accepts only one device-change request. Finish this tag with
        // libogc's list and use its handle for all later transfers.
        close_raw();
        adapter->fd = -1;
        shared = true;
        list_tag = change.tag;
        list_out = adapter->change;
        list_changed = true;
        completed[GCAD_TAG_CHANGE].tag = 0;
    }

    _CPU_ISR_Disable(level);
    const u32 time = now();
    for (unsigned i = 0; i < GCAD_TAGS; ++i) {
        if (completed[i].tag) gcad_on_reply(adapter, completed[i].tag, completed[i].result, time);
    }
    gcad_tick(adapter, time);
    _CPU_ISR_Restore(level);
}

bool gcadapter_poll(void) {
    service_probe();
    if (!running) return false;
    service_driver();

    unsigned previous = connected_ports;
    connected_ports = 0;
    const u32 time = now();
    for (unsigned port = 0; port < GCAD_PORTS; ++port) {
        if (gcad_port(adapter, port, &pads[port], time)) connected_ports |= 1u << port;
    }
    return previous != connected_ports;
}

bool gcadapter_read(unsigned port, gcad_pad* pad) {
    if (port >= GCAD_PORTS || !(connected_ports & (1u << port))) return false;
    *pad = pads[port];
    return true;
}

void gcadapter_rumble(unsigned port, bool enabled) {
    if (running) gcad_rumble(adapter, port, enabled);
}

static bool rumble_pending(void) {
    for (unsigned port = 0; port < GCAD_PORTS; ++port) {
        if (adapter->rumble_sent[port] || adapter->rumble_flight[port]) return true;
    }
    return false;
}

static void stop_probe(void) {
    if (probe_step == PROBE_IDLE) return;
    // Give a pending open a chance to return its handle. A stalled version
    // probe must not make the exit wait on a synchronous close.
    for (unsigned i = 0; i < 100 && !probe_done; ++i) usleep(1000);
    if (probe_done && (probe_step == PROBE_OPEN_V5 || probe_step == PROBE_OPEN_V4)) {
        raw_fd = probe_result;
    }
    if (probe_done) close_raw();
    else if (raw_fd >= 0) IOS_CloseAsync(raw_fd, on_probe_reply, NULL);
    raw_fd = -1;
    probe_step = PROBE_IDLE;
}

void gcadapter_stop(void) {
    stop_probe();
    if (!running) return;
    for (unsigned port = 0; port < GCAD_PORTS; ++port) gcad_rumble(adapter, port, 0);
    for (unsigned i = 0; i < 10 && rumble_pending(); ++i) {
        service_driver();
        usleep(10000);
    }

    u32 level;
    _CPU_ISR_Disable(level);
    gcad_stop(adapter, now());
    _CPU_ISR_Restore(level);
    for (unsigned i = 0; i < 100 && !gcad_idle(adapter); ++i) {
        service_driver();
        usleep(10000);
    }
    close_shared();
    close_raw();
    service_driver();
    gcad_release(adapter);
    connected_ports = 0;
    running = false;
}

int32_t gcad_env_ioctl(gcad* g, uint32_t tag, uint32_t command, void* in,
                       uint32_t in_len, void* out, uint32_t out_len) {
    if (!shared) {
        s32 result = IOS_IoctlAsync(g->fd, command, in, in_len, out, out_len,
                                    on_reply, (void*)(uintptr_t)tag);
        if (result < 0 && g->version == 5 && command == GCAD_V5_GET_DEVICE_CHANGE) {
            answer(tag, result);  // Handle immediate and asynchronous refusals alike.
            return 0;
        }
        return result;
    }

    switch (command) {
    case GCAD_V5_GET_DEVICE_CHANGE:
        list_tag = tag;
        list_out = out;
        return 0;
    case GCAD_V5_SHUTDOWN:
        // Complete the emulated request here. USB storage still uses libogc.
        if (list_tag) {
            answer(list_tag, 0);
            list_tag = 0;
        }
        answer(tag, 0);
        return 0;
    case GCAD_V5_ATTACH_FINISH:
        answer(tag, 0);  // libogc sends its own AttachFinish.
        return 0;
    case GCAD_V5_SUSPEND_RESUME:
    case GCAD_V5_GET_DEVICE_INFO:
    case GCAD_V5_CANCEL_ENDPOINT:
        shared_ops[tag & 15u] = (struct shared_op){tag, command, (s32)gcad_get32(in)};
        return 0;
    default:
        return IPC_EINVAL;
    }
}

int32_t gcad_env_ioctlv(gcad* g, uint32_t tag, uint32_t command, void* msg,
                        uint32_t msg_len, void* data, uint32_t data_len, int data_in) {
    void* context = (void*)(uintptr_t)tag;
    if (shared) {
        const u8* bytes = msg;
        const s32 device = (s32)gcad_get32(bytes);
        if (device != shared_fd) return IPC_ENOENT;
        if (command == GCAD_V5_CONTROL) {
            u16 value = (bytes[10] << 8) | bytes[11];
            u16 index = (bytes[12] << 8) | bytes[13];
            // SET_PROTOCOL has no payload. libogc2 requires NULL at length zero.
            return USB_WriteCtrlMsgAsync(device, bytes[8], bytes[9], value, index,
                                         data_len, data_len ? data : NULL, on_reply, context);
        }
        if (command != GCAD_V5_INTERRUPT) return IPC_EINVAL;
        if (gcad_get32(bytes + 8)) {
            return USB_WriteIntrMsgAsync(device, g->endpoint_out, data_len, data, on_reply, context);
        }
        return USB_ReadIntrMsgAsync(device, g->endpoint_in, data_len, data, on_reply, context);
    }

    // IOS rewrites the vector addresses in place. Keep a pair per transfer
    // slot in the aligned driver state until that transfer completes.
    unsigned slot = (tag & 15u) - GCAD_TAG_SETUP;
    if (slot > GCAD_TAG_OUT - GCAD_TAG_SETUP) return IPC_EINVAL;
    ioctlv* vectors = (ioctlv*)(g->env + slot * 2 * sizeof(ioctlv));
    vectors[0] = (ioctlv){msg, msg_len};
    vectors[1] = (ioctlv){data, data_len};
    return IOS_IoctlvAsync(g->fd, command, data_in ? 2 : 1, data_in ? 0 : 1,
                           vectors, on_reply, context);
}

uint32_t gcad_env_address(gcad* g, void* p) {
    (void)g;
    return (u32)(uintptr_t)p;  // HID v4 embeds a virtual address.
}

void gcad_env_flush(gcad* g, void* p, uint32_t len) {
    (void)g;
    DCFlushRange(p, len);
}

void gcad_env_invalidate(gcad* g, void* p, uint32_t len) {
    (void)g;
    DCInvalidateRange(p, len);
}

void gcad_env_event(gcad* g, uint32_t code, uint32_t a, int32_t b) {
    (void)g;
    (void)code;
    (void)a;
    (void)b;
}
