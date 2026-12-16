#include "browl/display.h"
#include "browl/event_queue.h"
#include "browl/keymap.h"
#include "browl/layer_surface.h"
#include "browl/shm_pool.h"
#include "browl/window.h"
#include "fake_session.h"

#include <sys/socket.h>
#include <unistd.h>
#include <wayland-client.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using namespace browl;

namespace {

// Feeds raw malformed Wayland wire bytes over a Unix socketpair and verifies
// Display::connect_to_fd fails cleanly without crashing, hanging, or leaking.
void test_malformed_wire_bytes(const std::vector<uint8_t>& wire_reply) {
    int sv[2] = {-1, -1};
    REQUIRE(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0);

    std::thread peer([fd = sv[1], wire_reply] {
        // Drain initial client request (get_registry + sync) non-blockingly then write garbage & close
        uint8_t drain[256];
        (void)recv(fd, drain, sizeof(drain), MSG_DONTWAIT);
        if (!wire_reply.empty()) {
            (void)send(fd, wire_reply.data(), wire_reply.size(), MSG_NOSIGNAL);
        }
        close(fd);
    });

    std::string err;
    auto disp = Display::connect_to_fd(sv[0], &err);
    peer.join();
    CHECK(disp == nullptr);
    CHECK(!err.empty());
}

void test_wire_fuzz() {
    // 1. Abrupt EOF mid-handshake
    test_malformed_wire_bytes({});

    // 2. Truncated Wayland message header (< 8 bytes)
    test_malformed_wire_bytes({0x01, 0x00, 0x00});

    // 3. Bogus object ID (0xDEADBEEF) with unknown opcode (0xFF)
    {
        uint32_t msg[3] = {0xDEADBEEFu, (12u << 16) | 0xFFu, 0};
        std::vector<uint8_t> bytes(sizeof(msg));
        std::memcpy(bytes.data(), msg, sizeof(msg));
        test_malformed_wire_bytes(bytes);
    }

    // 4. Huge declared message length (0xFFFF) on object 1 (wl_display) with truncated payload
    {
        uint32_t msg[2] = {1u, (0xFFFCu << 16) | 0u};
        std::vector<uint8_t> bytes(sizeof(msg));
        std::memcpy(bytes.data(), msg, sizeof(msg));
        test_malformed_wire_bytes(bytes);
    }

    // 5. wl_display.error (opcode 0) with huge string length claiming 0x7FFFFFFF bytes
    {
        uint32_t msg[5] = {1u, (20u << 16) | 0u, 1u, 0u, 0x7FFFFFFFu};
        std::vector<uint8_t> bytes(sizeof(msg));
        std::memcpy(bytes.data(), msg, sizeof(msg));
        test_malformed_wire_bytes(bytes);
    }

    // 6. Invalid fd (-1) must fail cleanly
    {
        std::string err;
        auto disp = Display::connect_to_fd(-1, &err);
        CHECK(disp == nullptr);
    }
}

void test_shm_and_keymap_edges() {
    // Malformed XKB keymaps must return nullptr cleanly
    CHECK(Keymap::from_string("") == nullptr);
    CHECK(Keymap::from_string("not a valid xkb keymap {{{") == nullptr);
    CHECK(Keymap::from_string(std::string(4096, '\0')) == nullptr);

    bstest::FakeSession s;
    REQUIRE(s.display != nullptr);
    Display& display = *s.display;

    // ShmPool extreme/invalid sizes & rollback on failure
    CHECK(display.create_shm_pool(0) == nullptr);
    CHECK(display.create_shm_pool(static_cast<size_t>(INT32_MAX) + 1) == nullptr);

    auto pool = display.create_shm_pool(4096);
    REQUIRE(pool != nullptr);
    CHECK(pool->allocate_buffer(0, 10, 40, WL_SHM_FORMAT_ARGB8888) == nullptr);
    CHECK(pool->allocate_buffer(10, -1, 40, WL_SHM_FORMAT_ARGB8888) == nullptr);
    CHECK(pool->allocate_buffer(10, 10, 0, WL_SHM_FORMAT_ARGB8888) == nullptr);
    CHECK(pool->allocate_buffer(100000, 100000, 400000, WL_SHM_FORMAT_ARGB8888) == nullptr);
    CHECK(pool->create_buffer(static_cast<size_t>(INT32_MAX) + 16, 1, 1, 4, WL_SHM_FORMAT_ARGB8888) == nullptr);

    // Failed allocation above must not have poisoned used_offset_
    auto ok = pool->allocate_buffer(4, 4, 16, WL_SHM_FORMAT_ARGB8888);
    REQUIRE(ok != nullptr);
    CHECK_EQ(ok->offset(), size_t(0));
    ok->set_busy(true);
    CHECK(ok->is_busy());
    ok->handle_release();
    CHECK(!ok->is_busy());
}

void test_lifecycle_churn_and_tsan_queue() {
    bstest::FakeSession s;
    REQUIRE(s.display != nullptr);
    Display& display = *s.display;

    // Rapid window & layer surface create/commit/destroy churn
    for (int i = 0; i < 16; ++i) {
        WindowConfig wc;
        wc.title = "churn-" + std::to_string(i);
        wc.min_size = {64, 64};
        auto w = display.create_window(wc);
        REQUIRE(w != nullptr);
        w->commit();
        display.roundtrip();
        w.reset();

        LayerSurfaceConfig lc;
        lc.size = {32, 32};
        auto ls = display.create_layer_surface(lc);
        REQUIRE(ls != nullptr);
        ls->commit();
        display.roundtrip();
        ls.reset();
    }

    // Concurrent EventQueue push/drain (TSan)
    EventQueue q;
    std::atomic<bool> done{false};
    std::thread producer([&] {
        for (uint32_t i = 0; i < 400; ++i) {
            q.push(KeymapEvent{i});
        }
        done.store(true, std::memory_order_release);
    });
    size_t seen = 0;
    while (!done.load(std::memory_order_acquire) || !q.empty()) {
        seen += q.drain().size();
    }
    producer.join();
    seen += q.drain().size();
    CHECK_EQ(seen, size_t(400));
}

void run() {
    test_wire_fuzz();
    test_shm_and_keymap_edges();
    test_lifecycle_churn_and_tsan_queue();
}

}  // namespace

int main() {
    run();
    return bstest::finish("test_hardening");
}
