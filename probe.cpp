#include "presentation-time.h"
#include "timing.h"
#include "xdg-shell.h"
#include <poll.h>
#include <sys/mman.h>
// Run in a short-lived child. No frame production outside an explicit test.
struct Probe {
    wl_display *d = wl_display_connect(nullptr);
    wl_compositor *comp = nullptr;
    wl_shm *shm = nullptr;
    xdg_wm_base *shell = nullptr;
    wp_presentation *clock = nullptr;
    wl_output *target = nullptr;
    wl_surface *surface = nullptr;
    QString name;
    QList<qint64> times;
    int discarded = 0;
    bool configured = false, done = false, wrong = false;
    wl_buffer *buffers[2]{};
    bool used[2]{};
    int frame = 0;
    ~Probe() {
        if (d)
            wl_display_disconnect(d);
    }
    static inline wl_output_listener outputListener = {
        [](void *, wl_output *, int, int, int, int, int, const char *, const char *, int) {},
        [](void *, wl_output *, uint, int, int, int) {},
        [](void *, wl_output *) {},
        [](void *, wl_output *, int) {},
        [](void *p, wl_output *o, const char *n) {
            auto b = (Probe *)p;
            if (b->name == QString::fromUtf8(n))
                b->target = o;
        },
        [](void *, wl_output *, const char *) {}};
    static inline wl_registry_listener registry = {
        [](void *p, wl_registry *r, uint id, const char *i, uint v) {
            auto b = (Probe *)p;
            auto bind = [&](auto &dest, const wl_interface &iface) {
                if (!strcmp(i, iface.name))
                    dest = static_cast<std::remove_reference_t<decltype(dest)>>(
                        wl_registry_bind(r, id, &iface, 1));
            };
            bind(b->comp, wl_compositor_interface);
            bind(b->shm, wl_shm_interface);
            bind(b->shell, xdg_wm_base_interface);
            bind(b->clock, wp_presentation_interface);
            if (!strcmp(i, "wl_output") && v >= 4)
                wl_output_add_listener((wl_output *)wl_registry_bind(r, id, &wl_output_interface, 4),
                                       &outputListener, p);
        },
        [](void *, wl_registry *, uint) {}};
    static inline wp_presentation_feedback_listener feedback = {
        [](void *p, struct wp_presentation_feedback *, wl_output *o) {
            auto b = (Probe *)p;
            if (o != b->target)
                b->wrong = true;
        },
        [](void *p, struct wp_presentation_feedback *f, uint hi, uint lo, uint ns, uint, uint, uint,
           uint) {
            auto b = (Probe *)p;
            b->times << qint64((quint64(hi) << 32) | lo) * 1000000000LL + ns;
            wp_presentation_feedback_destroy(f);
        },
        [](void *p, struct wp_presentation_feedback *f) {
            ((Probe *)p)->discarded++;
            wp_presentation_feedback_destroy(f);
        }};
    void draw() {
        int i = frame++ % 2;
        if (used[i]) {
            done = true;
            return;
        }
        used[i] = true;
        static wl_callback_listener next = {[](void *p, wl_callback *c, uint) {
            wl_callback_destroy(c);
            ((Probe *)p)->draw();
        }};
        wl_callback_add_listener(wl_surface_frame(surface), &next, this);
        wp_presentation_feedback_add_listener(wp_presentation_feedback(clock, surface), &feedback, this);
        wl_surface_attach(surface, buffers[i], 0, 0);
        wl_surface_damage(surface, 0, 0, 256, 128);
        wl_surface_commit(surface);
    }
    Obj run(double hz) {
        check(d, "No Wayland display.");
        wl_registry_add_listener(wl_display_get_registry(d), &registry, this);
        wl_display_roundtrip(d);
        wl_display_roundtrip(d);
        check(target && shell && clock && comp && shm,
              "Missing output, wl_output v4, xdg-shell or wp_presentation.");
        static xdg_wm_base_listener ping = {
            [](void *, xdg_wm_base *w, uint serial) { xdg_wm_base_pong(w, serial); }};
        xdg_wm_base_add_listener(shell, &ping, this);
        QTemporaryFile file;
        constexpr int bytes = 256 * 128 * 4;
        check(file.open() && file.resize(bytes * 2), "Cannot allocate test buffers.");
        auto map = file.map(0, bytes * 2);
        check(map, "Cannot map test buffers.");
        auto pool = wl_shm_create_pool(shm, file.handle(), bytes * 2);
        static wl_buffer_listener released = {[](void *p, wl_buffer *) { *(bool *)p = false; }};
        for (int i : {0, 1}) {
            std::fill_n((uint *)(map + i * bytes), bytes / 4, i ? 0xff27404f : 0xff284150);
            buffers[i] =
                wl_shm_pool_create_buffer(pool, i * bytes, 256, 128, 1024, WL_SHM_FORMAT_XRGB8888);
            wl_buffer_add_listener(buffers[i], &released, &used[i]);
        }
        surface = wl_compositor_create_surface(comp);
        auto xd = xdg_wm_base_get_xdg_surface(shell, surface);
        auto top = xdg_surface_get_toplevel(xd);
        static xdg_surface_listener ack = {[](void *p, xdg_surface *x, uint serial) {
            xdg_surface_ack_configure(x, serial);
            auto b = (Probe *)p;
            if (!b->configured) {
                b->configured = true;
                b->draw();
            }
        }};
        static xdg_toplevel_listener listener = {
            [](void *, xdg_toplevel *, int, int, wl_array *) {},
            [](void *p, xdg_toplevel *) { ((Probe *)p)->done = true; }};
        xdg_surface_add_listener(xd, &ack, this);
        xdg_toplevel_add_listener(top, &listener, this);
        xdg_toplevel_set_title(top, "Phantom presentation test");
        xdg_toplevel_set_fullscreen(top, target);
        wl_surface_commit(surface);
        QDeadlineTimer end(4500);
        pollfd fd{wl_display_get_fd(d), POLLIN, 0};
        while (!done && !end.hasExpired() && !wrong) {
            wl_display_flush(d);
            if (poll(&fd, 1, 100) > 0)
                check(wl_display_dispatch(d) >= 0, "Wayland disconnected.");
        }
        check(!wrong, "Test surface presented on another output.");
        auto result = statistics(times, hz);
        result["discarded"] = discarded;
        result["output"] = name;
        result["ok"] = true;
        return result;
    }
};
Obj probe(QString name, double hz) {
    Probe p;
    p.name = name;
    return p.run(hz);
}
