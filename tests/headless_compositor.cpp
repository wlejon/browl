#include "headless_compositor.h"

#include <algorithm>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wayland-server.h>

#include <chrono>
#include <cstring>

namespace browl::test {

namespace {

// ============================================================================
// Compositor / Surface Implementation
// ============================================================================

static void surface_destroy_req(struct wl_client* /*client*/, struct wl_resource* resource) {
    wl_resource_destroy(resource);
}

static void surface_attach_req(struct wl_client* /*client*/, struct wl_resource* resource,
                               struct wl_resource* buffer, int32_t /*x*/, int32_t /*y*/) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    if (comp && !buffer && resource == comp->window_surface_) {
        ++comp->app_.null_attaches;
    }
    if (comp && buffer && resource == comp->cursor_surface_) {
        if (wl_shm_buffer* shm = wl_shm_buffer_get(buffer)) comp->app_.cursor_buffer_width = wl_shm_buffer_get_width(shm);
    }
    if (comp && buffer && resource == comp->drag_icon_surface_) {
        if (wl_shm_buffer* shm = wl_shm_buffer_get(buffer)) {
            comp->app_.drag_icon_width = wl_shm_buffer_get_width(shm);
            wl_shm_buffer_begin_access(shm);
            comp->app_.drag_icon_first_pixel = *static_cast<const uint32_t*>(wl_shm_buffer_get_data(shm));
            wl_shm_buffer_end_access(shm);
        }
    }
}

static void surface_damage_req(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                               int32_t /*x*/, int32_t /*y*/, int32_t /*width*/, int32_t /*height*/) {}

static void surface_frame_req(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                              uint32_t /*callback*/) {}

static void surface_set_opaque_region_req(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                                          struct wl_resource* /*region*/) {}

static void surface_set_input_region_req(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                                         struct wl_resource* /*region*/) {}

static void surface_commit_req(struct wl_client* /*client*/, struct wl_resource* resource) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    if (comp) {
        comp->layer_surface_committed_ = true;
        if (resource == comp->window_surface_) {
            ++comp->app_.commits;
        }
        if (resource == comp->cursor_surface_) {
            ++comp->app_.cursor_commits;
        }
        if (resource == comp->drag_icon_surface_) {
            ++comp->app_.drag_icon_commits;
        }
    }
}

static void surface_set_buffer_transform_req(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                                             int32_t /*transform*/) {}

static void surface_set_buffer_scale_req(struct wl_client* /*client*/, struct wl_resource* resource,
                                         int32_t scale) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    if (comp && resource == comp->window_surface_) {
        comp->app_.buffer_scale = scale;
    }
}

static void surface_damage_buffer_req(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                                      int32_t /*x*/, int32_t /*y*/, int32_t /*width*/, int32_t /*height*/) {}

static void surface_offset_req(struct wl_client* /*client*/, struct wl_resource* resource,
                               int32_t x, int32_t y) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    if (comp && resource == comp->drag_icon_surface_) {
        comp->app_.drag_icon_offset_x = x;
        comp->app_.drag_icon_offset_y = y;
    }
}

static void surface_destroyed(struct wl_resource* resource) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    if (comp && comp->window_surface_ == resource) {
        comp->window_surface_ = nullptr;
    }
    if (comp && comp->surface_resource_ == resource) {
        comp->surface_resource_ = nullptr;
    }
    if (comp && comp->cursor_surface_ == resource) {
        comp->cursor_surface_ = nullptr;
    }
    if (comp && comp->drag_icon_surface_ == resource) {
        comp->drag_icon_surface_ = nullptr;
        ++comp->app_.drag_icons_destroyed;
    }
}

static const struct wl_surface_interface surface_interface = {
    .destroy = surface_destroy_req,
    .attach = surface_attach_req,
    .damage = surface_damage_req,
    .frame = surface_frame_req,
    .set_opaque_region = surface_set_opaque_region_req,
    .set_input_region = surface_set_input_region_req,
    .commit = surface_commit_req,
    .set_buffer_transform = surface_set_buffer_transform_req,
    .set_buffer_scale = surface_set_buffer_scale_req,
    .damage_buffer = surface_damage_buffer_req,
    .offset = surface_offset_req,
};

static void compositor_create_surface(struct wl_client* client, struct wl_resource* resource,
                                      uint32_t id) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    struct wl_resource* surf_res =
        wl_resource_create(client, &wl_surface_interface, wl_resource_get_version(resource), id);
    wl_resource_set_implementation(surf_res, &surface_interface, comp, surface_destroyed);
    if (comp) {
        comp->surface_resource_ = surf_res;
    }
}

static void compositor_create_region(struct wl_client* /*client*/, struct wl_resource* /*resource*/,
                                     uint32_t /*id*/) {}

