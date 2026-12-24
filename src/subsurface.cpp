#include "browl/subsurface.h"

#include "app_globals.h"
#include "browl/display.h"
#include "browl/window.h"

#include <wayland-client.h>

#include "viewporter-client-protocol.h"

namespace browl {

std::unique_ptr<Subsurface> Display::create_subsurface(Window& parent) {
    if (!compositor_ || !subcompositor_ || !parent.wl_surface_ptr()) {
        return nullptr;
    }
    wl_surface* surface = wl_compositor_create_surface(compositor_);
    if (!surface) {
        return nullptr;
    }
    wl_subsurface* sub =
        wl_subcompositor_get_subsurface(subcompositor_, surface, parent.wl_surface_ptr());
    if (!sub) {
        wl_surface_destroy(surface);
        return nullptr;
    }
    wp_viewport* viewport =
        app_->viewporter ? wp_viewporter_get_viewport(app_->viewporter, surface) : nullptr;
    return std::make_unique<Subsurface>(next_surface_id(), surface, sub, parent.wl_surface_ptr(),
                                        viewport, this);
}

Subsurface::Subsurface(SurfaceId id, wl_surface* surface, wl_subsurface* subsurface,
                       wl_surface* parent, wp_viewport* viewport, Display* display)
    : id_(id), surface_(surface), subsurface_(subsurface), parent_(parent), viewport_(viewport),
      display_(display) {
    display_->app_globals().register_surface(surface_, id_);
}

Subsurface::~Subsurface() {
    display_->app_globals().unregister_surface(surface_);
    if (viewport_) {
        wp_viewport_destroy(viewport_);
    }
    wl_subsurface_destroy(subsurface_);
    wl_surface_destroy(surface_);
}

void Subsurface::set_position(int32_t x, int32_t y) {
    wl_subsurface_set_position(subsurface_, x, y);
}

void Subsurface::place_below_parent() { wl_subsurface_place_below(subsurface_, parent_); }

void Subsurface::set_synchronized(bool on) {
    if (on) {
        wl_subsurface_set_sync(subsurface_);
    } else {
        wl_subsurface_set_desync(subsurface_);
    }
}

bool Subsurface::set_logical_size(int32_t width, int32_t height) {
    if (!viewport_ || width <= 0 || height <= 0) {
        return false;
    }
    wp_viewport_set_destination(viewport_, width, height);
    return true;
}

void Subsurface::set_buffer_scale(int32_t scale) {
    if (scale > 0 && wl_surface_get_version(surface_) >= WL_SURFACE_SET_BUFFER_SCALE_SINCE_VERSION) {
        wl_surface_set_buffer_scale(surface_, scale);
    }
}

void Subsurface::set_input_region(const std::vector<Rect>& rects) {
    wl_region* region = wl_compositor_create_region(display_->wl_compositor_ptr());
    if (!region) {
        return;
    }
    for (const Rect& r : rects) {
        if (r.width > 0 && r.height > 0) {
            wl_region_add(region, r.x, r.y, r.width, r.height);
        }
    }
    wl_surface_set_input_region(surface_, region);
    wl_region_destroy(region);
}

void Subsurface::attach_buffer(wl_buffer* buffer) { wl_surface_attach(surface_, buffer, 0, 0); }

void Subsurface::damage_all() { wl_surface_damage(surface_, 0, 0, INT32_MAX, INT32_MAX); }

void Subsurface::commit() { wl_surface_commit(surface_); }

}  // namespace browl
