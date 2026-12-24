#pragma once
// A surface that moves with a window: a title bar the client draws, the
// margin around a window that starts a resize, a video plane. Its input
// arrives under its own id, in its own coordinates.
//
// It starts synchronized: what is committed to it, and where it is put, shows
// with the parent's next commit. desynchronized commits show at once.

#include "browl/types.h"

#include <cstdint>
#include <vector>

struct wl_buffer;
struct wl_subsurface;
struct wl_surface;
struct wp_viewport;

namespace browl {

class Display;

class Subsurface {
public:
    Subsurface(SurfaceId id, wl_surface* surface, wl_subsurface* subsurface, wl_surface* parent,
               wp_viewport* viewport, Display* display);
    ~Subsurface();

    Subsurface(const Subsurface&) = delete;
    Subsurface& operator=(const Subsurface&) = delete;

    SurfaceId id() const { return id_; }
    wl_surface* wl_surface_ptr() const { return surface_; }

    /// Where its top left corner is on the parent, in logical px; it may be
    /// outside the parent. Shows with the parent's next commit.
    void set_position(int32_t x, int32_t y);
    /// Behind the parent's own content rather than above it. As above.
    void place_below_parent();
    void set_synchronized(bool on);

    /// As Window's: buffers of any size shown at width x height logical px
    /// (false without wp_viewporter), or at 1 / scale of theirs.
    bool set_logical_size(int32_t width, int32_t height);
    void set_buffer_scale(int32_t scale);
    /// As Window::set_input_region: where it takes input; empty is nowhere.
    void set_input_region(const std::vector<Rect>& rects);

    /// Null shows nothing.
    void attach_buffer(wl_buffer* buffer);
    /// All of it changed.
    void damage_all();
    void commit();

private:
    SurfaceId id_ = kNoSurface;
    wl_surface* surface_ = nullptr;
    wl_subsurface* subsurface_ = nullptr;
    wl_surface* parent_ = nullptr;
    wp_viewport* viewport_ = nullptr;
    Display* display_ = nullptr;
};

}  // namespace browl