static const struct wl_compositor_interface compositor_interface = {
    .create_surface = compositor_create_surface,
    .create_region = compositor_create_region,
};

static void bind_compositor(struct wl_client* client, void* data, uint32_t version, uint32_t id) {
    struct wl_resource* res = wl_resource_create(client, &wl_compositor_interface, version, id);
    wl_resource_set_implementation(res, &compositor_interface, data, nullptr);
}

// ============================================================================
// Output Implementation
// ============================================================================

static void output_destroyed(struct wl_resource* resource) {
    auto* comp = static_cast<HeadlessCompositor*>(wl_resource_get_user_data(resource));
    if (comp && comp->output_resource_ == resource) {
        comp->output_resource_ = nullptr;
    }
}

static void bind_output(struct wl_client* client, void* data, uint32_t version, uint32_t id) {
    auto* comp = static_cast<HeadlessCompositor*>(data);
    struct wl_resource* res = wl_resource_create(client, &wl_output_interface, version, id);
    wl_resource_set_implementation(res, nullptr, data, output_destroyed);
    comp->output_resource_ = res;

    wl_output_send_geometry(res, 0, 0, 530, 300, WL_OUTPUT_SUBPIXEL_HORIZONTAL_RGB,
                           "TestMake", "TestModel", WL_OUTPUT_TRANSFORM_NORMAL);
    wl_output_send_mode(res, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED,
                       1920, 1080, 60000);
    if (version >= 2) {
        wl_output_send_scale(res, 1);
    }
    if (version >= 4) {
        wl_output_send_name(res, "DP-1");
        wl_output_send_description(res, "Test Output DP-1");
    }
    if (version >= 2) {
        wl_output_send_done(res);
    }
}

}  // namespace

HeadlessCompositor::HeadlessCompositor() {
    display_ = wl_display_create();
    loop_ = wl_display_get_event_loop(display_);
    wl_display_init_shm(display_);
    init_globals();
}

HeadlessCompositor::~HeadlessCompositor() {
    stop();
    if (display_) {
        wl_display_destroy_clients(display_);
        wl_display_destroy(display_);
    }
}

void HeadlessCompositor::init_globals() {
    // v6 where the linked libwayland-server knows it (1.22+); 1.21 refuses a
    // global above its own version (Debian 12).
    compositor_global_ = wl_global_create(display_, &wl_compositor_interface,
                                          std::min(6, wl_compositor_interface.version), this, bind_compositor);
    output_global_ = wl_global_create(display_, &wl_output_interface, 4, this, bind_output);

    init_input_globals();  // wl_seat and the data devices
    init_shell_globals();
    init_service_globals();
    init_app_globals();
}

int HeadlessCompositor::create_client_fd() {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) {
        return -1;
    }

    client_ = wl_client_create(display_, sv[0]);
    if (!client_) {
        close(sv[0]);
        close(sv[1]);
        return -1;
    }

    wl_display_flush_clients(display_);
    return sv[1];
}

const char* HeadlessCompositor::add_socket_auto() {
    return wl_display_add_socket_auto(display_);
}

int HeadlessCompositor::add_socket(const char* name) {
    return wl_display_add_socket(display_, name);
}

void HeadlessCompositor::start() {
    running_ = true;
    worker_ = std::thread([this]() {
        while (running_) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                wl_display_flush_clients(display_);
                wl_event_loop_dispatch(loop_, 10);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    });
}

void HeadlessCompositor::stop() {
    if (running_) {
        running_ = false;
        if (worker_.joinable()) {
            worker_.join();
        }
    }
}

void HeadlessCompositor::flush() {
    std::lock_guard<std::mutex> lock(mutex_);
    wl_display_flush_clients(display_);
}

void HeadlessCompositor::step_loop(int timeout_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    wl_display_flush_clients(display_);
    wl_event_loop_dispatch(loop_, timeout_ms);
}

void HeadlessCompositor::send_output_done() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (output_resource_) {
        wl_output_send_done(output_resource_);
        wl_display_flush_clients(display_);
    }
}

void HeadlessCompositor::send_output_mode(uint32_t flags, int32_t width, int32_t height,
                                          int32_t refresh_mhz) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (output_resource_) {
        wl_output_send_mode(output_resource_, flags, width, height, refresh_mhz);
        wl_output_send_done(output_resource_);
        wl_display_flush_clients(display_);
    }
}

void HeadlessCompositor::send_seat_caps(uint32_t caps, const char* name) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (seat_resource_) {
        wl_seat_send_capabilities(seat_resource_, caps);
        if (name) {
            wl_seat_send_name(seat_resource_, name);
        }
        wl_display_flush_clients(display_);
    }
}

}  // namespace browl::test
