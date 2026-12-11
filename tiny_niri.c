#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef WLR_USE_UNSTABLE
#define WLR_USE_UNSTABLE
#endif

#include <assert.h>
#include <cairo.h>
#include <drm_fourcc.h>
#include <errno.h>
#include <fcntl.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <libgen.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <pixman.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/session.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/render/allocator.h>
#include <wlr/render/pass.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_damage_ring.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_data_control_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_input_method_v2.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_text_input_v3.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/edges.h>
#include <wlr/util/log.h>
#include <wlr/xwayland.h>
#include <xkbcommon/xkbcommon.h>

#define STRIP_GAP 12
#define BORDER_PX 2
#define CORNER_R 12
#define CORNER_CS (CORNER_R + BORDER_PX)
#define BAR_MARGIN_X 10
#define BAR_TOP 7
#define BAR_HEIGHT 52
#define MAX_WORKSPACES 9
#define MAX_SUPPRESSED_KEYS 16

enum tiny_cursor_mode {
	TINY_CURSOR_PASSTHROUGH,
	TINY_CURSOR_MOVE,
	TINY_CURSOR_RESIZE,
};

enum tiny_toplevel_role {
	TINY_ROLE_WINDOW = 0,
	TINY_ROLE_BAR,
	TINY_ROLE_LAUNCHER,
	TINY_ROLE_MENU,
	TINY_ROLE_DRAW,
	TINY_ROLE_HOTKEYS,
};

enum tiny_view_type {
	TINY_VIEW_XDG = 0,
	TINY_VIEW_XWAYLAND,
};

struct tiny_server {
	struct wl_display *wl_display;
	struct wlr_backend *backend;
	struct wlr_session *session;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_compositor *compositor;

	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_scene_tree *bg_tree;
	struct wlr_scene_tree *tiled_tree;
	struct wlr_scene_tree *float_tree;
	struct wlr_scene_tree *panel_tree;
	struct wlr_scene_tree *fullscreen_tree;
	struct wlr_scene_rect *bg_rect;
	struct wlr_scene_buffer *bg_buf;
	struct wlr_texture *corner_tex[2][4];
	struct wlr_texture *screen_corner_tex[4];
	bool screen_corner_ready;
	bool lock_active;
	bool lock_unlocking;
	bool lock_dragging;
	double lock_y;
	double lock_from_y;
	double lock_drag_start_y;
	double lock_anim_t;
	struct wlr_texture *lock_clock_tex;
	int lock_clock_w, lock_clock_h;
	int lock_clock_min;
	pid_t cava_pid;
	int cava_fd;
	struct wl_event_source *cava_src;
	uint8_t cava_read_buf[36];
	size_t cava_read_len;
	double cava_target[36];
	double cava_front[36];
	double cava_back[36];
	double cava_vis_alpha;
	struct wlr_texture *lock_cava_tex;
	int lock_cava_w, lock_cava_h;
	float corner_active_rgb[3];
	bool corner_tex_ready;
	int snap_target;
	uint64_t next_col_id;
	bool drop_preview_active;
	int drop_mode; /* 0=none, 1=stack_top, 2=stack_bottom, 3=new_col_left, 4=new_col_right */
	struct tiny_toplevel *drop_target_tl;
	double drop_cur_x, drop_cur_y, drop_cur_w, drop_cur_h;
	double drop_to_x, drop_to_y, drop_to_w, drop_to_h;
	double drop_alpha;

	char wallpaper_path[512];
	double seed_r, seed_g, seed_b;
	int saved_mode_w;
	int saved_mode_h;
	int saved_mode_mhz;

	struct wlr_xdg_shell *xdg_shell;
	struct wlr_xdg_decoration_manager_v1 *xdg_decoration_mgr;
	struct wlr_xdg_activation_v1 *xdg_activation;
	struct wlr_cursor_shape_manager_v1 *cursor_shape_mgr;
	struct wl_listener new_xdg_toplevel;
	struct wl_listener new_xdg_popup;
	struct wl_listener new_toplevel_decoration;
	struct wl_listener request_activate;
	struct wl_listener request_set_shape;

	struct wlr_xwayland *xwayland;
	struct wl_listener xwayland_ready;
	struct wl_listener new_xwayland_surface;

	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *cursor_mgr;
	struct wl_listener cursor_motion;
	struct wl_listener cursor_motion_absolute;
	struct wl_listener cursor_button;
	struct wl_listener cursor_axis;
	struct wl_listener cursor_frame;

	struct wlr_seat *seat;
	struct wl_listener new_input;
	struct wl_listener request_cursor;
	struct wl_listener request_set_selection;
	struct wl_listener request_set_primary_selection;
	struct wl_listener request_start_drag;
	struct wl_listener start_drag;
	struct wl_listener drag_icon_destroy;
	struct wlr_drag_icon *active_drag_icon;
	struct wl_listener seat_kb_focus_change;

	struct wlr_text_input_manager_v3 *text_input_mgr;
	struct wlr_input_method_manager_v2 *input_method_mgr;
	struct wlr_virtual_keyboard_manager_v1 *virtual_kb_mgr;
	struct wlr_input_method_v2 *input_method;
	struct tiny_text_input *active_text_input;
	struct wl_list text_inputs;
	struct wl_list input_popups;
	struct wl_listener new_text_input;
	struct wl_listener new_input_method;
	struct wl_listener new_virtual_keyboard;
	struct wl_listener im_commit;
	struct wl_listener im_new_popup;
	struct wl_listener im_grab_keyboard;
	struct wl_listener im_destroy;
	struct wl_listener im_grab_destroy;

	struct wl_list keyboards;
	struct wl_list toplevels; /* ordered left-to-right for strip */
	struct tiny_toplevel *focused_toplevel;
	struct tiny_toplevel *bar_tl;
	struct tiny_toplevel *launcher_tl;
	struct tiny_toplevel *menu_tl;
	struct tiny_toplevel *draw_tl;
	struct tiny_toplevel *hotkeys_tl;
	uint64_t next_toplevel_id;
	int current_workspace;
	int num_workspaces;
	bool hot_corner_armed;
	bool close_anim_active;
	int close_x, close_y, close_w, close_h;
	double close_t;
	struct wlr_texture *close_tex;
	double close_src_x, close_src_y, close_src_w, close_src_h;
	enum wl_output_transform close_transform;
	bool close_has_blur;
	bool close_was_focused;
	bool focus_glide_active;
	double focus_glide_from_x, focus_glide_from_y, focus_glide_from_w, focus_glide_from_h;
	double focus_glide_cur_x, focus_glide_cur_y, focus_glide_cur_w, focus_glide_cur_h;
	double focus_glide_t;
	struct tiny_toplevel *focus_glide_target;
	bool ws_anim_active;
	int ws_anim_from;
	int ws_anim_to;
	double ws_anim_t;
	struct tiny_toplevel *ws_last_focus[MAX_WORKSPACES + 1];

	int ipc_listen_fd;
	struct wl_event_source *ipc_listen_src;
	struct wl_event_source *bar_respawn_timer;
	bool shutting_down;
	char ipc_sock_path[108];
#define MAX_IPC_CLIENTS 16
	struct tiny_ipc_client {
		struct tiny_server *server;
		int fd;
		struct wl_event_source *src;
		char inbuf[1024];
		size_t inlen;
	} ipc_clients[MAX_IPC_CLIENTS];

	enum tiny_cursor_mode cursor_mode;
	struct tiny_toplevel *grabbed_toplevel;
	bool grab_from_client;
	double grab_x, grab_y;
	double grab_start_x, grab_start_y;
	double grab_start_ratio;
	struct wlr_box grab_geobox;
	uint32_t resize_edges;

	struct wlr_output_layout *output_layout;
	struct wl_list outputs;
	struct wl_listener new_output;

	int scroll_x;
	uint32_t mod_mask;
	const char *mod_name;

	/* GNOME/Niri-style workspace overview mode */
	bool overview_active;
	double overview_t;
	double overview_scroll_y;
	double overview_scroll_vel;
	double ov_wheel_accum;
	struct timespec ov_last_ts;
	bool anim_running;
	struct wlr_texture *ov_bg_tex;
	struct wlr_texture *blur_bg_tex;
	struct wlr_texture *wp_prev_tex;
	struct wlr_texture *wp_prev_blur_tex;
	bool wp_anim_active;
	double wp_anim_t;
	pid_t wp_vid_pid;
	int wp_vid_fd;
	struct wl_event_source *wp_vid_src;
	uint8_t *wp_vid_buf;
	size_t wp_vid_frame_bytes;
	size_t wp_vid_read_len;
	int wp_vid_w;
	int wp_vid_h;
	int wp_vid_loop_frames;
	uint64_t wp_vid_frame_idx;
	bool wp_vid_got_first;
	bool wp_vid_want_anim;
	struct wlr_texture *wp_vid_seam_tex;
	double wp_vid_seam_alpha;
	struct wlr_texture *ov_mask_tex;
	struct wlr_texture *ov_ring_tex;
	int ov_tex_w;
	int ov_tex_h;
	struct tiny_toplevel *ov_drag_tl;
	bool ov_dragging;
	double ov_drag_start_x, ov_drag_start_y;
	double ov_drag_off_x, ov_drag_off_y;
	int ov_drag_target_ws;

	/* Interactive region/fullscreen screenshot overlay */
	struct wlr_scene_tree *shot_tree;
	struct wlr_scene_buffer *shot_bg_buf;
	struct wlr_scene_rect *shot_scrim[4];
	struct wlr_scene_rect *shot_border[4];
	struct wlr_scene_buffer *shot_hint_buf;
	struct wlr_texture *shot_hint_tex;
	cairo_surface_t *shot_frozen_ptr;
	cairo_surface_t *shot_frozen_noptr;
	struct wlr_texture *shot_frozen_ptr_tex;
	struct wlr_texture *shot_frozen_noptr_tex;
	bool screenshot_active;
	int shot_freeze_pending;
	bool shot_show_pointer;
	bool screenshot_dragging;
	bool shot_has_sel;
	double shot_x0, shot_y0, shot_x1, shot_y1;
	bool pending_screenshot;
	struct wlr_box pending_shot_crop;
};

struct tiny_output {
	struct wl_list link;
	struct tiny_server *server;
	struct wlr_output *wlr_output;
	int full_damage_frames;
	struct wl_listener frame;
	struct wl_listener request_state;
	struct wl_listener destroy;
};

struct tiny_toplevel {
	struct wl_list link;
	struct tiny_server *server;
	enum tiny_view_type type;
	union {
		struct wlr_xdg_toplevel *xdg_toplevel;
		struct wlr_xwayland_surface *xwayland_surface;
	};
	struct wlr_scene_tree *scene_tree;
	struct wlr_scene_tree *xwayland_scene;
	struct wlr_scene_rect *borders[4];
	uint64_t id;
	enum tiny_toplevel_role role;

	struct wl_listener map;
	struct wl_listener unmap;
	struct wl_listener commit;
	struct wl_listener destroy;
	struct wl_listener set_title;
	struct wl_listener request_move;
	struct wl_listener request_resize;
	struct wl_listener request_maximize;
	struct wl_listener request_fullscreen;
	/* Xwayland only */
	struct wl_listener associate;
	struct wl_listener dissociate;
	struct wl_listener request_configure;
	struct wl_listener request_activate;
	struct wl_listener set_override_redirect;

	bool associated;
	bool mapped;
	bool override_redirect;
	bool floating;
	bool maximized;
	bool fullscreen;
	double width_ratio;

	int x, y;
	int float_x, float_y;
	int saved_w, saved_h;
	int cfg_x, cfg_y, cfg_w, cfg_h;
	int workspace;
	int snap_side;
	uint64_t col_id;
	int tile_w, tile_h;

	bool anim_active;
	bool anim_resize;
	double anim_t;
	double anim_dur;
	double anim_from_x, anim_from_y;
	int anim_to_x, anim_to_y;
	double anim_from_w, anim_from_h;
	int anim_to_w, anim_to_h;
	int anim_cur_w, anim_cur_h;
	double anim_pos_x, anim_pos_y;
	double anim_pos_w, anim_pos_h;
	int last_w, last_h;
	double focus_anim_t;
	bool open_anim;
	double open_t;
	bool ov_anim_active;
	double ov_anim_t;
	double ov_anim_from_rx, ov_anim_from_ry;
	float ov_anim_from_alpha;
};

struct tiny_popup {
	struct tiny_server *server;
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit;
	struct wl_listener reposition;
	struct wl_listener destroy;
};

struct tiny_decoration {
	struct wlr_xdg_toplevel_decoration_v1 *wlr_decoration;
	struct wl_listener request_mode;
	struct wl_listener destroy;
};

struct tiny_keyboard {
	struct wl_list link;
	struct tiny_server *server;
	struct wlr_keyboard *wlr_keyboard;

	uint32_t suppressed_keys[MAX_SUPPRESSED_KEYS];
	size_t num_suppressed;

	struct wl_listener modifiers;
	struct wl_listener key;
	struct wl_listener destroy;
};

static const float COLOR_BG[4] = {0.078f, 0.071f, 0.094f, 1.0f};
static float COLOR_ACTIVE[4] = {0.816f, 0.737f, 1.000f, 1.0f};
static const float COLOR_INACTIVE[4] = {0.200f, 0.192f, 0.224f, 1.0f};

static const double WIDTH_PRESETS[] = {1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0};
static const size_t NUM_WIDTH_PRESETS = sizeof(WIDTH_PRESETS) / sizeof(WIDTH_PRESETS[0]);

/* Hyprland-style cubic-bezier solver: fast snappy launch, silky exponential settle (0.05, 0.9, 0.1, 1.0) */
static double hypr_cubic_bezier(double t, double x1, double y1, double x2, double y2) {
	if (t <= 0.0) return 0.0;
	if (t >= 1.0) return 1.0;
	double lo = 0.0, hi = 1.0, u = t;
	for (int i = 0; i < 8; i++) {
		double inv = 1.0 - u;
		double bx = 3.0 * inv * inv * u * x1 + 3.0 * inv * u * u * x2 + u * u * u;
		double err = bx - t;
		if (fabs(err) < 1e-6) break;
		if (err < 0.0) lo = u; else hi = u;
		double dbx = 3.0 * inv * inv * x1 + 6.0 * inv * u * (x2 - x1) + 3.0 * u * u * (1.0 - x2);
		if (fabs(dbx) > 1e-6) {
			double next_u = u - err / dbx;
			u = (next_u > lo && next_u < hi) ? next_u : 0.5 * (lo + hi);
		} else {
			u = 0.5 * (lo + hi);
		}
	}
	double inv = 1.0 - u;
	return 3.0 * inv * inv * u * y1 + 3.0 * inv * u * u * y2 + u * u * u;
}

static double hypr_window_curve(double t) {
	return hypr_cubic_bezier(t, 0.05, 0.9, 0.1, 1.0);
}

static double hypr_cushion_curve(double t) {
	return hypr_cubic_bezier(t, 0.22, 1.04, 0.32, 1.05);
}

static void reset_child_signals(void) {
	sigset_t empty;
	sigemptyset(&empty);
	sigprocmask(SIG_SETMASK, &empty, NULL);
	signal(SIGCHLD, SIG_DFL);
	signal(SIGPIPE, SIG_DFL);
	signal(SIGINT, SIG_DFL);
	signal(SIGTERM, SIG_DFL);
}

static void spawn_cmd(const char *cmd) {
	if (fork() == 0) {
		reset_child_signals();
		setsid();
		execl("/bin/sh", "/bin/sh", "-c", cmd, (char *)NULL);
		_exit(127);
	}
}

static void spawn_terminal(void) {
	spawn_cmd("PROMPT_COMMAND='PS1=\"\\[\\e[38;2;136;192;208m\\]╭─\\[\\e[0m\\] \\[\\e[38;2;216;222;233m\\]\\w\\n\\[\\e[38;2;136;192;208m\\]╰─❯ \\[\\e[0m\\]\"' "
		"sh -c 'if command -v kitty >/dev/null 2>&1; then exec kitty "
		"-o \"font_family=JetBrainsMono Nerd Font\" -o \"font_size=10.5\" "
		"-o \"background=#1e242d\" -o \"foreground=#d8dee9\" "
		"-o \"background_opacity=0.50\" -o \"window_padding_width=14\" "
		"-o \"hide_window_decorations=yes\" -o \"confirm_os_window_close=0\" "
		"-o \"cursor=#88c0d0\" -o \"cursor_shape=beam\" -o \"cursor_beam_thickness=1.8\" "
		"-o \"cursor_trail=1\" -o \"copy_on_select=clipboard\" -o \"selection_background=#3b4252\" -o \"selection_foreground=#eceff4\" "
		"-o \"color0=#2e3440\" -o \"color8=#4c566a\" "
		"-o \"color1=#bf616a\" -o \"color9=#bf616a\" "
		"-o \"color2=#a3be8c\" -o \"color10=#a3be8c\" "
		"-o \"color3=#ebcb8b\" -o \"color11=#ebcb8b\" "
		"-o \"color4=#81a1c1\" -o \"color12=#81a1c1\" "
		"-o \"color5=#b48ead\" -o \"color13=#b48ead\" "
		"-o \"color6=#88c0d0\" -o \"color14=#8fbcbb\" "
		"-o \"color7=#e5e9f0\" -o \"color15=#eceff4\"; "
		"elif command -v alacritty >/dev/null 2>&1; then exec alacritty "
		"-o \"window.opacity=0.50\" -o \"window.padding={x=14,y=14}\" -o \"window.decorations=None\" "
		"-o \"cursor.style.shape=Beam\" "
		"-o \"font.normal.family=JetBrainsMono Nerd Font\" -o \"font.size=10.5\" "
		"-o \"colors.primary.background=#1e242d\" -o \"colors.primary.foreground=#d8dee9\"; "
		"elif command -v foot >/dev/null 2>&1; then exec foot; "
		"else exec weston-terminal; fi'");
}

static void spawn_bar(void) {
	if (getenv("TINY_NO_BAR") != NULL) {
		return;
	}
	char exe_path[1024] = {0};
	ssize_t n = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
	if (n > 0) {
		exe_path[n] = '\0';
		char *dir = dirname(exe_path);
		char bar_path[1200];
		snprintf(bar_path, sizeof(bar_path), "%s/tiny-bar", dir);
		if (access(bar_path, X_OK) == 0) {
			if (fork() == 0) {
				reset_child_signals();
				setsid();
				execl(bar_path, bar_path, (char *)NULL);
				_exit(127);
			}
			return;
		}
	}
	spawn_cmd("if command -v tiny-bar >/dev/null 2>&1; then exec tiny-bar; fi");
}

static struct wlr_surface *view_surface(struct tiny_toplevel *tl) {
	if (!tl) {
		return NULL;
	}
	if (tl->type == TINY_VIEW_XDG) {
		return tl->xdg_toplevel ? tl->xdg_toplevel->base->surface : NULL;
	}
	return tl->xwayland_surface ? tl->xwayland_surface->surface : NULL;
}

static const char *view_title(struct tiny_toplevel *tl) {
	if (tl->type == TINY_VIEW_XDG) {
		if (tl->xdg_toplevel->title && tl->xdg_toplevel->title[0]) {
			return tl->xdg_toplevel->title;
		}
		return tl->xdg_toplevel->app_id ? tl->xdg_toplevel->app_id : "Window";
	}
	if (tl->xwayland_surface->title && tl->xwayland_surface->title[0]) {
		return tl->xwayland_surface->title;
	}
	return tl->xwayland_surface->class ? tl->xwayland_surface->class : "X11";
}

static void view_set_geometry(struct tiny_toplevel *tl, int x, int y, int w, int h) {
	if (w < 0) {
		w = 0;
	}
	if (h < 0) {
		h = 0;
	}
	if (tl->type == TINY_VIEW_XDG) {
		if (tl->cfg_w != w || tl->cfg_h != h) {
			tl->cfg_w = w;
			tl->cfg_h = h;
			wlr_xdg_toplevel_set_size(tl->xdg_toplevel, w, h);
		}
	} else if (tl->xwayland_surface) {
		if (tl->cfg_x != x || tl->cfg_y != y || tl->cfg_w != w || tl->cfg_h != h) {
			tl->cfg_x = x;
			tl->cfg_y = y;
			tl->cfg_w = w;
			tl->cfg_h = h;
			wlr_xwayland_surface_configure(tl->xwayland_surface,
				(int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h);
		}
	}
}

static void view_set_activated(struct tiny_toplevel *tl, bool active) {
	if (tl->type == TINY_VIEW_XDG) {
		wlr_xdg_toplevel_set_activated(tl->xdg_toplevel, active);
	} else if (tl->xwayland_surface) {
		if (active && wlr_xwayland_surface_icccm_input_model(tl->xwayland_surface) ==
				WLR_ICCCM_INPUT_MODEL_GLOBAL) {
			wlr_xwayland_surface_offer_focus(tl->xwayland_surface);
		}
		wlr_xwayland_surface_activate(tl->xwayland_surface, active);
	}
}

static void view_set_maximized(struct tiny_toplevel *tl, bool maximized) {
	if (tl->type == TINY_VIEW_XDG) {
		wlr_xdg_toplevel_set_maximized(tl->xdg_toplevel, maximized);
	} else if (tl->xwayland_surface) {
		wlr_xwayland_surface_set_maximized(tl->xwayland_surface, maximized, maximized);
	}
}

static void view_set_fullscreen(struct tiny_toplevel *tl, bool fullscreen) {
	if (tl->type == TINY_VIEW_XDG) {
		wlr_xdg_toplevel_set_fullscreen(tl->xdg_toplevel, fullscreen);
	} else if (tl->xwayland_surface) {
		wlr_xwayland_surface_set_fullscreen(tl->xwayland_surface, fullscreen);
	}
}

static void view_send_close(struct tiny_toplevel *tl) {
	if (tl->type == TINY_VIEW_XDG) {
		wlr_xdg_toplevel_send_close(tl->xdg_toplevel);
	} else if (tl->xwayland_surface) {
		wlr_xwayland_surface_close(tl->xwayland_surface);
	}
}

static void get_toplevel_size(struct tiny_toplevel *tl, int *w, int *h) {
	if (tl->type == TINY_VIEW_XDG) {
		struct wlr_box geo = tl->xdg_toplevel->base->geometry;
		if (geo.width > 0 && geo.height > 0) {
			*w = geo.width;
			*h = geo.height;
			return;
		}
	} else if (tl->xwayland_surface &&
			tl->xwayland_surface->width > 0 && tl->xwayland_surface->height > 0) {
		*w = tl->xwayland_surface->width;
		*h = tl->xwayland_surface->height;
		return;
	}
	struct wlr_surface *s = view_surface(tl);
	*w = s ? s->current.width : 0;
	*h = s ? s->current.height : 0;
}

static int bar_respawn_timer_cb(void *data) {
	struct tiny_server *server = data;
	if (!server->shutting_down && !server->bar_tl) {
		wlr_log(WLR_INFO, "tiny-bar disconnected unexpectedly, respawning...");
		spawn_bar();
	}
	return 0;
}

static void schedule_bar_respawn(struct tiny_server *server) {
	if (server->shutting_down || getenv("TINY_NO_BAR") != NULL || !server->wl_display) {
		return;
	}
	if (!server->bar_respawn_timer) {
		struct wl_event_loop *loop = wl_display_get_event_loop(server->wl_display);
		if (loop) {
			server->bar_respawn_timer = wl_event_loop_add_timer(loop, bar_respawn_timer_cb, server);
		}
	}
	if (server->bar_respawn_timer) {
		wl_event_source_timer_update(server->bar_respawn_timer, 1200);
	}
}

static bool ipc_has_clients(struct tiny_server *server) {
	for (int i = 0; i < MAX_IPC_CLIENTS; i++) {
		if (server->ipc_clients[i].fd >= 0) return true;
	}
	return false;
}

static void ipc_close_slot(struct tiny_server *server, int idx) {
	if (idx < 0 || idx >= MAX_IPC_CLIENTS) return;
	struct tiny_ipc_client *cl = &server->ipc_clients[idx];
	bool had_client = (cl->fd >= 0);
	if (cl->src) {
		wl_event_source_remove(cl->src);
		cl->src = NULL;
	}
	if (cl->fd >= 0) {
		close(cl->fd);
		cl->fd = -1;
	}
	cl->inlen = 0;
	if (had_client && !server->shutting_down && !server->bar_tl && !ipc_has_clients(server)) {
		schedule_bar_respawn(server);
	}
}

static void ipc_close_client(struct tiny_server *server) {
	for (int i = 0; i < MAX_IPC_CLIENTS; i++) {
		if (server->ipc_clients[i].fd >= 0 || server->ipc_clients[i].src) {
			ipc_close_slot(server, i);
		}
	}
}

static void ipc_send_str(struct tiny_server *server, const char *s) {
	if (!s) return;
	size_t len = strlen(s);
	for (int i = 0; i < MAX_IPC_CLIENTS; i++) {
		int fd = server->ipc_clients[i].fd;
		if (fd < 0) continue;
		size_t sent = 0;
		int eagain_retries = 0;
		while (sent < len) {
			ssize_t n = write(fd, s + sent, len - sent);
			if (n > 0) {
				sent += (size_t)n;
				eagain_retries = 0;
			} else if (n < 0 && errno == EINTR) {
				continue;
			} else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && eagain_retries < 5) {
				struct pollfd pfd = { .fd = fd, .events = POLLOUT };
				if (poll(&pfd, 1, 5) > 0 && (pfd.revents & POLLOUT)) {
					eagain_retries++;
					continue;
				}
				break;
			} else {
				if (errno != EAGAIN && errno != EWOULDBLOCK) {
					ipc_close_slot(server, i);
				}
				break;
			}
		}
	}
}

static void ipc_send_window_list(struct tiny_server *server) {
	if (!ipc_has_clients(server)) {
		return;
	}
	int occ_mask = 0;
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW || tl->override_redirect) {
			continue;
		}
		if (tl->workspace >= 1 && tl->workspace <= MAX_WORKSPACES) {
			occ_mask |= (1 << (tl->workspace - 1));
		}
	}
	char ws_line[64];
	snprintf(ws_line, sizeof(ws_line), "WS %d %d %d\n",
		server->current_workspace, occ_mask, server->num_workspaces);
	ipc_send_str(server, ws_line);

	ipc_send_str(server, "WIN_BEGIN\n");
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW || tl->override_redirect) {
			continue;
		}
		const char *raw_title = view_title(tl);
		const char *raw_app_id = (tl->xdg_toplevel && tl->xdg_toplevel->app_id)
			? tl->xdg_toplevel->app_id : "";
		char clean_app_id[96];
		size_t aj = 0;
		for (size_t i = 0; raw_app_id[i] && aj < sizeof(clean_app_id) - 1; i++) {
			char c = raw_app_id[i];
			clean_app_id[aj++] = (c == '\n' || c == '\r' || c == '\t' || c == ' ') ? '-' : c;
		}
		clean_app_id[aj] = '\0';

		char clean_title[160];
		size_t j = 0;
		for (size_t i = 0; raw_title[i] && j < sizeof(clean_title) - 1; i++) {
			char c = raw_title[i];
			clean_title[j++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
		}
		clean_title[j] = '\0';

		char line[320];
		snprintf(line, sizeof(line), "WIN %llu %d %d %s\t%s\n",
			(unsigned long long)tl->id,
			(tl == server->focused_toplevel) ? 1 : 0,
			tl->workspace,
			clean_app_id,
			clean_title);
		ipc_send_str(server, line);
	}
	ipc_send_str(server, "WIN_END\n");
}

static int get_top_inset(struct tiny_server *server) {
	if (server->bar_tl && server->bar_tl->mapped) {
		return BAR_TOP + BAR_HEIGHT;
	}
	return 0;
}

static struct wlr_texture *build_corner_tex(struct tiny_server *server, int corner_idx,
		const float *color) {
	if (!server->renderer) {
		return NULL;
	}
	cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, CORNER_CS, CORNER_CS);
	cairo_t *cr = cairo_create(surf);

	bool is_right = (corner_idx & 1) != 0;
	bool is_bottom = (corner_idx & 2) != 0;
	double cx = is_right ? 0.0 : (double)CORNER_CS;
	double cy = is_bottom ? 0.0 : (double)CORNER_CS;

	cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
	cairo_set_source_rgba(cr, color[0], color[1], color[2], color[3]);
	cairo_set_line_width(cr, (double)BORDER_PX);
	cairo_arc(cr, cx, cy, (double)CORNER_R + (double)BORDER_PX * 0.5, 0.0, 2.0 * G_PI);
	cairo_stroke(cr);
	cairo_surface_flush(surf);
	cairo_destroy(cr);

	struct wlr_texture *tex = wlr_texture_from_pixels(server->renderer, DRM_FORMAT_ARGB8888,
		(uint32_t)cairo_image_surface_get_stride(surf),
		(uint32_t)CORNER_CS, (uint32_t)CORNER_CS,
		cairo_image_surface_get_data(surf));
	cairo_surface_destroy(surf);
	return tex;
}

static void ensure_corner_textures(struct tiny_server *server) {
	if (!server->renderer) {
		return;
	}
	bool active_changed = !server->corner_tex_ready ||
		memcmp(server->corner_active_rgb, COLOR_ACTIVE, sizeof(server->corner_active_rgb)) != 0;
	for (int i = 0; i < 4; i++) {
		if (!server->corner_tex[0][i]) {
			server->corner_tex[0][i] = build_corner_tex(server, i, COLOR_INACTIVE);
		}
		if (active_changed || !server->corner_tex[1][i]) {
			if (server->corner_tex[1][i]) {
				wlr_texture_destroy(server->corner_tex[1][i]);
			}
			server->corner_tex[1][i] = build_corner_tex(server, i, COLOR_ACTIVE);
		}
	}
	memcpy(server->corner_active_rgb, COLOR_ACTIVE, sizeof(server->corner_active_rgb));
	server->corner_tex_ready = true;
}

static void update_toplevel_borders(struct tiny_toplevel *tl) {
	for (int i = 0; i < 4; i++) {
		if (tl->borders[i]) {
			wlr_scene_node_set_enabled(&tl->borders[i]->node, false);
		}
	}
}

static void update_all_borders(struct tiny_server *server) {
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		update_toplevel_borders(tl);
	}
}

static bool scene_buffer_no_input(struct wlr_scene_buffer *buffer, double *sx, double *sy) {
	(void)buffer;
	(void)sx;
	(void)sy;
	return false;
}

struct tiny_pix_buffer {
	struct wlr_buffer base;
	void *data;
	uint32_t format;
	size_t stride;
};

static void pix_buf_destroy(struct wlr_buffer *wlr_buf) {
	struct tiny_pix_buffer *pb = wl_container_of(wlr_buf, pb, base);
	wlr_buffer_finish(wlr_buf);
	free(pb->data);
	free(pb);
}

static bool pix_buf_begin_data_ptr(struct wlr_buffer *wlr_buf, uint32_t flags,
		void **data, uint32_t *format, size_t *stride) {
	(void)flags;
	struct tiny_pix_buffer *pb = wl_container_of(wlr_buf, pb, base);
	*data = pb->data;
	*format = pb->format;
	*stride = pb->stride;
	return true;
}

static void pix_buf_end_data_ptr(struct wlr_buffer *wlr_buf) {
	(void)wlr_buf;
}

static const struct wlr_buffer_impl tiny_pix_buf_impl = {
	.destroy = pix_buf_destroy,
	.begin_data_ptr_access = pix_buf_begin_data_ptr,
	.end_data_ptr_access = pix_buf_end_data_ptr,
};

static struct wlr_buffer *pix_buf_from_cairo(cairo_surface_t *surf) {
	if (!surf || cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
		return NULL;
	}
	cairo_surface_flush(surf);
	int w = cairo_image_surface_get_width(surf);
	int h = cairo_image_surface_get_height(surf);
	int src_stride = cairo_image_surface_get_stride(surf);
	const unsigned char *src = cairo_image_surface_get_data(surf);
	if (w <= 0 || h <= 0 || !src) {
		return NULL;
	}

	size_t dst_stride = (size_t)w * 4;
	uint8_t *copy = malloc(dst_stride * (size_t)h);
	if (!copy) {
		return NULL;
	}
	for (int y = 0; y < h; y++) {
		memcpy(copy + (size_t)y * dst_stride, src + (size_t)y * (size_t)src_stride, dst_stride);
	}

	struct tiny_pix_buffer *pb = calloc(1, sizeof(*pb));
	if (!pb) {
		free(copy);
		return NULL;
	}
	pb->data = copy;
	pb->format = DRM_FORMAT_ARGB8888;
	pb->stride = dst_stride;
	wlr_buffer_init(&pb->base, &tiny_pix_buf_impl, w, h);
	return &pb->base;
}

static void get_config_path(char *out, size_t cap) {
	const char *cfg_home = getenv("XDG_CONFIG_HOME");
	const char *home = getenv("HOME");
	if (cfg_home && cfg_home[0]) {
		snprintf(out, cap, "%s/tiny-niri/config.conf", cfg_home);
	} else if (home && home[0]) {
		snprintf(out, cap, "%s/.config/tiny-niri/config.conf", home);
	} else {
		snprintf(out, cap, "/tmp/tiny-niri-config.conf");
	}
}

static void ensure_parent_dir(const char *file_path) {
	char tmp[512];
	snprintf(tmp, sizeof(tmp), "%s", file_path);
	char *slash = strrchr(tmp, '/');
	if (!slash) {
		return;
	}
	*slash = '\0';
	for (char *p = tmp + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			mkdir(tmp, 0755);
			*p = '/';
		}
	}
	mkdir(tmp, 0755);
}

static void save_config(struct tiny_server *server) {
	char path[512];
	get_config_path(path, sizeof(path));
	ensure_parent_dir(path);

	char tmp_path[528];
	snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
	FILE *f = fopen(tmp_path, "w");
	if (!f) {
		return;
	}
	fprintf(f, "wallpaper=%s\n", server->wallpaper_path);
	fprintf(f, "mode_w=%d\n", server->saved_mode_w);
	fprintf(f, "mode_h=%d\n", server->saved_mode_h);
	fprintf(f, "mode_mhz=%d\n", server->saved_mode_mhz);
	fclose(f);
	rename(tmp_path, path);
}

static void load_config(struct tiny_server *server) {
	server->wallpaper_path[0] = '\0';
	server->seed_r = 0.816;
	server->seed_g = 0.737;
	server->seed_b = 1.000;

	char path[512];
	get_config_path(path, sizeof(path));
	FILE *f = fopen(path, "r");
	if (!f) {
		return;
	}
	char line[600];
	while (fgets(line, sizeof(line), f)) {
		size_t len = strlen(line);
		while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
			line[--len] = '\0';
		}
		if (strncmp(line, "wallpaper=", 10) == 0 && line[10] &&
				strncmp(line + 10, "builtin:", 8) != 0) {
			snprintf(server->wallpaper_path, sizeof(server->wallpaper_path), "%.*s",
				(int)(sizeof(server->wallpaper_path) - 1), line + 10);
		} else if (strncmp(line, "mode_w=", 7) == 0) {
			server->saved_mode_w = atoi(line + 7);
		} else if (strncmp(line, "mode_h=", 7) == 0) {
			server->saved_mode_h = atoi(line + 7);
		} else if (strncmp(line, "mode_mhz=", 9) == 0) {
			server->saved_mode_mhz = atoi(line + 9);
		}
	}
	fclose(f);
}

static void extract_pixbuf_seed_color(struct tiny_server *server, GdkPixbuf *pb) {
	int pw = gdk_pixbuf_get_width(pb);
	int ph = gdk_pixbuf_get_height(pb);
	int n_ch = gdk_pixbuf_get_n_channels(pb);
	int rowstride = gdk_pixbuf_get_rowstride(pb);
	const guchar *px = gdk_pixbuf_read_pixels(pb);
	if (pw <= 0 || ph <= 0 || !px || n_ch < 3) {
		return;
	}

	double bins_w[36] = {0}, bins_r[36] = {0}, bins_g[36] = {0}, bins_b[36] = {0};
	for (int sy = 0; sy < 32; sy++) {
		int y = (sy * ph) / 32;
		const guchar *row = px + (size_t)y * (size_t)rowstride;
		for (int sx = 0; sx < 32; sx++) {
			int x = (sx * pw) / 32;
			double r = row[x * n_ch + 0] / 255.0;
			double g = row[x * n_ch + 1] / 255.0;
			double b = row[x * n_ch + 2] / 255.0;
			double mx = fmax(r, fmax(g, b));
			double mn = fmin(r, fmin(g, b));
			double d = mx - mn;
			double l = (mx + mn) * 0.5;
			double s = (d < 1e-5) ? 0.0 : d / (1.0 - fabs(2.0 * l - 1.0));
			double hue = 0.0;
			if (d >= 1e-5) {
				if (mx == r) hue = fmod((g - b) / d + 6.0, 6.0);
				else if (mx == g) hue = (b - r) / d + 2.0;
				else hue = (r - g) / d + 4.0;
				hue *= 60.0;
			}
			int bin = (int)(hue / 10.0) % 36;
			double wt = (s > 0.16 && l > 0.10 && l < 0.88) ? (s * s * 4.0) : 0.08;
			bins_w[bin] += wt;
			bins_r[bin] += r * wt;
			bins_g[bin] += g * wt;
			bins_b[bin] += b * wt;
		}
	}

	int best = 0;
	for (int i = 1; i < 36; i++) {
		if (bins_w[i] > bins_w[best]) best = i;
	}
	if (bins_w[best] > 0.0) {
		double sr = bins_r[best] / bins_w[best];
		double sg = bins_g[best] / bins_w[best];
		double sb = bins_b[best] / bins_w[best];
		server->seed_r = sr;
		server->seed_g = sg;
		server->seed_b = sb;
		/* Light pastel active window accent matching M3 primary */
		COLOR_ACTIVE[0] = (float)(0.45 + sr * 0.50);
		COLOR_ACTIVE[1] = (float)(0.45 + sg * 0.50);
		COLOR_ACTIVE[2] = (float)(0.45 + sb * 0.50);
	}
}

static bool render_file_wallpaper(struct tiny_server *server, cairo_t *cr, int w, int h,
		const char *path) {
	if (!path || !path[0]) {
		return false;
	}
	GdkPixbuf *raw = gdk_pixbuf_new_from_file(path, NULL);
	if (!raw) {
		return false;
	}
	GdkPixbuf *pb = gdk_pixbuf_apply_embedded_orientation(raw);
	g_object_unref(raw);
	if (!pb) {
		return false;
	}

	extract_pixbuf_seed_color(server, pb);

	int pw = gdk_pixbuf_get_width(pb);
	int ph = gdk_pixbuf_get_height(pb);
	int n_ch = gdk_pixbuf_get_n_channels(pb);
	int rowstride = gdk_pixbuf_get_rowstride(pb);
	const guchar *px = gdk_pixbuf_read_pixels(pb);
	if (pw <= 0 || ph <= 0 || !px || n_ch < 3) {
		g_object_unref(pb);
		return false;
	}

	cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
	unsigned char *dst = cairo_image_surface_get_data(img);
	int dst_stride = cairo_image_surface_get_stride(img);
	for (int y = 0; y < ph; y++) {
		const guchar *srow = px + (size_t)y * (size_t)rowstride;
		uint32_t *drow = (uint32_t *)(dst + (size_t)y * (size_t)dst_stride);
		for (int x = 0; x < pw; x++) {
			uint8_t r = srow[x * n_ch + 0];
			uint8_t g = srow[x * n_ch + 1];
			uint8_t b = srow[x * n_ch + 2];
			uint8_t a = (n_ch >= 4) ? srow[x * n_ch + 3] : 255;
			if (a < 255) {
				r = (uint8_t)((r * a + 127) / 255);
				g = (uint8_t)((g * a + 127) / 255);
				b = (uint8_t)((b * a + 127) / 255);
			}
			drow[x] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
		}
	}
	cairo_surface_mark_dirty(img);

	double scale = fmax((double)w / (double)pw, (double)h / (double)ph);
	double dx = ((double)w - (double)pw * scale) * 0.5;
	double dy = ((double)h - (double)ph * scale) * 0.5;

	cairo_save(cr);
	cairo_translate(cr, dx, dy);
	cairo_scale(cr, scale, scale);
	cairo_set_source_surface(cr, img, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
	cairo_paint(cr);
	cairo_restore(cr);

	cairo_surface_destroy(img);
	g_object_unref(pb);
	return true;
}

static void destroy_overview_textures(struct tiny_server *server) {
	if (server->ov_bg_tex) {
		wlr_texture_destroy(server->ov_bg_tex);
		server->ov_bg_tex = NULL;
	}
	if (server->blur_bg_tex) {
		wlr_texture_destroy(server->blur_bg_tex);
		server->blur_bg_tex = NULL;
	}
	if (server->wp_prev_tex) {
		wlr_texture_destroy(server->wp_prev_tex);
		server->wp_prev_tex = NULL;
	}
	if (server->wp_prev_blur_tex) {
		wlr_texture_destroy(server->wp_prev_blur_tex);
		server->wp_prev_blur_tex = NULL;
	}
	server->wp_anim_active = false;
	if (server->ov_mask_tex) {
		wlr_texture_destroy(server->ov_mask_tex);
		server->ov_mask_tex = NULL;
	}
	if (server->ov_ring_tex) {
		wlr_texture_destroy(server->ov_ring_tex);
		server->ov_ring_tex = NULL;
	}
	for (int f = 0; f < 2; f++) {
		for (int i = 0; i < 4; i++) {
			if (server->corner_tex[f][i]) {
				wlr_texture_destroy(server->corner_tex[f][i]);
				server->corner_tex[f][i] = NULL;
			}
		}
	}
	server->corner_tex_ready = false;
	if (server->close_tex) {
		wlr_texture_destroy(server->close_tex);
		server->close_tex = NULL;
	}
	server->close_anim_active = false;
	server->close_has_blur = false;
	if (server->shot_hint_tex) {
		wlr_texture_destroy(server->shot_hint_tex);
		server->shot_hint_tex = NULL;
	}
	if (server->shot_frozen_ptr) {
		cairo_surface_destroy(server->shot_frozen_ptr);
		server->shot_frozen_ptr = NULL;
	}
	if (server->shot_frozen_noptr) {
		cairo_surface_destroy(server->shot_frozen_noptr);
		server->shot_frozen_noptr = NULL;
	}
	if (server->shot_frozen_ptr_tex) {
		wlr_texture_destroy(server->shot_frozen_ptr_tex);
		server->shot_frozen_ptr_tex = NULL;
	}
	if (server->shot_frozen_noptr_tex) {
		wlr_texture_destroy(server->shot_frozen_noptr_tex);
		server->shot_frozen_noptr_tex = NULL;
	}
	server->ov_tex_w = 0;
	server->ov_tex_h = 0;
}

static void ov_cairo_rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
	double rr = fmin(r, fmin(w, h) * 0.5);
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - rr, y + rr, rr, -G_PI * 0.5, 0.0);
	cairo_arc(cr, x + w - rr, y + h - rr, rr, 0.0, G_PI * 0.5);
	cairo_arc(cr, x + rr, y + h - rr, rr, G_PI * 0.5, G_PI);
	cairo_arc(cr, x + rr, y + rr, rr, G_PI, G_PI * 1.5);
	cairo_close_path(cr);
}

static void ensure_overview_textures(struct tiny_server *server, int w, int h) {
	if (w <= 0 || h <= 0 || !server->renderer) return;
	if (server->ov_mask_tex && server->ov_ring_tex &&
			server->ov_tex_w == w && server->ov_tex_h == h) {
		return;
	}
	if (server->ov_mask_tex) {
		wlr_texture_destroy(server->ov_mask_tex);
		server->ov_mask_tex = NULL;
	}
	if (server->ov_ring_tex) {
		wlr_texture_destroy(server->ov_ring_tex);
		server->ov_ring_tex = NULL;
	}

	cairo_surface_t *ms = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(ms);
	cairo_set_source_rgba(cr, 0.122, 0.125, 0.137, 1.0);
	cairo_paint(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
	ov_cairo_rounded_rect(cr, 0.0, 0.0, (double)w, (double)h, 26.0);
	cairo_fill(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
	ov_cairo_rounded_rect(cr, 1.0, 1.0, (double)w - 2.0, (double)h - 2.0, 25.0);
	cairo_set_line_width(cr, 2.0);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.12);
	cairo_stroke(cr);
	cairo_surface_flush(ms);
	cairo_destroy(cr);
	server->ov_mask_tex = wlr_texture_from_pixels(server->renderer, DRM_FORMAT_ARGB8888,
		(uint32_t)cairo_image_surface_get_stride(ms), (uint32_t)w, (uint32_t)h,
		cairo_image_surface_get_data(ms));
	cairo_surface_destroy(ms);

	cairo_surface_t *rs = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *rcr = cairo_create(rs);
	ov_cairo_rounded_rect(rcr, 1.5, 1.5, (double)w - 3.0, (double)h - 3.0, 25.0);
	cairo_set_line_width(rcr, 3.5);
	cairo_set_source_rgba(rcr, COLOR_ACTIVE[0], COLOR_ACTIVE[1], COLOR_ACTIVE[2], 0.92);
	cairo_stroke(rcr);
	cairo_surface_flush(rs);
	cairo_destroy(rcr);
	server->ov_ring_tex = wlr_texture_from_pixels(server->renderer, DRM_FORMAT_ARGB8888,
		(uint32_t)cairo_image_surface_get_stride(rs), (uint32_t)w, (uint32_t)h,
		cairo_image_surface_get_data(rs));
	cairo_surface_destroy(rs);

	server->ov_tex_w = w;
	server->ov_tex_h = h;
}

static struct wlr_texture *build_blurred_bg_tex(struct wlr_renderer *renderer,
		cairo_surface_t *src, int w, int h) {
	if (!renderer || !src || w <= 0 || h <= 0) return NULL;
	int bw = w / 10, bh = h / 10;
	if (bw < 32) bw = 32;
	if (bh < 20) bh = 20;
	cairo_surface_t *ds = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, bw, bh);
	cairo_t *cr = cairo_create(ds);
	cairo_scale(cr, (double)bw / (double)w, (double)bh / (double)h);
	cairo_set_source_surface(cr, src, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_flush(ds);

	uint32_t *px = (uint32_t *)cairo_image_surface_get_data(ds);
	int stride = cairo_image_surface_get_stride(ds) / 4;
	uint32_t *tmp = malloc((size_t)bw * (size_t)bh * sizeof(uint32_t));
	if (px && tmp) {
		const int rad = 3;
		for (int pass = 0; pass < 2; pass++) {
			for (int y = 0; y < bh; y++) {
				for (int x = 0; x < bw; x++) {
					int r = 0, g = 0, b = 0, cnt = 0;
					for (int k = -rad; k <= rad; k++) {
						int nx = x + k;
						if (nx < 0) nx = 0;
						if (nx >= bw) nx = bw - 1;
						uint32_t c = px[y * stride + nx];
						r += (c >> 16) & 0xff;
						g += (c >> 8) & 0xff;
						b += c & 0xff;
						cnt++;
					}
					tmp[y * bw + x] = 0xff000000u | ((uint32_t)(r / cnt) << 16) |
						((uint32_t)(g / cnt) << 8) | (uint32_t)(b / cnt);
				}
			}
			for (int y = 0; y < bh; y++) {
				for (int x = 0; x < bw; x++) {
					int r = 0, g = 0, b = 0, cnt = 0;
					for (int k = -rad; k <= rad; k++) {
						int ny = y + k;
						if (ny < 0) ny = 0;
						if (ny >= bh) ny = bh - 1;
						uint32_t c = tmp[ny * bw + x];
						r += (c >> 16) & 0xff;
						g += (c >> 8) & 0xff;
						b += c & 0xff;
						cnt++;
					}
					px[y * stride + x] = 0xff000000u | ((uint32_t)(r / cnt) << 16) |
						((uint32_t)(g / cnt) << 8) | (uint32_t)(b / cnt);
				}
			}
		}
		free(tmp);
	}
	cairo_surface_mark_dirty(ds);
	struct wlr_texture *tex = wlr_texture_from_pixels(renderer, DRM_FORMAT_ARGB8888,
		(uint32_t)cairo_image_surface_get_stride(ds), (uint32_t)bw, (uint32_t)bh,
		cairo_image_surface_get_data(ds));
	cairo_surface_destroy(ds);
	return tex;
}

static struct wlr_texture *build_blurred_bg_tex_from_bgra(struct wlr_renderer *renderer,
		const uint8_t *bgra, int w, int h) {
	if (!renderer || !bgra || w <= 0 || h <= 0) return NULL;
	int bw = w / 10, bh = h / 10;
	if (bw < 32) bw = 32;
	if (bh < 20) bh = 20;
	size_t n = (size_t)bw * (size_t)bh;
	uint32_t *px = malloc(n * sizeof(uint32_t));
	uint32_t *tmp = malloc(n * sizeof(uint32_t));
	if (!px || !tmp) {
		free(px);
		free(tmp);
		return NULL;
	}
	const uint32_t *src = (const uint32_t *)bgra;
	for (int y = 0; y < bh; y++) {
		int sy0 = (y * h) / bh;
		int sy1 = ((y * 2 + 1) * h) / (bh * 2);
		if (sy1 >= h) sy1 = h - 1;
		const uint32_t *row0 = src + (size_t)sy0 * (size_t)w;
		const uint32_t *row1 = src + (size_t)sy1 * (size_t)w;
		for (int x = 0; x < bw; x++) {
			int sx0 = (x * w) / bw;
			int sx1 = ((x * 2 + 1) * w) / (bw * 2);
			if (sx1 >= w) sx1 = w - 1;
			uint32_t c0 = row0[sx0];
			uint32_t c1 = row0[sx1];
			uint32_t c2 = row1[sx0];
			uint32_t c3 = row1[sx1];
			uint32_t r = (((c0 >> 16) & 0xff) + ((c1 >> 16) & 0xff) +
				((c2 >> 16) & 0xff) + ((c3 >> 16) & 0xff)) >> 2;
			uint32_t g = (((c0 >> 8) & 0xff) + ((c1 >> 8) & 0xff) +
				((c2 >> 8) & 0xff) + ((c3 >> 8) & 0xff)) >> 2;
			uint32_t b = ((c0 & 0xff) + (c1 & 0xff) +
				(c2 & 0xff) + (c3 & 0xff)) >> 2;
			px[(size_t)y * (size_t)bw + (size_t)x] = 0xff000000u | (r << 16) | (g << 8) | b;
		}
	}
	const int rad = 3;
	for (int pass = 0; pass < 2; pass++) {
		for (int y = 0; y < bh; y++) {
			for (int x = 0; x < bw; x++) {
				int r = 0, g = 0, b = 0, cnt = 0;
				for (int k = -rad; k <= rad; k++) {
					int nx = x + k;
					if (nx < 0) nx = 0;
					if (nx >= bw) nx = bw - 1;
					uint32_t c = px[(size_t)y * (size_t)bw + (size_t)nx];
					r += (c >> 16) & 0xff;
					g += (c >> 8) & 0xff;
					b += c & 0xff;
					cnt++;
				}
				tmp[(size_t)y * (size_t)bw + (size_t)x] = 0xff000000u |
					((uint32_t)(r / cnt) << 16) | ((uint32_t)(g / cnt) << 8) | (uint32_t)(b / cnt);
			}
		}
		for (int y = 0; y < bh; y++) {
			for (int x = 0; x < bw; x++) {
				int r = 0, g = 0, b = 0, cnt = 0;
				for (int k = -rad; k <= rad; k++) {
					int ny = y + k;
					if (ny < 0) ny = 0;
					if (ny >= bh) ny = bh - 1;
					uint32_t c = tmp[(size_t)ny * (size_t)bw + (size_t)x];
					r += (c >> 16) & 0xff;
					g += (c >> 8) & 0xff;
					b += c & 0xff;
					cnt++;
				}
				px[(size_t)y * (size_t)bw + (size_t)x] = 0xff000000u |
					((uint32_t)(r / cnt) << 16) | ((uint32_t)(g / cnt) << 8) | (uint32_t)(b / cnt);
			}
		}
	}
	struct wlr_texture *tex = wlr_texture_from_pixels(renderer, DRM_FORMAT_ARGB8888,
		(uint32_t)(bw * 4), (uint32_t)bw, (uint32_t)bh, px);
	free(px);
	free(tmp);
	return tex;
}

static void schedule_all_outputs(struct tiny_server *server);
static void ipc_send_output_state(struct tiny_server *server);

static bool is_video_wallpaper_path(const char *path) {
	if (!path || !path[0]) return false;
	const char *dot = strrchr(path, '.');
	if (!dot) return false;
	return g_ascii_strcasecmp(dot, ".mp4") == 0 ||
		g_ascii_strcasecmp(dot, ".webm") == 0 ||
		g_ascii_strcasecmp(dot, ".mkv") == 0 ||
		g_ascii_strcasecmp(dot, ".mov") == 0;
}

static void extract_bgra_seed_color(struct tiny_server *server, const uint8_t *px, int pw, int ph) {
	if (!px || pw <= 0 || ph <= 0) return;
	double bins_w[36] = {0}, bins_r[36] = {0}, bins_g[36] = {0}, bins_b[36] = {0};
	for (int sy = 0; sy < 32; sy++) {
		int y = (sy * ph) / 32;
		const uint8_t *row = px + (size_t)y * (size_t)(pw * 4);
		for (int sx = 0; sx < 32; sx++) {
			int x = (sx * pw) / 32;
			double b = row[x * 4 + 0] / 255.0;
			double g = row[x * 4 + 1] / 255.0;
			double r = row[x * 4 + 2] / 255.0;
			double mx = fmax(r, fmax(g, b));
			double mn = fmin(r, fmin(g, b));
			double d = mx - mn;
			double l = (mx + mn) * 0.5;
			double s = (d < 1e-5) ? 0.0 : d / (1.0 - fabs(2.0 * l - 1.0));
			double hue = 0.0;
			if (d >= 1e-5) {
				if (mx == r) hue = fmod((g - b) / d + 6.0, 6.0);
				else if (mx == g) hue = (b - r) / d + 2.0;
				else hue = (r - g) / d + 4.0;
				hue *= 60.0;
			}
			int bin = (int)(hue / 10.0) % 36;
			double wt = (s > 0.16 && l > 0.10 && l < 0.88) ? (s * s * 4.0) : 0.08;
			bins_w[bin] += wt;
			bins_r[bin] += r * wt;
			bins_g[bin] += g * wt;
			bins_b[bin] += b * wt;
		}
	}
	int best = 0;
	for (int i = 1; i < 36; i++) {
		if (bins_w[i] > bins_w[best]) best = i;
	}
	if (bins_w[best] > 0.0) {
		double sr = bins_r[best] / bins_w[best];
		double sg = bins_g[best] / bins_w[best];
		double sb = bins_b[best] / bins_w[best];
		server->seed_r = sr;
		server->seed_g = sg;
		server->seed_b = sb;
		COLOR_ACTIVE[0] = (float)(0.45 + sr * 0.50);
		COLOR_ACTIVE[1] = (float)(0.45 + sg * 0.50);
		COLOR_ACTIVE[2] = (float)(0.45 + sb * 0.50);
	}
}

static void stop_video_wallpaper(struct tiny_server *server) {
	if (server->wp_vid_src) {
		wl_event_source_remove(server->wp_vid_src);
		server->wp_vid_src = NULL;
	}
	if (server->wp_vid_fd >= 0) {
		close(server->wp_vid_fd);
		server->wp_vid_fd = -1;
	}
	if (server->wp_vid_pid > 0) {
		kill(server->wp_vid_pid, SIGTERM);
		waitpid(server->wp_vid_pid, NULL, WNOHANG);
		server->wp_vid_pid = -1;
	}
	free(server->wp_vid_buf);
	server->wp_vid_buf = NULL;
	server->wp_vid_frame_bytes = 0;
	server->wp_vid_read_len = 0;
	server->wp_vid_w = 0;
	server->wp_vid_h = 0;
	server->wp_vid_loop_frames = 0;
	server->wp_vid_frame_idx = 0;
	server->wp_vid_got_first = false;
	server->wp_vid_want_anim = false;
	if (server->wp_vid_seam_tex) {
		wlr_texture_destroy(server->wp_vid_seam_tex);
		server->wp_vid_seam_tex = NULL;
	}
	server->wp_vid_seam_alpha = 0.0;
}

static void probe_video_info(const char *path, double *out_dur, double *out_fps) {
	*out_dur = 0.0;
	*out_fps = 30.0;
	int pfd[2];
	if (pipe(pfd) != 0) return;
	pid_t pid = fork();
	if (pid < 0) {
		close(pfd[0]);
		close(pfd[1]);
		return;
	}
	if (pid == 0) {
		dup2(pfd[1], STDOUT_FILENO);
		int devnull = open("/dev/null", O_WRONLY);
		if (devnull >= 0) {
			dup2(devnull, STDERR_FILENO);
			close(devnull);
		}
		close(pfd[0]);
		close(pfd[1]);
		execlp("ffprobe", "ffprobe",
			"-v", "error",
			"-select_streams", "v:0",
			"-show_entries", "stream=avg_frame_rate,r_frame_rate:format=duration",
			"-of", "default=noprint_wrappers=1:nokey=0",
			path, (char *)NULL);
		_exit(127);
	}
	close(pfd[1]);
	char buf[256] = {0};
	size_t off = 0;
	while (off + 1 < sizeof(buf)) {
		ssize_t n = read(pfd[0], buf + off, sizeof(buf) - 1 - off);
		if (n <= 0) break;
		off += (size_t)n;
	}
	close(pfd[0]);
	waitpid(pid, NULL, 0);

	double fps_avg = 0.0, fps_r = 0.0;
	char *saveptr = NULL;
	for (char *line = strtok_r(buf, "\r\n", &saveptr); line; line = strtok_r(NULL, "\r\n", &saveptr)) {
		if (strncmp(line, "duration=", 9) == 0) {
			double d = atof(line + 9);
			if (d > 0.0 && d < 86400.0) *out_dur = d;
		} else if (strncmp(line, "avg_frame_rate=", 15) == 0 ||
				strncmp(line, "r_frame_rate=", 13) == 0) {
			const char *val = strchr(line, '=') + 1;
			double num = 0.0, den = 1.0;
			if (sscanf(val, "%lf/%lf", &num, &den) == 2 && den > 0.0) {
				double f = num / den;
				if (f >= 1.0 && f <= 240.0) {
					if (line[0] == 'a') fps_avg = f;
					else fps_r = f;
				}
			} else {
				double f = atof(val);
				if (f >= 1.0 && f <= 240.0) {
					if (line[0] == 'a') fps_avg = f;
					else fps_r = f;
				}
			}
		}
	}
	double fps = (fps_avg > 0.0) ? fps_avg : ((fps_r > 0.0) ? fps_r : 30.0);
	if (fps > 90.0) fps = 90.0;
	*out_fps = fps;
}

static int wp_vid_on_data(int fd, uint32_t mask, void *data) {
	struct tiny_server *server = data;
	if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
		stop_video_wallpaper(server);
		return 0;
	}
	if (!server->wp_vid_buf || server->wp_vid_frame_bytes == 0) {
		stop_video_wallpaper(server);
		return 0;
	}
	bool got_frame = false;
	for (int iter = 0; iter < 128; iter++) {
		size_t need = server->wp_vid_frame_bytes - server->wp_vid_read_len;
		ssize_t n = read(fd, server->wp_vid_buf + server->wp_vid_read_len, need);
		if (n < 0) {
			if (errno == EAGAIN || errno == EWOULDBLOCK) break;
			stop_video_wallpaper(server);
			return 0;
		}
		if (n == 0) {
			stop_video_wallpaper(server);
			return 0;
		}
		server->wp_vid_read_len += (size_t)n;
		if (server->wp_vid_read_len >= server->wp_vid_frame_bytes) {
			server->wp_vid_read_len = 0;
			got_frame = true;

			int vw = server->wp_vid_w;
			int vh = server->wp_vid_h;
			if (!server->wp_vid_got_first) {
				server->wp_vid_got_first = true;
				extract_bgra_seed_color(server, server->wp_vid_buf, vw, vh);
				update_all_borders(server);
				ipc_send_output_state(server);
				if (server->wp_vid_want_anim) {
					server->wp_anim_active = true;
					server->wp_anim_t = 0.0;
					server->wp_vid_want_anim = false;
				}
			}

			/* Seamless loop boundary: crossfade outgoing tail frame into incoming head frame */
			bool at_loop_seam = (server->wp_vid_loop_frames >= 30 &&
				server->wp_vid_frame_idx > 0 &&
				(server->wp_vid_frame_idx % (uint64_t)server->wp_vid_loop_frames) == 0);
			if (at_loop_seam && server->ov_bg_tex) {
				if (server->wp_vid_seam_tex) {
					wlr_texture_destroy(server->wp_vid_seam_tex);
				}
				server->wp_vid_seam_tex = server->ov_bg_tex;
				server->ov_bg_tex = NULL;
				server->wp_vid_seam_alpha = 1.0;
			} else if (server->ov_bg_tex) {
				wlr_texture_destroy(server->ov_bg_tex);
				server->ov_bg_tex = NULL;
			}

			if (server->renderer) {
				server->ov_bg_tex = wlr_texture_from_pixels(
					server->renderer, DRM_FORMAT_ARGB8888,
					(uint32_t)(vw * 4), (uint32_t)vw, (uint32_t)vh,
					server->wp_vid_buf);
				if (server->blur_bg_tex) {
					wlr_texture_destroy(server->blur_bg_tex);
					server->blur_bg_tex = NULL;
				}
				server->blur_bg_tex = build_blurred_bg_tex_from_bgra(
					server->renderer, server->wp_vid_buf, vw, vh);
			}
			server->wp_vid_frame_idx++;
			break;
		}
	}
	if (got_frame) {
		schedule_all_outputs(server);
	}
	return 0;
}

static bool start_video_wallpaper(struct tiny_server *server, const char *path,
		int out_w, int out_h, bool animate) {
	stop_video_wallpaper(server);
	if (!server->wl_display || !path || !path[0] || out_w <= 0 || out_h <= 0) {
		return false;
	}
	int vw = out_w;
	int vh = out_h;
	if (vw < 160) vw = 160;
	if (vh < 90) vh = 90;

	size_t fbytes = (size_t)vw * (size_t)vh * 4;
	uint8_t *buf = malloc(fbytes);
	if (!buf) return false;

	double dur = 0.0, play_fps = 30.0;
	probe_video_info(path, &dur, &play_fps);
	int loop_frames = (dur >= 1.25) ? (int)lround(dur * play_fps) : 0;

	int pfd[2];
	if (pipe(pfd) != 0) {
		free(buf);
		return false;
	}

	char vf[320];
	if (play_fps >= 89.9) {
		snprintf(vf, sizeof(vf),
			"fps=90,scale=%d:%d:force_original_aspect_ratio=increase:flags=lanczos+accurate_rnd+full_chroma_int+full_chroma_inp,crop=%d:%d",
			vw, vh, vw, vh);
	} else {
		snprintf(vf, sizeof(vf),
			"scale=%d:%d:force_original_aspect_ratio=increase:flags=lanczos+accurate_rnd+full_chroma_int+full_chroma_inp,crop=%d:%d",
			vw, vh, vw, vh);
	}

	pid_t pid = fork();
	if (pid < 0) {
		close(pfd[0]);
		close(pfd[1]);
		free(buf);
		return false;
	}
	if (pid == 0) {
		dup2(pfd[1], STDOUT_FILENO);
		int devnull = open("/dev/null", O_WRONLY);
		if (devnull >= 0) {
			dup2(devnull, STDERR_FILENO);
			close(devnull);
		}
		close(pfd[0]);
		close(pfd[1]);
		execlp("ffmpeg", "ffmpeg",
			"-hide_banner", "-loglevel", "error",
			"-re", "-stream_loop", "-1",
			"-i", path,
			"-an", "-sn", "-dn",
			"-sws_flags", "lanczos+accurate_rnd+full_chroma_int+full_chroma_inp",
			"-vf", vf,
			"-f", "rawvideo", "-pix_fmt", "bgra",
			"pipe:1", (char *)NULL);
		_exit(127);
	}

	close(pfd[1]);
	int flags = fcntl(pfd[0], F_GETFL, 0);
	if (flags >= 0) {
		fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);
	}
	fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
#ifdef F_SETPIPE_SZ
	fcntl(pfd[0], F_SETPIPE_SZ, 1024 * 1024);
#endif

	server->wp_vid_pid = pid;
	server->wp_vid_fd = pfd[0];
	server->wp_vid_buf = buf;
	server->wp_vid_frame_bytes = fbytes;
	server->wp_vid_read_len = 0;
	server->wp_vid_w = vw;
	server->wp_vid_h = vh;
	server->wp_vid_loop_frames = loop_frames;
	server->wp_vid_frame_idx = 0;
	server->wp_vid_got_first = false;
	server->wp_vid_want_anim = animate;

	struct wl_event_loop *loop = wl_display_get_event_loop(server->wl_display);
	server->wp_vid_src = wl_event_loop_add_fd(
		loop, pfd[0], WL_EVENT_READABLE, wp_vid_on_data, server);
	if (!server->wp_vid_src) {
		stop_video_wallpaper(server);
		return false;
	}
	return true;
}

static void update_background_ex(struct tiny_server *server, bool animate) {
	struct wlr_box box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &box);
	if (box.width <= 0 || box.height <= 0) {
		return;
	}
	wlr_scene_rect_set_size(server->bg_rect, box.width, box.height);
	wlr_scene_node_set_position(&server->bg_rect->node, box.x, box.y);

	stop_video_wallpaper(server);

	if (server->wp_prev_tex) {
		wlr_texture_destroy(server->wp_prev_tex);
		server->wp_prev_tex = NULL;
	}
	if (server->wp_prev_blur_tex) {
		wlr_texture_destroy(server->wp_prev_blur_tex);
		server->wp_prev_blur_tex = NULL;
	}
	server->wp_anim_active = false;
	server->wp_anim_t = 0.0;

	if (animate && server->ov_bg_tex) {
		server->wp_prev_tex = server->ov_bg_tex;
		server->ov_bg_tex = NULL;
		server->wp_prev_blur_tex = server->blur_bg_tex;
		server->blur_bg_tex = NULL;
	} else {
		if (server->ov_bg_tex) {
			wlr_texture_destroy(server->ov_bg_tex);
			server->ov_bg_tex = NULL;
		}
		if (server->blur_bg_tex) {
			wlr_texture_destroy(server->blur_bg_tex);
			server->blur_bg_tex = NULL;
		}
	}
	if (server->ov_ring_tex) {
		wlr_texture_destroy(server->ov_ring_tex);
		server->ov_ring_tex = NULL;
	}

	if (!server->wallpaper_path[0]) {
		server->seed_r = 0.816;
		server->seed_g = 0.737;
		server->seed_b = 1.000;
		COLOR_ACTIVE[0] = 0.816f;
		COLOR_ACTIVE[1] = 0.737f;
		COLOR_ACTIVE[2] = 1.000f;
		if (server->bg_buf) {
			wlr_scene_node_set_enabled(&server->bg_buf->node, false);
		}
		if (animate && server->wp_prev_tex) {
			server->wp_anim_active = true;
			server->wp_anim_t = 0.0;
		}
		update_all_borders(server);
		return;
	}

	if (is_video_wallpaper_path(server->wallpaper_path)) {
		if (server->bg_buf) {
			wlr_scene_node_set_enabled(&server->bg_buf->node, false);
		}
		int phys_w = box.width, phys_h = box.height;
		struct tiny_output *out;
		wl_list_for_each(out, &server->outputs, link) {
			if (out->wlr_output && out->wlr_output->width > 0 && out->wlr_output->height > 0) {
				if (out->wlr_output->width > phys_w) phys_w = out->wlr_output->width;
				if (out->wlr_output->height > phys_h) phys_h = out->wlr_output->height;
			}
		}
		if (start_video_wallpaper(server, server->wallpaper_path, phys_w, phys_h, animate)) {
			return;
		}
		server->wallpaper_path[0] = '\0';
		update_all_borders(server);
		return;
	}

	cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, box.width, box.height);
	cairo_t *cr = cairo_create(surf);
	bool loaded = render_file_wallpaper(server, cr, box.width, box.height, server->wallpaper_path);
	cairo_destroy(cr);

	if (!loaded) {
		cairo_surface_destroy(surf);
		server->wallpaper_path[0] = '\0';
		if (server->bg_buf) {
			wlr_scene_node_set_enabled(&server->bg_buf->node, false);
		}
		if (animate && server->wp_prev_tex) {
			server->wp_anim_active = true;
			server->wp_anim_t = 0.0;
		}
		update_all_borders(server);
		return;
	}

	cairo_surface_flush(surf);
	if (server->renderer) {
		server->ov_bg_tex = wlr_texture_from_pixels(server->renderer, DRM_FORMAT_ARGB8888,
			(uint32_t)cairo_image_surface_get_stride(surf),
			(uint32_t)box.width, (uint32_t)box.height,
			cairo_image_surface_get_data(surf));
		server->blur_bg_tex = build_blurred_bg_tex(server->renderer, surf,
			box.width, box.height);
	}

	struct wlr_buffer *wbuf = pix_buf_from_cairo(surf);
	cairo_surface_destroy(surf);
	if (!wbuf) {
		return;
	}
	if (!server->bg_buf) {
		server->bg_buf = wlr_scene_buffer_create(server->bg_tree, wbuf);
		server->bg_buf->point_accepts_input = scene_buffer_no_input;
	} else {
		wlr_scene_buffer_set_buffer(server->bg_buf, wbuf);
	}
	wlr_scene_node_set_position(&server->bg_buf->node, box.x, box.y);
	wlr_scene_node_set_enabled(&server->bg_buf->node, true);
	wlr_scene_node_raise_to_top(&server->bg_buf->node);
	wlr_buffer_drop(wbuf);
	if (animate && (server->wp_prev_tex || server->ov_bg_tex)) {
		server->wp_anim_active = true;
		server->wp_anim_t = 0.0;
	}
	update_all_borders(server);
}

static void update_background(struct tiny_server *server) {
	update_background_ex(server, false);
}



static int compute_tiled_width(struct tiny_toplevel *tl, int avail_w) {
	double ratio = tl->maximized ? 1.0 : tl->width_ratio;
	if (ratio < 0.2) {
		ratio = 0.2;
	} else if (ratio > 1.0) {
		ratio = 1.0;
	}
	int w;
	if (ratio >= 0.99) {
		w = avail_w;
	} else {
		int two_slot_w = avail_w - STRIP_GAP;
		w = (int)lround((double)(two_slot_w > 200 ? two_slot_w : avail_w) * ratio);
	}
	if (tl->type == TINY_VIEW_XDG && tl->xdg_toplevel) {
		int mw = tl->xdg_toplevel->current.min_width;
		if (mw > w && mw <= avail_w) {
			w = mw;
		}
	}
	return w > 120 ? w : 120;
}

static bool is_tiled_in_ws(const struct tiny_toplevel *tl, int ws) {
	return tl && tl->mapped && tl->role == TINY_ROLE_WINDOW &&
		!tl->override_redirect && !tl->floating && !tl->fullscreen &&
		tl->workspace == ws;
}

static uint64_t ensure_col_id(struct tiny_toplevel *tl) {
	if (!tl) return 0;
	if (tl->col_id == 0) {
		tl->col_id = ++tl->server->next_col_id;
	}
	return tl->col_id;
}

static void sync_column_width_ratio(struct tiny_toplevel *tl, double ratio, bool maximized) {
	if (!tl || tl->floating || tl->fullscreen) return;
	uint64_t cid = ensure_col_id(tl);
	struct tiny_toplevel *it;
	wl_list_for_each(it, &tl->server->toplevels, link) {
		if (is_tiled_in_ws(it, tl->workspace) && it->col_id == cid) {
			it->width_ratio = ratio;
			it->maximized = maximized;
			it->snap_side = 0;
		}
	}
}

static void apply_strip_positions(struct tiny_server *server) {
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	if (out_box.width <= 0 || out_box.height <= 0) {
		return;
	}
	int top_inset = get_top_inset(server);
	int avail_w = out_box.width - 2 * STRIP_GAP;
	int avail_h = out_box.height - top_inset - 2 * STRIP_GAP;
	if (avail_w < 200) {
		avail_w = out_box.width;
	}
	if (avail_h < 200) {
		avail_h = out_box.height - top_inset;
	}

	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW ||
				tl->override_redirect || tl->floating || tl->fullscreen ||
				tl->workspace != server->current_workspace) {
			continue;
		}
		if (tl == server->grabbed_toplevel && server->cursor_mode == TINY_CURSOR_MOVE) {
			continue;
		}
		int sx = tl->x - server->scroll_x;
		int sy = tl->y;
		int tw = (tl->tile_w > 0) ? tl->tile_w : compute_tiled_width(tl, avail_w);
		int th = (tl->tile_h > 0) ? tl->tile_h : avail_h;
		wlr_scene_node_set_position(&tl->scene_tree->node, sx, sy);
		view_set_geometry(tl, sx, sy, tw, th);
		update_toplevel_borders(tl);
	}
}

static void relayout_tiled(struct tiny_server *server, bool adjust_scroll) {
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	if (out_box.width <= 0 || out_box.height <= 0) {
		return;
	}

	int top_inset = get_top_inset(server);
	if (server->panel_tree) {
		wlr_scene_node_set_enabled(&server->panel_tree->node, true);
		wlr_scene_node_raise_to_top(&server->panel_tree->node);
	}
	if (server->bar_tl && server->bar_tl->mapped) {
		int bw = out_box.width - 2 * BAR_MARGIN_X;
		if (bw < 200) {
			bw = out_box.width;
		}
		int bx = out_box.x + BAR_MARGIN_X;
		int by = out_box.y + BAR_TOP;
		view_set_geometry(server->bar_tl, bx, by, bw, BAR_HEIGHT);
		wlr_scene_node_set_enabled(&server->bar_tl->scene_tree->node, true);
		wlr_scene_node_set_position(&server->bar_tl->scene_tree->node, bx, by);
	}
	if (server->launcher_tl && server->launcher_tl->mapped) {
		int lw = out_box.width;
		int lh = out_box.height - top_inset;
		if (lh < 200) lh = out_box.height;
		int lx = out_box.x;
		int ly = out_box.y + top_inset;
		view_set_geometry(server->launcher_tl, lx, ly, lw, lh);
		wlr_scene_node_set_enabled(&server->launcher_tl->scene_tree->node, true);
		wlr_scene_node_set_position(&server->launcher_tl->scene_tree->node, lx, ly);
		wlr_scene_node_raise_to_top(&server->launcher_tl->scene_tree->node);
	}
	if (server->menu_tl && server->menu_tl->mapped) {
		int mw = out_box.width;
		int mh = out_box.height - top_inset;
		if (mh < 200) mh = out_box.height;
		int mx = out_box.x;
		int my = out_box.y + top_inset;
		view_set_geometry(server->menu_tl, mx, my, mw, mh);
		wlr_scene_node_set_enabled(&server->menu_tl->scene_tree->node, true);
		wlr_scene_node_set_position(&server->menu_tl->scene_tree->node, mx, my);
		wlr_scene_node_raise_to_top(&server->menu_tl->scene_tree->node);
	}
	if (server->draw_tl && server->draw_tl->mapped) {
		int dw = out_box.width;
		int dh = out_box.height - top_inset;
		if (dh < 200) dh = out_box.height;
		int dx = out_box.x;
		int dy = out_box.y + top_inset;
		view_set_geometry(server->draw_tl, dx, dy, dw, dh);
		wlr_scene_node_set_enabled(&server->draw_tl->scene_tree->node, true);
		wlr_scene_node_set_position(&server->draw_tl->scene_tree->node, dx, dy);
	}
	if (server->hotkeys_tl && server->hotkeys_tl->mapped) {
		int hw = out_box.width;
		int hh = out_box.height - top_inset;
		if (hh < 200) hh = out_box.height;
		int hx = out_box.x;
		int hy = out_box.y + top_inset;
		view_set_geometry(server->hotkeys_tl, hx, hy, hw, hh);
		wlr_scene_node_set_enabled(&server->hotkeys_tl->scene_tree->node, true);
		wlr_scene_node_set_position(&server->hotkeys_tl->scene_tree->node, hx, hy);
		wlr_scene_node_raise_to_top(&server->hotkeys_tl->scene_tree->node);
	}

	int avail_w = out_box.width - 2 * STRIP_GAP;
	int avail_h = out_box.height - top_inset - 2 * STRIP_GAP;
	if (avail_w < 200) {
		avail_w = out_box.width;
	}
	if (avail_h < 200) {
		avail_h = out_box.height - top_inset;
	}

	int cursor_x = out_box.x + STRIP_GAP;
	int top_y = out_box.y + top_inset + STRIP_GAP;
	int tiled_count = 0;
	int col_count = 0;
	struct tiny_toplevel *tiled_arr[64];

	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW || tl->override_redirect) {
			continue;
		}
		bool vis = (tl->workspace == server->current_workspace) ||
			(server->ws_anim_active && tl->workspace == server->ws_anim_from);
		wlr_scene_node_set_enabled(&tl->scene_tree->node, vis);
		if (!vis || tl->workspace != server->current_workspace) {
			continue;
		}
		if (tl->fullscreen) {
			view_set_geometry(tl, out_box.x, out_box.y, out_box.width, out_box.height);
			wlr_scene_node_set_position(&tl->scene_tree->node, out_box.x, out_box.y);
			wlr_scene_node_raise_to_top(&tl->scene_tree->node);
			continue;
		}
		tl->workspace = server->current_workspace;
		wlr_scene_node_set_enabled(&tl->scene_tree->node, true);

		if (tl->floating) {
			continue;
		}
		ensure_col_id(tl);
		if (tiled_count < 64) {
			tiled_arr[tiled_count++] = tl;
		}
	}

	/* Group contiguous windows with the same col_id into vertical stacked columns */
	int idx = 0;
	while (idx < tiled_count) {
		uint64_t cid = tiled_arr[idx]->col_id;
		int end = idx + 1;
		while (end < tiled_count && tiled_arr[end]->col_id == cid) {
			end++;
		}
		int cnt = end - idx;
		int col_w = compute_tiled_width(tiled_arr[idx], avail_w);
		int total_gaps = (cnt - 1) * STRIP_GAP;
		int usable_h = avail_h - total_gaps;
		if (usable_h < cnt * 80) usable_h = cnt * 80;
		int base_h = usable_h / cnt;
		int rem_h = usable_h - base_h * cnt;
		int cur_y = top_y;
		for (int k = idx; k < end; k++) {
			int h = base_h + ((k == end - 1) ? rem_h : 0);
			tiled_arr[k]->x = cursor_x;
			tiled_arr[k]->y = cur_y;
			tiled_arr[k]->tile_w = col_w;
			tiled_arr[k]->tile_h = h;
			cur_y += h + STRIP_GAP;
		}
		cursor_x += col_w + STRIP_GAP;
		col_count++;
		idx = end;
	}

	if (col_count == 1 && tiled_count >= 1 &&
			tiled_arr[0]->snap_side == 2 && !tiled_arr[0]->maximized) {
		int target_w = tiled_arr[0]->tile_w;
		int right_x = out_box.x + out_box.width - STRIP_GAP - target_w;
		for (int k = 0; k < tiled_count; k++) {
			tiled_arr[k]->x = right_x;
		}
		cursor_x = out_box.x + out_box.width;
	}

	int total_w = cursor_x - out_box.x;
	int max_scroll = total_w - out_box.width;
	if (max_scroll < 0) {
		max_scroll = 0;
	}

	if (adjust_scroll && server->focused_toplevel &&
			!server->focused_toplevel->floating &&
			!server->focused_toplevel->fullscreen &&
			server->focused_toplevel->mapped) {
		struct tiny_toplevel *f = server->focused_toplevel;
		int fw = (f->tile_w > 0) ? f->tile_w : compute_tiled_width(f, avail_w);
		int left_edge = out_box.x + STRIP_GAP;
		int right_edge = out_box.x + out_box.width - STRIP_GAP;

		if (f->x - server->scroll_x < left_edge) {
			server->scroll_x = f->x - left_edge;
		} else if (f->x + fw - server->scroll_x > right_edge) {
			server->scroll_x = f->x + fw - right_edge;
		}
	}

	if (tiled_count == 0 || server->scroll_x < 0) {
		server->scroll_x = 0;
	} else if (server->scroll_x > max_scroll) {
		server->scroll_x = max_scroll;
	}

	apply_strip_positions(server);
	update_all_borders(server);
}

static void schedule_all_outputs(struct tiny_server *server);
static void lock_cava_start(struct tiny_server *server);
static void lock_cava_stop(struct tiny_server *server);
static void stop_video_wallpaper(struct tiny_server *server);
static void ipc_send_output_state(struct tiny_server *server);

static void relayout_tiled_anim(struct tiny_server *server, bool adjust_scroll,
		struct tiny_toplevel *extra_tl) {
	struct {
		struct tiny_toplevel *tl;
		double old_x;
		double old_y;
		double old_w;
		double old_h;
		bool unplaced;
	} snap[64];
	int nsnap = 0;
	int old_scroll_x = server->scroll_x;

	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW ||
				tl->override_redirect || tl->fullscreen ||
				tl->workspace != server->current_workspace) {
			continue;
		}
		if (tl != extra_tl && tl->floating) {
			continue;
		}
		if (nsnap < 64) {
			snap[nsnap].tl = tl;
			snap[nsnap].unplaced = (!tl->floating && tl->x == 0 && tl->y == 0 &&
				tl->scene_tree->node.x == 0 && tl->scene_tree->node.y == 0);
			if (tl->anim_active) {
				snap[nsnap].old_x = tl->anim_pos_x;
				snap[nsnap].old_y = tl->anim_pos_y;
			} else {
				snap[nsnap].old_x = (double)tl->scene_tree->node.x;
				snap[nsnap].old_y = (double)tl->scene_tree->node.y;
			}
			if (tl->anim_active && tl->anim_resize &&
					tl->anim_pos_w > 1.0 && tl->anim_pos_h > 1.0) {
				snap[nsnap].old_w = tl->anim_pos_w;
				snap[nsnap].old_h = tl->anim_pos_h;
			} else {
				int gw = 0, gh = 0;
				get_toplevel_size(tl, &gw, &gh);
				snap[nsnap].old_w = (double)gw;
				snap[nsnap].old_h = (double)gh;
			}
			nsnap++;
		}
	}

	relayout_tiled(server, adjust_scroll);

	if (nsnap > 0) {
		bool started_any = false;
		int dscroll = server->scroll_x - old_scroll_x;
		for (int i = 0; i < nsnap; i++) {
			struct tiny_toplevel *t = snap[i].tl;
			if (!t->mapped || t->floating || t->fullscreen) {
				continue;
			}
			int to_x = t->scene_tree->node.x;
			int to_y = t->scene_tree->node.y;
			int to_w = (t->cfg_w > 0) ? t->cfg_w : (int)lround(snap[i].old_w);
			int to_h = (t->cfg_h > 0) ? t->cfg_h : (int)lround(snap[i].old_h);
			if (snap[i].unplaced) {
				if (dscroll == 0) {
					continue;
				}
				snap[i].old_x = (double)(to_x + dscroll);
				snap[i].old_y = (double)to_y;
				snap[i].old_w = (double)to_w;
				snap[i].old_h = (double)to_h;
			}
			bool moved = (fabs((double)to_x - snap[i].old_x) > 0.5 ||
				fabs((double)to_y - snap[i].old_y) > 0.5);
			bool resized = (!snap[i].unplaced && snap[i].old_w > 1.0 && snap[i].old_h > 1.0 &&
				(fabs((double)to_w - snap[i].old_w) > 0.5 ||
				 fabs((double)to_h - snap[i].old_h) > 0.5));
			if (moved || resized) {
				t->anim_active = true;
				t->anim_resize = resized;
				t->anim_t = 0.0;
				t->anim_dur = 0.38;
				t->anim_from_x = snap[i].old_x;
				t->anim_from_y = snap[i].old_y;
				t->anim_to_x = to_x;
				t->anim_to_y = to_y;
				t->anim_from_w = snap[i].old_w;
				t->anim_from_h = snap[i].old_h;
				t->anim_to_w = to_w;
				t->anim_to_h = to_h;
				t->anim_pos_x = snap[i].old_x;
				t->anim_pos_y = snap[i].old_y;
				t->anim_pos_w = snap[i].old_w;
				t->anim_pos_h = snap[i].old_h;
				t->anim_cur_w = (int)lround(snap[i].old_w);
				t->anim_cur_h = (int)lround(snap[i].old_h);
				wlr_scene_node_set_position(&t->scene_tree->node,
					(int)lround(snap[i].old_x), (int)lround(snap[i].old_y));
				started_any = true;
			}
		}
		if (started_any && !server->anim_running) {
			server->ov_last_ts = (struct timespec){0};
		}
	}
	schedule_all_outputs(server);
}

static void center_focused_column(struct tiny_server *server) {
	struct tiny_toplevel *f = server->focused_toplevel;
	if (!f || f->floating || f->fullscreen || !f->mapped) {
		return;
	}
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	if (out_box.width <= 0) {
		return;
	}
	struct {
		struct tiny_toplevel *tl;
		int old_x;
		int old_y;
	} snap[64];
	int nsnap = 0;
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW ||
				tl->override_redirect || tl->floating || tl->fullscreen ||
				tl->workspace != server->current_workspace) {
			continue;
		}
		if (nsnap < 64) {
			snap[nsnap].tl = tl;
			snap[nsnap].old_x = tl->scene_tree->node.x;
			snap[nsnap].old_y = tl->scene_tree->node.y;
			nsnap++;
		}
	}

	int avail_w = out_box.width - 2 * STRIP_GAP;
	int fw = compute_tiled_width(f, avail_w);
	server->scroll_x = f->x + fw / 2 - (out_box.x + out_box.width / 2);
	if (server->scroll_x < 0) {
		server->scroll_x = 0;
	}
	apply_strip_positions(server);

	bool started_any = false;
	for (int i = 0; i < nsnap; i++) {
		struct tiny_toplevel *t = snap[i].tl;
		int to_x = t->scene_tree->node.x;
		int to_y = t->scene_tree->node.y;
		if (to_x != snap[i].old_x || to_y != snap[i].old_y) {
			t->anim_active = true;
			t->anim_resize = false;
			t->anim_t = 0.0;
			t->anim_dur = 0.32;
			t->anim_from_x = snap[i].old_x;
			t->anim_from_y = snap[i].old_y;
			t->anim_to_x = to_x;
			t->anim_to_y = to_y;
			t->anim_pos_x = (double)snap[i].old_x;
			t->anim_pos_y = (double)snap[i].old_y;
			wlr_scene_node_set_position(&t->scene_tree->node, snap[i].old_x, snap[i].old_y);
			started_any = true;
		}
	}
	if (started_any && !server->anim_running) {
		server->ov_last_ts = (struct timespec){0};
	}
	schedule_all_outputs(server);
}

static struct tiny_toplevel *find_toplevel_by_surface(struct tiny_server *server,
		struct wlr_surface *surface) {
	if (!surface) {
		return NULL;
	}
	if (server->launcher_tl && view_surface(server->launcher_tl) == surface) {
		return server->launcher_tl;
	}
	if (server->menu_tl && view_surface(server->menu_tl) == surface) {
		return server->menu_tl;
	}
	if (server->draw_tl && view_surface(server->draw_tl) == surface) {
		return server->draw_tl;
	}
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (view_surface(tl) == surface) {
			return tl;
		}
	}
	return NULL;
}

static void focus_toplevel(struct tiny_toplevel *toplevel) {
	if (!toplevel || toplevel->role == TINY_ROLE_BAR || toplevel->override_redirect) {
		return;
	}
	struct tiny_server *server = toplevel->server;
	struct wlr_seat *seat = server->seat;
	struct wlr_surface *prev_surface = seat->keyboard_state.focused_surface;
	struct wlr_surface *target_surface = view_surface(toplevel);
	if (!target_surface) {
		return;
	}

	if (toplevel->role == TINY_ROLE_LAUNCHER || toplevel->role == TINY_ROLE_MENU ||
			toplevel->role == TINY_ROLE_HOTKEYS) {
		if (prev_surface && prev_surface != target_surface) {
			struct tiny_toplevel *prev_tl = find_toplevel_by_surface(server, prev_surface);
			if (prev_tl) {
				view_set_activated(prev_tl, false);
			}
		}
		wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
		view_set_activated(toplevel, true);
		struct wlr_keyboard *kb = wlr_seat_get_keyboard(seat);
		if (kb) {
			wlr_seat_keyboard_notify_enter(seat, target_surface,
				kb->keycodes, kb->num_keycodes, &kb->modifiers);
		}
		return;
	}

	if (prev_surface == target_surface && server->focused_toplevel == toplevel) {
		if (toplevel->floating || toplevel->fullscreen) {
			wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
		}
		return;
	}

	struct tiny_toplevel *prev_tl = NULL;
	if (prev_surface && prev_surface != target_surface) {
		prev_tl = find_toplevel_by_surface(server, prev_surface);
		if (prev_tl) {
			view_set_activated(prev_tl, false);
		}
	}

	if (prev_tl && prev_tl != toplevel && prev_tl->mapped &&
			prev_tl->role == TINY_ROLE_WINDOW && toplevel->role == TINY_ROLE_WINDOW &&
			!prev_tl->override_redirect && !toplevel->override_redirect &&
			!prev_tl->fullscreen && !toplevel->fullscreen &&
			prev_tl->workspace == server->current_workspace &&
			toplevel->workspace == server->current_workspace &&
			!server->overview_active && !server->ws_anim_active &&
			prev_tl->scene_tree && toplevel->scene_tree) {
		if (server->focus_glide_active && server->focus_glide_cur_w > 1.0 && server->focus_glide_cur_h > 1.0) {
			server->focus_glide_from_x = server->focus_glide_cur_x;
			server->focus_glide_from_y = server->focus_glide_cur_y;
			server->focus_glide_from_w = server->focus_glide_cur_w;
			server->focus_glide_from_h = server->focus_glide_cur_h;
		} else {
			int pw = 0, ph = 0;
			get_toplevel_size(prev_tl, &pw, &ph);
			if (pw <= 0) pw = prev_tl->last_w;
			if (ph <= 0) ph = prev_tl->last_h;
			server->focus_glide_from_x = prev_tl->anim_active ? prev_tl->anim_pos_x : (double)prev_tl->scene_tree->node.x;
			server->focus_glide_from_y = prev_tl->anim_active ? prev_tl->anim_pos_y : (double)prev_tl->scene_tree->node.y;
			server->focus_glide_from_w = (prev_tl->anim_active && prev_tl->anim_resize && prev_tl->anim_pos_w > 1.0)
				? prev_tl->anim_pos_w : (double)pw;
			server->focus_glide_from_h = (prev_tl->anim_active && prev_tl->anim_resize && prev_tl->anim_pos_h > 1.0)
				? prev_tl->anim_pos_h : (double)ph;
		}
		if (server->focus_glide_from_w > 1.0 && server->focus_glide_from_h > 1.0) {
			server->focus_glide_cur_x = server->focus_glide_from_x;
			server->focus_glide_cur_y = server->focus_glide_from_y;
			server->focus_glide_cur_w = server->focus_glide_from_w;
			server->focus_glide_cur_h = server->focus_glide_from_h;
			server->focus_glide_target = toplevel;
			server->focus_glide_t = 0.0;
			server->focus_glide_active = true;
			if (!server->anim_running) {
				server->ov_last_ts = (struct timespec){0};
			}
			prev_tl->focus_anim_t = 0.0;
			toplevel->focus_anim_t = 1.0;
		}
	} else {
		server->focus_glide_active = false;
		server->focus_glide_target = NULL;
	}

	bool can_anim = toplevel->scene_tree->node.enabled &&
		(toplevel->workspace == server->current_workspace) && !toplevel->floating;

	server->focused_toplevel = toplevel;
	if (toplevel->workspace >= 1 && toplevel->workspace <= MAX_WORKSPACES) {
		server->ws_last_focus[toplevel->workspace] = toplevel;
	}
	if (toplevel->role == TINY_ROLE_WINDOW && !toplevel->fullscreen) {
		if (toplevel->floating) {
			wlr_scene_node_raise_to_top(&server->float_tree->node);
		} else {
			wlr_scene_node_raise_to_top(&server->tiled_tree->node);
		}
		wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
		if (server->fullscreen_tree) wlr_scene_node_raise_to_top(&server->fullscreen_tree->node);
		if (server->panel_tree) wlr_scene_node_raise_to_top(&server->panel_tree->node);
		if (server->shot_tree) wlr_scene_node_raise_to_top(&server->shot_tree->node);
	}
	view_set_activated(toplevel, true);

	struct wlr_keyboard *kb = wlr_seat_get_keyboard(seat);
	if (kb) {
		wlr_seat_keyboard_notify_enter(seat, target_surface,
			kb->keycodes, kb->num_keycodes, &kb->modifiers);
	}

	if (can_anim) {
		relayout_tiled_anim(server, true, toplevel);
	} else {
		toplevel->focus_anim_t = 1.0;
		relayout_tiled(server, true);
		schedule_all_outputs(server);
	}
	ipc_send_window_list(server);
}

static void restore_window_focus(struct tiny_server *server) {
	if (server->focused_toplevel && server->focused_toplevel->mapped &&
			server->focused_toplevel->workspace == server->current_workspace) {
		focus_toplevel(server->focused_toplevel);
	} else {
		wlr_seat_keyboard_notify_clear_focus(server->seat);
	}
}

static struct tiny_toplevel *find_adjacent_toplevel(struct tiny_toplevel *cur, int dir) {
	if (!cur) {
		return NULL;
	}
	struct wl_list *head = &cur->server->toplevels;
	struct wl_list *node = (dir > 0) ? cur->link.next : cur->link.prev;
	while (node != head) {
		struct tiny_toplevel *cand = wl_container_of(node, cand, link);
		if (cand->mapped && !cand->override_redirect &&
				cand->role == TINY_ROLE_WINDOW &&
				cand->workspace == cur->server->current_workspace) {
			return cand;
		}
		node = (dir > 0) ? node->next : node->prev;
	}
	return NULL;
}

static void schedule_all_outputs(struct tiny_server *server);
static void set_overview_active(struct tiny_server *server, bool active);

static struct tiny_toplevel *find_first_on_workspace(struct tiny_server *server, int ws) {
	if (ws >= 1 && ws <= MAX_WORKSPACES && server->ws_last_focus[ws] &&
			server->ws_last_focus[ws]->mapped &&
			server->ws_last_focus[ws]->workspace == ws) {
		return server->ws_last_focus[ws];
	}
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (tl->mapped && !tl->override_redirect &&
				tl->role == TINY_ROLE_WINDOW && tl->workspace == ws) {
			return tl;
		}
	}
	return NULL;
}

static bool workspace_has_windows(struct tiny_server *server, int ws) {
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (tl->mapped && !tl->override_redirect &&
				tl->role == TINY_ROLE_WINDOW && tl->workspace == ws) {
			return true;
		}
	}
	return false;
}

static void ensure_trailing_workspace(struct tiny_server *server) {
	int last_occ = 0;
	for (int w = 1; w <= server->num_workspaces; w++) {
		if (workspace_has_windows(server, w)) {
			last_occ = w;
		}
	}
	int need = (last_occ > 0) ? (last_occ + 1) : 1;
	if (need > MAX_WORKSPACES) need = MAX_WORKSPACES;
	if (need > server->num_workspaces) {
		server->num_workspaces = need;
	}
}

static void prune_empty_workspaces(struct tiny_server *server, int *target_ws) {
	int old_n = server->num_workspaces;
	if (old_n < 1) old_n = 1;
	int last_occ = 0;
	for (int w = 1; w <= old_n; w++) {
		if (workspace_has_windows(server, w)) {
			last_occ = w;
		}
	}
	int trailing_keep = (last_occ > 0) ? (last_occ + 1) : 1;
	if (trailing_keep > MAX_WORKSPACES) trailing_keep = MAX_WORKSPACES;

	int map[MAX_WORKSPACES + 1];
	struct tiny_toplevel *new_focus[MAX_WORKSPACES + 1] = {0};
	int new_n = 0;
	for (int w = 1; w <= old_n; w++) {
		bool keep = (w == *target_ws) || workspace_has_windows(server, w) ||
			(w == trailing_keep);
		if (keep) {
			new_n++;
			map[w] = new_n;
			new_focus[new_n] = server->ws_last_focus[w];
		} else {
			map[w] = 0;
		}
	}
	if (new_n < 1) new_n = 1;

	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (tl->role != TINY_ROLE_WINDOW || tl->override_redirect) continue;
		if (tl->workspace >= 1 && tl->workspace <= old_n && map[tl->workspace] > 0) {
			tl->workspace = map[tl->workspace];
		}
	}
	for (int w = 1; w <= MAX_WORKSPACES; w++) {
		server->ws_last_focus[w] = (w <= new_n) ? new_focus[w] : NULL;
	}
	server->num_workspaces = new_n;
	if (*target_ws >= 1 && *target_ws <= old_n && map[*target_ws] > 0) {
		*target_ws = map[*target_ws];
	} else if (*target_ws > new_n) {
		*target_ws = new_n;
	}
}

static void switch_workspace(struct tiny_server *server, int ws) {
	if (ws < 1 || ws > server->num_workspaces || ws == server->current_workspace) {
		return;
	}
	int old_ws = server->current_workspace;
	prune_empty_workspaces(server, &ws);
	server->current_workspace = ws;
	server->scroll_x = 0;
	if (old_ws != ws) {
		server->ws_anim_active = true;
		server->ws_anim_from = old_ws;
		server->ws_anim_to = ws;
		server->ws_anim_t = 0.0;
	}

	struct tiny_toplevel *target = find_first_on_workspace(server, ws);
	if (target) {
		focus_toplevel(target);
	} else {
		if (server->focused_toplevel) {
			view_set_activated(server->focused_toplevel, false);
			server->focused_toplevel = NULL;
		}
		wlr_seat_keyboard_notify_clear_focus(server->seat);
		relayout_tiled(server, false);
		ipc_send_window_list(server);
	}
	schedule_all_outputs(server);
}

static void set_overview_active(struct tiny_server *server, bool active) {
	if (active == server->overview_active) return;
	if (active) {
		if (server->launcher_tl) ipc_send_str(server, "HIDE_LAUNCHER\n");
		if (server->menu_tl) ipc_send_str(server, "HIDE_MENU\n");
		server->overview_active = true;
		server->ov_wheel_accum = 0.0;
		server->overview_scroll_y = (double)(server->current_workspace - 1);
		server->overview_scroll_vel = 0.0;
		wlr_seat_pointer_clear_focus(server->seat);
	} else {
		server->overview_active = false;
		server->ov_wheel_accum = 0.0;
		server->overview_scroll_vel = 0.0;
		server->ov_drag_tl = NULL;
		server->ov_dragging = false;
		server->ov_drag_target_ws = 0;
		struct tiny_toplevel *tl;
		wl_list_for_each(tl, &server->toplevels, link) {
			tl->ov_anim_active = false;
		}
		if (server->cursor) {
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
		}
	}
	clock_gettime(CLOCK_MONOTONIC, &server->ov_last_ts);
	schedule_all_outputs(server);
}

static void overview_card_box(struct tiny_server *server, int out_x, int out_y,
		int out_w, int out_h, int ws, struct wlr_box *out, double *out_scale) {
	double t = server->overview_t;
	double ease = 1.0 - pow(1.0 - t, 3.0);
	double scale = 1.0 + (0.58 - 1.0) * ease;
	double cw = (double)out_w * scale;
	double ch = (double)out_h * scale;
	double top_inset = (double)get_top_inset(server);
	double center_y = (double)out_y + (double)out_h * 0.5 + (top_inset * 0.42) * ease;
	double gap = 24.0 * ease;
	double dy = ((double)(ws - 1) - server->overview_scroll_y) * (ch + gap);
	out->x = out_x + (int)lround(((double)out_w - cw) * 0.5);
	out->y = (int)lround(center_y - ch * 0.5 + dy);
	out->width = (int)lround(cw);
	out->height = (int)lround(ch);
	if (out_scale) *out_scale = scale;
}

static void layout_noncurrent_workspace(struct tiny_server *server, int ws) {
	if (ws < 1 || ws > server->num_workspaces || ws == server->current_workspace) {
		return;
	}
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	if (out_box.width <= 0 || out_box.height <= 0) {
		return;
	}
	int top_inset = get_top_inset(server);
	int avail_w = out_box.width - 2 * STRIP_GAP;
	int avail_h = out_box.height - top_inset - 2 * STRIP_GAP;
	if (avail_w < 200) avail_w = out_box.width;
	if (avail_h < 200) avail_h = out_box.height - top_inset;

	int cursor_x = out_box.x + STRIP_GAP;
	int top_y = out_box.y + top_inset + STRIP_GAP;
	struct tiny_toplevel *arr[64];
	int n = 0;
	struct tiny_toplevel *tl;
	wl_list_for_each(tl, &server->toplevels, link) {
		if (!is_tiled_in_ws(tl, ws)) continue;
		ensure_col_id(tl);
		if (n < 64) arr[n++] = tl;
	}
	int idx = 0;
	while (idx < n) {
		uint64_t cid = arr[idx]->col_id;
		int end = idx + 1;
		while (end < n && arr[end]->col_id == cid) end++;
		int cnt = end - idx;
		int col_w = compute_tiled_width(arr[idx], avail_w);
		int usable_h = avail_h - (cnt - 1) * STRIP_GAP;
		if (usable_h < cnt * 80) usable_h = cnt * 80;
		int base_h = usable_h / cnt;
		int rem_h = usable_h - base_h * cnt;
		int cur_y = top_y;
		for (int k = idx; k < end; k++) {
			int h = base_h + ((k == end - 1) ? rem_h : 0);
			arr[k]->x = cursor_x;
			arr[k]->y = cur_y;
			arr[k]->tile_w = col_w;
			arr[k]->tile_h = h;
			wlr_scene_node_set_position(&arr[k]->scene_tree->node, cursor_x, cur_y);
			view_set_geometry(arr[k], cursor_x, cur_y, col_w, h);
			cur_y += h + STRIP_GAP;
		}
		cursor_x += col_w + STRIP_GAP;
		idx = end;
	}
}

static void move_toplevel_to_workspace(struct tiny_toplevel *tl, int ws) {
	if (!tl || tl->role != TINY_ROLE_WINDOW || tl->override_redirect ||
			ws < 1 || ws > tl->server->num_workspaces || tl->workspace == ws) {
		return;
	}
	struct tiny_server *server = tl->server;
	int old_ws = tl->workspace;
	tl->workspace = ws;
	tl->col_id = ++server->next_col_id;
	server->ws_last_focus[ws] = tl;
	if (server->ws_last_focus[old_ws] == tl) {
		server->ws_last_focus[old_ws] = NULL;
	}
	ensure_trailing_workspace(server);

	if (ws != server->current_workspace) {
		wlr_scene_node_set_enabled(&tl->scene_tree->node, false);
		if (!tl->floating && !tl->fullscreen) {
			layout_noncurrent_workspace(server, ws);
		}
		if (server->focused_toplevel == tl) {
			struct tiny_toplevel *next = find_adjacent_toplevel(tl, 1);
			if (!next) {
				next = find_adjacent_toplevel(tl, -1);
			}
			server->focused_toplevel = NULL;
			if (next) {
				focus_toplevel(next);
				return;
			}
			wlr_seat_keyboard_notify_clear_focus(server->seat);
		}
	}
	if (old_ws != server->current_workspace) {
		layout_noncurrent_workspace(server, old_ws);
	}
	relayout_tiled(server, true);
	ipc_send_window_list(server);
}

static bool move_toplevel_in_strip(struct tiny_toplevel *tl, int dir) {
	if (!tl || tl->floating || tl->fullscreen || tl->override_redirect) {
		return false;
	}
	struct wl_list *head = &tl->server->toplevels;
	struct wl_list *neighbor = (dir > 0) ? tl->link.next : tl->link.prev;
	if (neighbor == head) {
		return false;
	}
	wl_list_remove(&tl->link);
	if (dir > 0) {
		wl_list_insert(neighbor, &tl->link);
	} else {
		wl_list_insert(neighbor->prev, &tl->link);
	}
	relayout_tiled_anim(tl->server, true, NULL);
	ipc_send_window_list(tl->server);
	return true;
}

static bool reorder_in_column(struct tiny_toplevel *tl, int dy) {
	if (!tl || !is_tiled_in_ws(tl, tl->server->current_workspace)) return false;
	uint64_t cid = ensure_col_id(tl);
	struct tiny_toplevel *arr[64];
	int n = 0, pos = -1;
	struct tiny_toplevel *it;
	wl_list_for_each(it, &tl->server->toplevels, link) {
		if (is_tiled_in_ws(it, tl->workspace) && it->col_id == cid) {
			if (it == tl) pos = n;
			if (n < 64) arr[n++] = it;
		}
	}
	int dst = pos + dy;
	if (pos < 0 || dst < 0 || dst >= n) return false;
	struct tiny_toplevel *other = arr[dst];
	wl_list_remove(&tl->link);
	if (dy > 0) {
		wl_list_insert(&other->link, &tl->link);
	} else {
		wl_list_insert(other->link.prev, &tl->link);
	}
	relayout_tiled_anim(tl->server, true, tl);
	ipc_send_window_list(tl->server);
	return true;
}

/* Niri-style Win+[ / Win+]: consume into adjacent column or expel out of stacked column */
static bool consume_or_expel_window(struct tiny_toplevel *tl, int dir) {
	if (!tl || !is_tiled_in_ws(tl, tl->server->current_workspace)) return false;
	struct tiny_server *server = tl->server;
	uint64_t cid = ensure_col_id(tl);

	struct tiny_toplevel *arr[64];
	int n = 0;
	struct tiny_toplevel *it;
	wl_list_for_each(it, &server->toplevels, link) {
		if (is_tiled_in_ws(it, server->current_workspace)) {
			ensure_col_id(it);
			if (n < 64) arr[n++] = it;
		}
	}
	if (n <= 1) return false;

	int col_start = -1, col_end = -1;
	for (int i = 0; i < n; i++) {
		if (arr[i]->col_id == cid) {
			if (col_start < 0) col_start = i;
			col_end = i;
		}
	}
	if (col_start < 0) return false;
	int col_cnt = col_end - col_start + 1;

	if (col_cnt > 1) {
		tl->col_id = ++server->next_col_id;
		tl->maximized = false;
		tl->snap_side = 0;
		struct tiny_toplevel *anchor = (dir < 0) ? arr[col_start] : arr[col_end];
		if (anchor == tl) {
			anchor = (dir < 0) ? arr[col_start + 1] : arr[col_end - 1];
		}
		wl_list_remove(&tl->link);
		if (dir < 0) {
			wl_list_insert(anchor->link.prev, &tl->link);
		} else {
			wl_list_insert(&anchor->link, &tl->link);
		}
		relayout_tiled_anim(server, true, tl);
		ipc_send_window_list(server);
		return true;
	}

	int adj_idx = (dir < 0) ? (col_start - 1) : (col_end + 1);
	if (adj_idx < 0 || adj_idx >= n) return false;
	uint64_t dst_cid = arr[adj_idx]->col_id;
	int dst_first = adj_idx, dst_last = adj_idx;
	while (dst_first > 0 && arr[dst_first - 1]->col_id == dst_cid) dst_first--;
	while (dst_last + 1 < n && arr[dst_last + 1]->col_id == dst_cid) dst_last++;

	tl->col_id = dst_cid;
	tl->width_ratio = arr[dst_first]->width_ratio;
	tl->maximized = false;
	tl->snap_side = 0;
	wl_list_remove(&tl->link);
	wl_list_insert(&arr[dst_last]->link, &tl->link);
	relayout_tiled_anim(server, true, tl);
	ipc_send_window_list(server);
	return true;
}

static struct tiny_toplevel *find_directional_toplevel(struct tiny_toplevel *cur, int dx, int dy) {
	if (!cur || !is_tiled_in_ws(cur, cur->server->current_workspace)) {
		return find_adjacent_toplevel(cur, (dx != 0) ? dx : dy);
	}
	struct tiny_server *server = cur->server;
	struct tiny_toplevel *arr[64];
	int n = 0, cur_idx = -1;
	struct tiny_toplevel *it;
	wl_list_for_each(it, &server->toplevels, link) {
		if (is_tiled_in_ws(it, server->current_workspace)) {
			ensure_col_id(it);
			if (it == cur) cur_idx = n;
			if (n < 64) arr[n++] = it;
		}
	}
	if (cur_idx < 0 || n <= 1) return NULL;
	uint64_t cid = cur->col_id;

	if (dy != 0) {
		int target = cur_idx + dy;
		if (target >= 0 && target < n && arr[target]->col_id == cid) {
			return arr[target];
		}
		return find_adjacent_toplevel(cur, dy);
	}

	int col_start = cur_idx, col_end = cur_idx;
	while (col_start > 0 && arr[col_start - 1]->col_id == cid) col_start--;
	while (col_end + 1 < n && arr[col_end + 1]->col_id == cid) col_end++;

	int adj = (dx < 0) ? (col_start - 1) : (col_end + 1);
	if (adj < 0 || adj >= n) return NULL;
	uint64_t dst_cid = arr[adj]->col_id;
	int cur_mid_y = cur->y + ((cur->tile_h > 0) ? cur->tile_h / 2 : 0);
	struct tiny_toplevel *best = arr[adj];
	int best_dist = 1 << 30;
	for (int i = 0; i < n; i++) {
		if (arr[i]->col_id != dst_cid) continue;
		int mid_y = arr[i]->y + ((arr[i]->tile_h > 0) ? arr[i]->tile_h / 2 : 0);
		int d = abs(mid_y - cur_mid_y);
		if (d < best_dist) {
			best_dist = d;
			best = arr[i];
		}
	}
	return best;
}

static void toggle_floating(struct tiny_toplevel *tl) {
	if (!tl || tl->fullscreen || tl->role != TINY_ROLE_WINDOW || tl->override_redirect) {
		return;
	}
	struct tiny_server *server = tl->server;
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	int top_inset = get_top_inset(server);

	tl->floating = !tl->floating;
	tl->workspace = server->current_workspace;
	wlr_scene_node_set_enabled(&tl->scene_tree->node, true);

	if (tl->floating) {
		int old_x = tl->scene_tree ? tl->scene_tree->node.x : 0;
		int old_y = tl->scene_tree ? tl->scene_tree->node.y : 0;
		wlr_scene_node_reparent(&tl->scene_tree->node, server->float_tree);
		wlr_scene_node_raise_to_top(&tl->scene_tree->node);
		int cur_w = 0, cur_h = 0;
		get_toplevel_size(tl, &cur_w, &cur_h);
		int max_fw = (out_box.width > 0) ? (int)(out_box.width * 0.65) : 720;
		int max_fh = (out_box.height > 0) ? (int)((out_box.height - top_inset) * 0.72) : 520;
		int w = (tl->saved_w > 0) ? tl->saved_w : ((cur_w > 0 && cur_w < max_fw) ? cur_w : max_fw);
		int h = (tl->saved_h > 0) ? tl->saved_h : ((cur_h > 0 && cur_h < max_fh) ? cur_h : max_fh);
		tl->float_x = out_box.x + (out_box.width - w) / 2;
		tl->float_y = out_box.y + top_inset + (out_box.height - top_inset - h) / 2;
		view_set_geometry(tl, tl->float_x, tl->float_y, w, h);
		if (cur_w > 0 && cur_h > 0) {
			tl->anim_active = true;
			tl->anim_resize = true;
			tl->anim_from_x = old_x;
			tl->anim_from_y = old_y;
			tl->anim_from_w = cur_w;
			tl->anim_from_h = cur_h;
			tl->anim_to_x = tl->float_x;
			tl->anim_to_y = tl->float_y;
			tl->anim_to_w = w;
			tl->anim_to_h = h;
			tl->anim_cur_w = cur_w;
			tl->anim_cur_h = cur_h;
			tl->anim_pos_x = (double)old_x;
			tl->anim_pos_y = (double)old_y;
			tl->anim_pos_w = (double)cur_w;
			tl->anim_pos_h = (double)cur_h;
			tl->anim_t = 0.0;
			tl->anim_dur = 0.34;
			wlr_scene_node_set_position(&tl->scene_tree->node, old_x, old_y);
		} else {
			wlr_scene_node_set_position(&tl->scene_tree->node, tl->float_x, tl->float_y);
		}
	} else {
		wlr_scene_node_reparent(&tl->scene_tree->node, server->tiled_tree);
	}
	relayout_tiled_anim(server, true, tl->floating ? NULL : tl);
	schedule_all_outputs(server);
}

static void toggle_fullscreen(struct tiny_toplevel *tl) {
	if (!tl || tl->role != TINY_ROLE_WINDOW || tl->override_redirect) {
		return;
	}
	struct tiny_server *server = tl->server;
	tl->fullscreen = !tl->fullscreen;
	view_set_fullscreen(tl, tl->fullscreen);

	if (tl->fullscreen) {
		wlr_scene_node_reparent(&tl->scene_tree->node, server->fullscreen_tree);
		wlr_scene_node_raise_to_top(&tl->scene_tree->node);
	} else {
		wlr_scene_node_reparent(&tl->scene_tree->node,
			tl->floating ? server->float_tree : server->tiled_tree);
		tl->workspace = server->current_workspace;
	wlr_scene_node_set_enabled(&tl->scene_tree->node, true);

	if (tl->floating) {
			wlr_scene_node_set_position(&tl->scene_tree->node, tl->float_x, tl->float_y);
			if (tl->saved_w > 0 && tl->saved_h > 0) {
				view_set_geometry(tl, tl->float_x, tl->float_y, tl->saved_w, tl->saved_h);
			}
		}
	}
	relayout_tiled(server, true);
}

static bool handle_niri_keybinding(struct tiny_server *server, xkb_keysym_t sym, uint32_t mods) {
	bool shift = (mods & WLR_MODIFIER_SHIFT) != 0;
	struct tiny_toplevel *focused = server->focused_toplevel;

	if (sym == XKB_KEY_t && !shift) {
		spawn_terminal();
		return true;
	}
	if (sym == XKB_KEY_d && !shift) {
		if (ipc_has_clients(server)) {
			ipc_send_str(server, "TOGGLE_LAUNCHER\n");
		} else {
			spawn_cmd("fuzzel");
		}
		return true;
	}
	if (sym == XKB_KEY_q && !shift) {
		if (focused && focused->role == TINY_ROLE_WINDOW) {
			view_send_close(focused);
		}
		return true;
	}
	if (sym == XKB_KEY_e && shift) {
		wl_display_terminate(server->wl_display);
		return true;
	}

	if (!shift && (sym == XKB_KEY_h || sym == XKB_KEY_Left)) {
		struct tiny_toplevel *prev = find_directional_toplevel(focused, -1, 0);
		if (prev) focus_toplevel(prev);
		return true;
	}
	if (!shift && (sym == XKB_KEY_l || sym == XKB_KEY_Right)) {
		struct tiny_toplevel *next = find_directional_toplevel(focused, 1, 0);
		if (next) focus_toplevel(next);
		return true;
	}
	if (!shift && (sym == XKB_KEY_k || sym == XKB_KEY_Up)) {
		struct tiny_toplevel *up = find_directional_toplevel(focused, 0, -1);
		if (up) focus_toplevel(up);
		return true;
	}
	if (!shift && (sym == XKB_KEY_j || sym == XKB_KEY_Down)) {
		struct tiny_toplevel *down = find_directional_toplevel(focused, 0, 1);
		if (down) focus_toplevel(down);
		return true;
	}

	if (!shift && sym == XKB_KEY_bracketleft) {
		consume_or_expel_window(focused, -1);
		return true;
	}
	if (!shift && sym == XKB_KEY_bracketright) {
		consume_or_expel_window(focused, 1);
		return true;
	}

	if (shift && (sym == XKB_KEY_h || sym == XKB_KEY_Left)) {
		move_toplevel_in_strip(focused, -1);
		return true;
	}
	if (shift && (sym == XKB_KEY_l || sym == XKB_KEY_Right)) {
		move_toplevel_in_strip(focused, 1);
		return true;
	}
	if (shift && (sym == XKB_KEY_k || sym == XKB_KEY_Up)) {
		reorder_in_column(focused, -1);
		return true;
	}
	if (shift && (sym == XKB_KEY_j || sym == XKB_KEY_Down)) {
		reorder_in_column(focused, 1);
		return true;
	}

	if (sym == XKB_KEY_r && !shift) {
		if (focused && focused->role == TINY_ROLE_WINDOW && !focused->override_redirect) {
			focused->floating = false;
			focused->maximized = false;
			if (focused->fullscreen) {
				focused->fullscreen = false;
				view_set_fullscreen(focused, false);
			}
			view_set_maximized(focused, false);
			wlr_scene_node_reparent(&focused->scene_tree->node, server->tiled_tree);
			focused->snap_side = 0;
			focused->col_id = ++server->next_col_id;
			focused->width_ratio = 0.5;
			relayout_tiled_anim(server, true, focused);
		}
		return true;
	}
	if (sym == XKB_KEY_r && shift) {
		if (focused && !focused->floating && !focused->fullscreen) {
			view_set_maximized(focused, false);
			size_t next_idx = 0;
			for (size_t i = 0; i < NUM_WIDTH_PRESETS; i++) {
				if (focused->width_ratio < WIDTH_PRESETS[i] - 0.02) {
					next_idx = i;
					break;
				}
			}
			sync_column_width_ratio(focused, WIDTH_PRESETS[next_idx], false);
			relayout_tiled_anim(server, true, focused);
		}
		return true;
	}

	if (sym == XKB_KEY_minus || sym == XKB_KEY_KP_Subtract) {
		if (focused && !focused->floating && !focused->fullscreen) {
			double nr = focused->width_ratio - 0.08;
			if (nr < 0.2) nr = 0.2;
			sync_column_width_ratio(focused, nr, false);
			relayout_tiled_anim(server, true, focused);
		}
		return true;
	}
	if (sym == XKB_KEY_equal || sym == XKB_KEY_plus || sym == XKB_KEY_KP_Add) {
		if (focused && !focused->floating && !focused->fullscreen) {
			double nr = focused->width_ratio + 0.08;
			if (nr > 1.0) nr = 1.0;
			sync_column_width_ratio(focused, nr, false);
			relayout_tiled_anim(server, true, focused);
		}
		return true;
	}

	if (sym == XKB_KEY_f && !shift) {
		if (focused && !focused->floating && !focused->fullscreen) {
			focused->maximized = !focused->maximized;
			view_set_maximized(focused, focused->maximized);
			relayout_tiled_anim(server, true, focused);
		}
		return true;
	}
	if (sym == XKB_KEY_f && shift) {
		toggle_fullscreen(focused);
		return true;
	}

	if (sym == XKB_KEY_v && !shift) {
		toggle_floating(focused);
		return true;
	}

	if (sym == XKB_KEY_c && !shift) {
		center_focused_column(server);
		return true;
	}

	if (sym == XKB_KEY_l && !shift) {
		server->lock_active = true;
		server->lock_unlocking = false;
		server->lock_dragging = false;
		server->lock_y = 0.0;
		lock_cava_start(server);
		wlr_seat_keyboard_notify_clear_focus(server->seat);
		wlr_seat_pointer_clear_focus(server->seat);
		schedule_all_outputs(server);
		return true;
	}
	if ((sym == XKB_KEY_o || sym == XKB_KEY_Tab) && !shift) {
		set_overview_active(server, !server->overview_active);
		return true;
	}
	if (sym == XKB_KEY_question || (sym == XKB_KEY_slash && shift)) {
		ipc_send_str(server, "TOGGLE_HOTKEYS\n");
		return true;
	}

	if (sym >= XKB_KEY_1 && sym <= XKB_KEY_9) {
		int ws = (int)(sym - XKB_KEY_1 + 1);
		if (ws <= server->num_workspaces) {
			if (shift) {
				move_toplevel_to_workspace(focused, ws);
			} else {
				switch_workspace(server, ws);
			}
		}
		return true;
	}

	return false;
}

static void keyboard_suppress_add(struct tiny_keyboard *kb, uint32_t keycode) {
	for (size_t i = 0; i < kb->num_suppressed; i++) {
		if (kb->suppressed_keys[i] == keycode) {
			return;
		}
	}
	if (kb->num_suppressed < MAX_SUPPRESSED_KEYS) {
		kb->suppressed_keys[kb->num_suppressed++] = keycode;
	}
}

static bool keyboard_suppress_take(struct tiny_keyboard *kb, uint32_t keycode) {
	for (size_t i = 0; i < kb->num_suppressed; i++) {
		if (kb->suppressed_keys[i] == keycode) {
			kb->suppressed_keys[i] = kb->suppressed_keys[--kb->num_suppressed];
			return true;
		}
	}
	return false;
}

static void keyboard_handle_modifiers(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_keyboard *kb = wl_container_of(listener, kb, modifiers);
	if (kb->server->input_method && kb->server->input_method->keyboard_grab &&
			!wlr_input_device_get_virtual_keyboard(&kb->wlr_keyboard->base)) {
		wlr_input_method_keyboard_grab_v2_set_keyboard(
			kb->server->input_method->keyboard_grab, kb->wlr_keyboard);
		wlr_input_method_keyboard_grab_v2_send_modifiers(
			kb->server->input_method->keyboard_grab, &kb->wlr_keyboard->modifiers);
		return;
	}
	wlr_seat_set_keyboard(kb->server->seat, kb->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(kb->server->seat, &kb->wlr_keyboard->modifiers);
}

static cairo_surface_t *buf_to_cairo_surface(struct tiny_server *server, struct wlr_buffer *buf);
static void save_cairo_surface_png(struct tiny_server *server, cairo_surface_t *surf, const struct wlr_box *crop);
static void process_cursor_motion(struct tiny_server *server, uint32_t time_msec);

static void free_shot_frozen(struct tiny_server *server) {
	if (server->shot_frozen_ptr) {
		cairo_surface_destroy(server->shot_frozen_ptr);
		server->shot_frozen_ptr = NULL;
	}
	if (server->shot_frozen_noptr) {
		cairo_surface_destroy(server->shot_frozen_noptr);
		server->shot_frozen_noptr = NULL;
	}
	if (server->shot_frozen_ptr_tex) {
		wlr_texture_destroy(server->shot_frozen_ptr_tex);
		server->shot_frozen_ptr_tex = NULL;
	}
	if (server->shot_frozen_noptr_tex) {
		wlr_texture_destroy(server->shot_frozen_noptr_tex);
		server->shot_frozen_noptr_tex = NULL;
	}
	if (server->shot_bg_buf) {
		wlr_scene_node_set_enabled(&server->shot_bg_buf->node, false);
	}
}

static void update_shot_bg_buffer(struct tiny_server *server) {
	(void)server;
}

static void ensure_shot_hint(struct tiny_server *server) {
	if (!server->shot_tree || (server->shot_hint_buf && server->shot_hint_tex)) {
		return;
	}
	const int w = 460, h = 36;
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(s);
	ov_cairo_rounded_rect(cr, 0.5, 0.5, (double)w - 1.0, (double)h - 1.0, 18.0);
	cairo_set_source_rgba(cr, 0.10, 0.11, 0.13, 0.90);
	cairo_fill_preserve(cr);
	cairo_set_line_width(cr, 1.0);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.16);
	cairo_stroke(cr);

	cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
	cairo_set_font_size(cr, 12.5);
	const char *txt = "Drag select  \xC2\xB7  Space Save  \xC2\xB7  P Pointer  \xC2\xB7  Esc Cancel";
	cairo_text_extents_t ext;
	cairo_text_extents(cr, txt, &ext);
	cairo_set_source_rgba(cr, 0.95, 0.96, 0.98, 0.98);
	cairo_move_to(cr, ((double)w - ext.width) * 0.5 - ext.x_bearing,
		((double)h - ext.height) * 0.5 - ext.y_bearing);
	cairo_show_text(cr, txt);
	cairo_surface_flush(s);
	cairo_destroy(cr);

	if (server->renderer && !server->shot_hint_tex) {
		server->shot_hint_tex = wlr_texture_from_pixels(server->renderer, DRM_FORMAT_ARGB8888,
			(uint32_t)cairo_image_surface_get_stride(s), (uint32_t)w, (uint32_t)h,
			cairo_image_surface_get_data(s));
	}
	if (!server->shot_hint_buf) {
		struct wlr_buffer *wb = pix_buf_from_cairo(s);
		if (wb) {
			server->shot_hint_buf = wlr_scene_buffer_create(server->shot_tree, wb);
			server->shot_hint_buf->point_accepts_input = scene_buffer_no_input;
			wlr_buffer_drop(wb);
		}
	}
	cairo_surface_destroy(s);
}

static void get_shot_sel_box(struct tiny_server *server, const struct wlr_box *ob,
		struct wlr_box *out) {
	int x0 = (int)lround(fmin(server->shot_x0, server->shot_x1));
	int y0 = (int)lround(fmin(server->shot_y0, server->shot_y1));
	int x1 = (int)lround(fmax(server->shot_x0, server->shot_x1));
	int y1 = (int)lround(fmax(server->shot_y0, server->shot_y1));
	if (x0 < ob->x) x0 = ob->x;
	if (y0 < ob->y) y0 = ob->y;
	if (x1 > ob->x + ob->width) x1 = ob->x + ob->width;
	if (y1 > ob->y + ob->height) y1 = ob->y + ob->height;
	out->x = x0;
	out->y = y0;
	out->width = (x1 > x0) ? (x1 - x0) : 0;
	out->height = (y1 > y0) ? (y1 - y0) : 0;
}

static void update_screenshot_overlay(struct tiny_server *server) {
	if (!server->shot_tree) return;
	if (!server->screenshot_active || server->shot_freeze_pending) {
		wlr_scene_node_set_enabled(&server->shot_tree->node, false);
		return;
	}
	struct wlr_box ob = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &ob);
	if (ob.width <= 0 || ob.height <= 0) return;

	ensure_shot_hint(server);
	wlr_scene_node_set_enabled(&server->shot_tree->node, true);
	wlr_scene_node_raise_to_top(&server->shot_tree->node);
	if (server->shot_bg_buf && server->shot_bg_buf->node.enabled) {
		wlr_scene_node_lower_to_bottom(&server->shot_bg_buf->node);
	}

	if (!server->shot_has_sel) {
		wlr_scene_rect_set_size(server->shot_scrim[0], ob.width, ob.height);
		wlr_scene_node_set_position(&server->shot_scrim[0]->node, ob.x, ob.y);
		wlr_scene_node_set_enabled(&server->shot_scrim[0]->node, true);
		for (int i = 1; i < 4; i++) {
			wlr_scene_node_set_enabled(&server->shot_scrim[i]->node, false);
		}
		for (int i = 0; i < 4; i++) {
			wlr_scene_node_set_enabled(&server->shot_border[i]->node, false);
		}
	} else {
		struct wlr_box sb = {0};
		get_shot_sel_box(server, &ob, &sb);
		int bw = 2;
		/* Top, bottom, left, right dim scrims around bright selection */
		wlr_scene_rect_set_size(server->shot_scrim[0], ob.width, sb.y - ob.y);
		wlr_scene_node_set_position(&server->shot_scrim[0]->node, ob.x, ob.y);
		wlr_scene_node_set_enabled(&server->shot_scrim[0]->node, sb.y > ob.y);

		int bot_h = (ob.y + ob.height) - (sb.y + sb.height);
		wlr_scene_rect_set_size(server->shot_scrim[1], ob.width, bot_h > 0 ? bot_h : 0);
		wlr_scene_node_set_position(&server->shot_scrim[1]->node, ob.x, sb.y + sb.height);
		wlr_scene_node_set_enabled(&server->shot_scrim[1]->node, bot_h > 0);

		wlr_scene_rect_set_size(server->shot_scrim[2], sb.x - ob.x, sb.height);
		wlr_scene_node_set_position(&server->shot_scrim[2]->node, ob.x, sb.y);
		wlr_scene_node_set_enabled(&server->shot_scrim[2]->node, sb.x > ob.x);

		int right_w = (ob.x + ob.width) - (sb.x + sb.width);
		wlr_scene_rect_set_size(server->shot_scrim[3], right_w > 0 ? right_w : 0, sb.height);
		wlr_scene_node_set_position(&server->shot_scrim[3]->node, sb.x + sb.width, sb.y);
		wlr_scene_node_set_enabled(&server->shot_scrim[3]->node, right_w > 0);

		/* Crisp 2px white frame around cutout */
		wlr_scene_rect_set_size(server->shot_border[0], sb.width + 2 * bw, bw);
		wlr_scene_node_set_position(&server->shot_border[0]->node, sb.x - bw, sb.y - bw);
		wlr_scene_rect_set_size(server->shot_border[1], sb.width + 2 * bw, bw);
		wlr_scene_node_set_position(&server->shot_border[1]->node, sb.x - bw, sb.y + sb.height);
		wlr_scene_rect_set_size(server->shot_border[2], bw, sb.height);
		wlr_scene_node_set_position(&server->shot_border[2]->node, sb.x - bw, sb.y);
		wlr_scene_rect_set_size(server->shot_border[3], bw, sb.height);
		wlr_scene_node_set_position(&server->shot_border[3]->node, sb.x + sb.width, sb.y);
		for (int i = 0; i < 4; i++) {
			wlr_scene_node_set_enabled(&server->shot_border[i]->node, true);
		}
	}

	if (server->shot_hint_buf) {
		wlr_scene_node_set_position(&server->shot_hint_buf->node,
			ob.x + (ob.width - 460) / 2, ob.y + ob.height - 56);
		wlr_scene_node_raise_to_top(&server->shot_hint_buf->node);
	}
	schedule_all_outputs(server);
}

static void begin_screenshot_mode(struct tiny_server *server) {
	server->screenshot_active = true;
	server->shot_freeze_pending = 1;
	server->shot_show_pointer = true;
	server->screenshot_dragging = false;
	server->shot_has_sel = false;
	update_screenshot_overlay(server);
	schedule_all_outputs(server);
}

static void reset_cursor_mode(struct tiny_server *server);

static void clear_drag_after_screenshot(struct tiny_server *server) {
	bool had_drag = false;
	if (server->cursor_mode != TINY_CURSOR_PASSTHROUGH) {
		reset_cursor_mode(server);
		had_drag = true;
	}
	if (server->ov_drag_tl || server->ov_dragging) {
		server->ov_drag_tl = NULL;
		server->ov_dragging = false;
		server->ov_drag_target_ws = 0;
		if (server->cursor && server->cursor_mgr) {
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
		}
	}
	if (had_drag) {
		relayout_tiled(server, true);
	}
}

static void cancel_screenshot_mode(struct tiny_server *server) {
	server->screenshot_active = false;
	server->shot_freeze_pending = 0;
	server->screenshot_dragging = false;
	server->shot_has_sel = false;
	free_shot_frozen(server);
	update_screenshot_overlay(server);
	clear_drag_after_screenshot(server);
	restore_window_focus(server);
	process_cursor_motion(server, 0);
	schedule_all_outputs(server);
}

static void commit_screenshot(struct tiny_server *server) {
	struct wlr_box ob = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &ob);
	struct wlr_box crop = {0};
	if (server->shot_has_sel && ob.width > 0 && ob.height > 0) {
		struct wlr_box sb = {0};
		get_shot_sel_box(server, &ob, &sb);
		crop.x = sb.x - ob.x;
		crop.y = sb.y - ob.y;
		crop.width = sb.width;
		crop.height = sb.height;
	}
	cairo_surface_t *frozen = server->shot_show_pointer
		? (server->shot_frozen_ptr ? server->shot_frozen_ptr : server->shot_frozen_noptr)
		: (server->shot_frozen_noptr ? server->shot_frozen_noptr : server->shot_frozen_ptr);

	server->screenshot_active = false;
	server->shot_freeze_pending = 0;
	server->screenshot_dragging = false;
	server->shot_has_sel = false;

	if (frozen) {
		save_cairo_surface_png(server, frozen, &crop);
		server->pending_screenshot = false;
	} else {
		server->pending_shot_crop = crop;
		server->pending_screenshot = true;
	}
	free_shot_frozen(server);
	update_screenshot_overlay(server);
	clear_drag_after_screenshot(server);
	restore_window_focus(server);
	process_cursor_motion(server, 0);
	schedule_all_outputs(server);
}

static void keyboard_handle_key(struct wl_listener *listener, void *data) {
	struct tiny_keyboard *kb = wl_container_of(listener, kb, key);
	struct tiny_server *server = kb->server;
	struct wlr_keyboard_key_event *event = data;

	if (event->state == WL_KEYBOARD_KEY_STATE_RELEASED) {
    if (keyboard_suppress_take(kb, event->keycode)) {
        return;
    }
}

	uint32_t keycode = event->keycode + 8;
	uint32_t mods = wlr_keyboard_get_modifiers(kb->wlr_keyboard);
	xkb_layout_index_t layout = xkb_state_key_get_layout(kb->wlr_keyboard->xkb_state, keycode);

	const xkb_keysym_t *state_syms = NULL;
	int nstate_syms = xkb_state_key_get_syms(
		kb->wlr_keyboard->xkb_state, keycode, &state_syms);
	for (int i = 0; i < nstate_syms; i++) {
		if (state_syms[i] >= XKB_KEY_XF86Switch_VT_1 &&
				state_syms[i] <= XKB_KEY_XF86Switch_VT_12) {
			if (server->session) {
				unsigned vt = (unsigned)(state_syms[i] - XKB_KEY_XF86Switch_VT_1 + 1);
				wlr_session_change_vt(server->session, vt);
			}
			keyboard_suppress_add(kb, event->keycode);
			return;
		}
	}

	const xkb_keysym_t *syms = NULL;
	int nsyms = xkb_keymap_key_get_syms_by_level(
		kb->wlr_keyboard->keymap, keycode, layout, 0, &syms);

	for (int i = 0; i < nsyms; i++) {
		if (syms[i] == XKB_KEY_Print || syms[i] == XKB_KEY_Sys_Req) {
			if (server->screenshot_active && !server->shot_freeze_pending) {
				commit_screenshot(server);
			} else {
				begin_screenshot_mode(server);
			}
			keyboard_suppress_add(kb, event->keycode);
			return;
		}
	}

	if (server->screenshot_active && !server->shot_freeze_pending) {
		for (int i = 0; i < nsyms; i++) {
			if (syms[i] == XKB_KEY_Escape) {
				cancel_screenshot_mode(server);
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
			if (syms[i] == XKB_KEY_p || syms[i] == XKB_KEY_P) {
				server->shot_show_pointer = !server->shot_show_pointer;
				update_shot_bg_buffer(server);
				schedule_all_outputs(server);
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
			if (syms[i] == XKB_KEY_space || syms[i] == XKB_KEY_Return) {
				commit_screenshot(server);
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
		}
		return;
	}

	if ((mods & (WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT)) ==
			(WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT)) {
		for (int i = 0; i < nsyms; i++) {
			if (syms[i] >= XKB_KEY_F1 && syms[i] <= XKB_KEY_F12) {
				if (server->session) {
					unsigned vt = (unsigned)(syms[i] - XKB_KEY_F1 + 1);
					wlr_session_change_vt(server->session, vt);
				}
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
			if (syms[i] == XKB_KEY_BackSpace) {
				wl_display_terminate(server->wl_display);
				return;
			}
		}
	}

	if (server->lock_active) {
		if (!server->lock_unlocking && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
			for (int i = 0; i < nsyms; i++) {
				if (syms[i] == XKB_KEY_Return || syms[i] == XKB_KEY_space || syms[i] == XKB_KEY_Escape) {
					server->lock_unlocking = true;
					server->lock_from_y = server->lock_y;
					server->lock_anim_t = 0.0;
					schedule_all_outputs(server);
					break;
				}
			}
		}
		return;
	}

	if (mods & server->mod_mask) {
		for (int i = 0; i < nsyms; i++) {
			if (handle_niri_keybinding(server, syms[i], mods)) {
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
		}
	}

	if (server->overview_active) {
		for (int i = 0; i < nsyms; i++) {
			if (syms[i] == XKB_KEY_Escape || syms[i] == XKB_KEY_Return) {
				set_overview_active(server, false);
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
			if (syms[i] == XKB_KEY_Up && server->current_workspace > 1) {
				switch_workspace(server, server->current_workspace - 1);
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
			if (syms[i] == XKB_KEY_Down && server->current_workspace < server->num_workspaces) {
				switch_workspace(server, server->current_workspace + 1);
				keyboard_suppress_add(kb, event->keycode);
				return;
			}
		}
	}

	if (server->input_method && server->input_method->keyboard_grab &&
			!wlr_input_device_get_virtual_keyboard(&kb->wlr_keyboard->base)) {
		wlr_input_method_keyboard_grab_v2_set_keyboard(
			server->input_method->keyboard_grab, kb->wlr_keyboard);
		wlr_input_method_keyboard_grab_v2_send_key(
			server->input_method->keyboard_grab, event->time_msec,
			event->keycode, event->state);
		return;
	}

	wlr_seat_set_keyboard(server->seat, kb->wlr_keyboard);
	wlr_seat_keyboard_notify_key(server->seat, event->time_msec,
		event->keycode, event->state);
}

static void keyboard_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_keyboard *kb = wl_container_of(listener, kb, destroy);
	wl_list_remove(&kb->modifiers.link);
	wl_list_remove(&kb->key.link);
	wl_list_remove(&kb->destroy.link);
	wl_list_remove(&kb->link);
	free(kb);
}

static void server_new_keyboard(struct tiny_server *server, struct wlr_input_device *device) {
	struct wlr_keyboard *wlr_kb = wlr_keyboard_from_input_device(device);
	struct tiny_keyboard *kb = calloc(1, sizeof(*kb));
	kb->server = server;
	kb->wlr_keyboard = wlr_kb;

	struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_keymap *keymap = xkb_keymap_new_from_names(ctx, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
	wlr_keyboard_set_keymap(wlr_kb, keymap);
	xkb_keymap_unref(keymap);
	xkb_context_unref(ctx);
	bool is_virtual = (wlr_input_device_get_virtual_keyboard(device) != NULL);
	wlr_keyboard_set_repeat_info(wlr_kb, is_virtual ? 0 : 30, is_virtual ? 0 : 300);

	kb->modifiers.notify = keyboard_handle_modifiers;
	wl_signal_add(&wlr_kb->events.modifiers, &kb->modifiers);
	kb->key.notify = keyboard_handle_key;
	wl_signal_add(&wlr_kb->events.key, &kb->key);
	wlr_seat_set_keyboard(server->seat, wlr_kb);

	kb->destroy.notify = keyboard_handle_destroy;
	wl_signal_add(&device->events.destroy, &kb->destroy);

	wl_list_insert(&server->keyboards, &kb->link);
}

struct tiny_text_input {
	struct wlr_text_input_v3 *ti;
	struct tiny_server *server;
	struct wl_listener enable;
	struct wl_listener commit;
	struct wl_listener disable;
	struct wl_listener destroy;
	struct wl_list link;
};

struct tiny_input_popup {
	struct wlr_input_popup_surface_v2 *popup;
	struct tiny_server *server;
	struct wlr_scene_tree *scene_tree;
	struct wl_listener commit;
	struct wl_listener destroy;
	struct wl_list link;
};

static void ime_update_popups(struct tiny_server *server) {
	struct wlr_box rect = { .x = 200, .y = 200, .width = 1, .height = 24 };
	bool has_cursor_rect = false;

	if (server->active_text_input && server->active_text_input->ti &&
			server->active_text_input->ti->focused_surface) {
		struct wlr_text_input_v3 *ti = server->active_text_input->ti;
		struct tiny_toplevel *tl = find_toplevel_by_surface(server, ti->focused_surface);
		if (!tl) {
			tl = server->focused_toplevel;
		}
		if (ti->current.features & WLR_TEXT_INPUT_V3_FEATURE_CURSOR_RECTANGLE) {
			struct wlr_box cr = ti->current.cursor_rectangle;
			if (cr.width > 0 || cr.height > 0 || cr.x != 0 || cr.y != 0) {
				rect = cr;
				if (rect.height <= 0) rect.height = 24;
				has_cursor_rect = true;
			}
		}
		if (tl && tl->scene_tree) {
			rect.x += tl->scene_tree->node.x + (has_cursor_rect ? 0 : 40);
			rect.y += tl->scene_tree->node.y + (has_cursor_rect ? 0 : 80);
		}
	} else if (server->focused_toplevel && server->focused_toplevel->scene_tree) {
		rect.x = server->focused_toplevel->scene_tree->node.x + 60;
		rect.y = server->focused_toplevel->scene_tree->node.y + 120;
	}

	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	if (out_box.width > 0 && out_box.height > 0) {
		if (rect.x < out_box.x + 8) rect.x = out_box.x + 8;
		if (rect.x > out_box.x + out_box.width - 320) rect.x = out_box.x + out_box.width - 320;
		if (rect.y < out_box.y + 8) rect.y = out_box.y + 8;
		if (rect.y + rect.height > out_box.y + out_box.height - 60) {
			rect.y = out_box.y + out_box.height - 60 - rect.height;
		}
	}

	struct tiny_input_popup *ip;
	wl_list_for_each(ip, &server->input_popups, link) {
		if (ip->scene_tree) {
			wlr_scene_node_set_enabled(&ip->scene_tree->node, true);
			wlr_scene_node_raise_to_top(&ip->scene_tree->node);
			wlr_scene_node_set_position(&ip->scene_tree->node, rect.x, rect.y + rect.height);
		}
		wlr_input_popup_surface_v2_send_text_input_rectangle(ip->popup, &rect);
	}
}

static void ime_relay_state(struct tiny_server *server, struct tiny_text_input *tti) {
	struct wlr_input_method_v2 *im = server->input_method;
	if (!im || !tti) return;
	struct wlr_text_input_v3 *ti = tti->ti;
	if (ti->current.features & WLR_TEXT_INPUT_V3_FEATURE_SURROUNDING_TEXT) {
		wlr_input_method_v2_send_surrounding_text(im,
			ti->current.surrounding.text ? ti->current.surrounding.text : "",
			ti->current.surrounding.cursor, ti->current.surrounding.anchor);
	}
	wlr_input_method_v2_send_text_change_cause(im, ti->current.text_change_cause);
	if (ti->current.features & WLR_TEXT_INPUT_V3_FEATURE_CONTENT_TYPE) {
		wlr_input_method_v2_send_content_type(im,
			ti->current.content_type.hint, ti->current.content_type.purpose);
	}
	wlr_input_method_v2_send_done(im);
	ime_update_popups(server);
}

static void text_input_handle_enable(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_text_input *tti = wl_container_of(listener, tti, enable);
	struct tiny_server *server = tti->server;
	if (!server->input_method) return;
	server->active_text_input = tti;
	wlr_input_method_v2_send_activate(server->input_method);
	ime_relay_state(server, tti);
}

static void text_input_handle_commit(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_text_input *tti = wl_container_of(listener, tti, commit);
	struct tiny_server *server = tti->server;
	if (!server->input_method || !tti->ti->current_enabled) return;
	if (server->active_text_input != tti) {
		server->active_text_input = tti;
		wlr_input_method_v2_send_activate(server->input_method);
	}
	ime_relay_state(server, tti);
}

static void text_input_handle_disable(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_text_input *tti = wl_container_of(listener, tti, disable);
	struct tiny_server *server = tti->server;
	if (server->active_text_input == tti) {
		server->active_text_input = NULL;
		if (server->input_method) {
			wlr_input_method_v2_send_deactivate(server->input_method);
			wlr_input_method_v2_send_done(server->input_method);
		}
	}
}

static void text_input_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_text_input *tti = wl_container_of(listener, tti, destroy);
	if (tti->server->active_text_input == tti) {
		tti->server->active_text_input = NULL;
		if (tti->server->input_method) {
			wlr_input_method_v2_send_deactivate(tti->server->input_method);
			wlr_input_method_v2_send_done(tti->server->input_method);
		}
	}
	wl_list_remove(&tti->enable.link);
	wl_list_remove(&tti->commit.link);
	wl_list_remove(&tti->disable.link);
	wl_list_remove(&tti->destroy.link);
	wl_list_remove(&tti->link);
	free(tti);
}

static void server_new_text_input(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_text_input);
	struct wlr_text_input_v3 *ti = data;
	struct tiny_text_input *tti = calloc(1, sizeof(*tti));
	tti->ti = ti;
	tti->server = server;
	tti->enable.notify = text_input_handle_enable;
	wl_signal_add(&ti->events.enable, &tti->enable);
	tti->commit.notify = text_input_handle_commit;
	wl_signal_add(&ti->events.commit, &tti->commit);
	tti->disable.notify = text_input_handle_disable;
	wl_signal_add(&ti->events.disable, &tti->disable);
	tti->destroy.notify = text_input_handle_destroy;
	wl_signal_add(&ti->events.destroy, &tti->destroy);
	wl_list_insert(&server->text_inputs, &tti->link);

	struct wlr_surface *focused = server->seat->keyboard_state.focused_surface;
	if (focused && wl_resource_get_client(ti->resource) ==
			wl_resource_get_client(focused->resource)) {
		wlr_text_input_v3_send_enter(ti, focused);
	}
}

static void seat_handle_kb_focus_change(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, seat_kb_focus_change);
	struct wlr_seat_keyboard_focus_change_event *ev = data;
	if (ev->old_surface == ev->new_surface) return;

	struct tiny_text_input *tti;
	wl_list_for_each(tti, &server->text_inputs, link) {
		if (tti->ti->focused_surface && tti->ti->focused_surface != ev->new_surface) {
			wlr_text_input_v3_send_leave(tti->ti);
		}
	}
	if (server->active_text_input &&
			server->active_text_input->ti->focused_surface != ev->new_surface) {
		server->active_text_input = NULL;
		if (server->input_method) {
			wlr_input_method_v2_send_deactivate(server->input_method);
			wlr_input_method_v2_send_done(server->input_method);
		}
	}
	if (ev->new_surface) {
		struct wl_client *new_client = wl_resource_get_client(ev->new_surface->resource);
		wl_list_for_each(tti, &server->text_inputs, link) {
			if (wl_resource_get_client(tti->ti->resource) == new_client) {
				wlr_text_input_v3_send_enter(tti->ti, ev->new_surface);
			}
		}
	}
}

static void im_handle_commit(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_server *server = wl_container_of(listener, server, im_commit);
	struct wlr_input_method_v2 *im = server->input_method;
	if (!im || !server->active_text_input) return;
	struct wlr_text_input_v3 *ti = server->active_text_input->ti;
	if (!ti->current_enabled) return;

	if (im->current.preedit.text) {
		wlr_text_input_v3_send_preedit_string(ti, im->current.preedit.text,
			im->current.preedit.cursor_begin, im->current.preedit.cursor_end);
	}
	if (im->current.commit_text) {
		wlr_text_input_v3_send_commit_string(ti, im->current.commit_text);
	}
	if (im->current.delete.before_length || im->current.delete.after_length) {
		wlr_text_input_v3_send_delete_surrounding_text(ti,
			im->current.delete.before_length, im->current.delete.after_length);
	}
	wlr_text_input_v3_send_done(ti);
	ime_update_popups(server);
	schedule_all_outputs(server);
}

static void input_popup_handle_commit(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_input_popup *ip = wl_container_of(listener, ip, commit);
	ime_update_popups(ip->server);
	schedule_all_outputs(ip->server);
}

static void input_popup_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_input_popup *ip = wl_container_of(listener, ip, destroy);
	struct tiny_server *server = ip->server;
	if (ip->scene_tree) {
		wlr_scene_node_destroy(&ip->scene_tree->node);
	}
	wl_list_remove(&ip->commit.link);
	wl_list_remove(&ip->destroy.link);
	wl_list_remove(&ip->link);
	free(ip);
	schedule_all_outputs(server);
}

static void im_handle_new_popup(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, im_new_popup);
	struct wlr_input_popup_surface_v2 *popup = data;
	struct tiny_input_popup *ip = calloc(1, sizeof(*ip));
	ip->popup = popup;
	ip->server = server;
	ip->scene_tree = wlr_scene_subsurface_tree_create(server->panel_tree, popup->surface);
	ip->commit.notify = input_popup_handle_commit;
	wl_signal_add(&popup->surface->events.commit, &ip->commit);
	ip->destroy.notify = input_popup_handle_destroy;
	wl_signal_add(&popup->events.destroy, &ip->destroy);
	wl_list_insert(&server->input_popups, &ip->link);
	ime_update_popups(server);
	schedule_all_outputs(server);
}

static void im_handle_grab_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_server *server = wl_container_of(listener, server, im_grab_destroy);
	wl_list_remove(&server->im_grab_destroy.link);
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	if (kb) {
		wlr_seat_keyboard_notify_modifiers(server->seat, &kb->modifiers);
	}
}

static void im_handle_grab_keyboard(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, im_grab_keyboard);
	struct wlr_input_method_keyboard_grab_v2 *grab = data;
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	if (kb) {
		wlr_input_method_keyboard_grab_v2_set_keyboard(grab, kb);
	}
	server->im_grab_destroy.notify = im_handle_grab_destroy;
	wl_signal_add(&grab->events.destroy, &server->im_grab_destroy);
}

static void im_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_server *server = wl_container_of(listener, server, im_destroy);
	wl_list_remove(&server->im_commit.link);
	wl_list_remove(&server->im_new_popup.link);
	wl_list_remove(&server->im_grab_keyboard.link);
	wl_list_remove(&server->im_destroy.link);
	server->input_method = NULL;
}

static void server_new_input_method(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_input_method);
	struct wlr_input_method_v2 *im = data;
	if (server->input_method) {
		wlr_input_method_v2_send_unavailable(im);
		return;
	}
	server->input_method = im;
	server->im_commit.notify = im_handle_commit;
	wl_signal_add(&im->events.commit, &server->im_commit);
	server->im_new_popup.notify = im_handle_new_popup;
	wl_signal_add(&im->events.new_popup_surface, &server->im_new_popup);
	server->im_grab_keyboard.notify = im_handle_grab_keyboard;
	wl_signal_add(&im->events.grab_keyboard, &server->im_grab_keyboard);
	server->im_destroy.notify = im_handle_destroy;
	wl_signal_add(&im->events.destroy, &server->im_destroy);

	if (server->active_text_input && server->active_text_input->ti->current_enabled) {
		wlr_input_method_v2_send_activate(im);
		ime_relay_state(server, server->active_text_input);
	}
}

static void server_new_virtual_keyboard(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_virtual_keyboard);
	struct wlr_virtual_keyboard_v1 *vk = data;
	server_new_keyboard(server, &vk->keyboard.base);
}

static void server_new_input(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_input);
	struct wlr_input_device *device = data;

	switch (device->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		server_new_keyboard(server, device);
		break;
	case WLR_INPUT_DEVICE_POINTER:
		wlr_cursor_attach_input_device(server->cursor, device);
		break;
	default:
		break;
	}

	uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&server->keyboards)) {
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	}
	wlr_seat_set_capabilities(server->seat, caps);
}

static struct tiny_toplevel *desktop_toplevel_at(struct tiny_server *server,
		double lx, double ly, struct wlr_surface **surface, double *sx, double *sy) {
	struct wlr_scene_node *node = wlr_scene_node_at(&server->scene->tree.node, lx, ly, sx, sy);
	if (!node || node->type != WLR_SCENE_NODE_BUFFER) {
		return NULL;
	}
	struct wlr_scene_buffer *scene_buffer = wlr_scene_buffer_from_node(node);
	struct wlr_scene_surface *scene_surface = wlr_scene_surface_try_from_buffer(scene_buffer);
	if (!scene_surface) {
		return NULL;
	}
	*surface = scene_surface->surface;

	struct wlr_scene_tree *tree = node->parent;
	while (tree && tree->node.data == NULL) {
		tree = tree->node.parent;
	}
	return tree ? tree->node.data : NULL;
}

static void reset_cursor_mode(struct tiny_server *server) {
	if (server->cursor_mode == TINY_CURSOR_RESIZE && server->grabbed_toplevel &&
			server->grabbed_toplevel->type == TINY_VIEW_XDG &&
			server->grabbed_toplevel->xdg_toplevel) {
		wlr_xdg_toplevel_set_resizing(server->grabbed_toplevel->xdg_toplevel, false);
	}
	if (server->cursor_mode != TINY_CURSOR_PASSTHROUGH && server->cursor && server->cursor_mgr) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
	}
	server->cursor_mode = TINY_CURSOR_PASSTHROUGH;
	server->grabbed_toplevel = NULL;
	server->grab_from_client = false;
	server->snap_target = 0;
	server->drop_preview_active = false;
	server->drop_mode = 0;
	server->drop_target_tl = NULL;
}

static void update_drag_drop_target(struct tiny_server *server, struct tiny_toplevel *drag_tl,
		const struct wlr_box *out_box) {
	double dist = hypot(server->cursor->x - server->grab_start_x,
		server->cursor->y - server->grab_start_y);
	if (dist < 14.0 || out_box->width <= 0 || out_box->height <= 0) {
		server->drop_preview_active = false;
		server->drop_mode = 0;
		server->drop_target_tl = NULL;
		return;
	}

	int top_inset = get_top_inset(server);
	int top_y = out_box->y + top_inset + STRIP_GAP;
	int avail_w = out_box->width - 2 * STRIP_GAP;
	int avail_h = out_box->height - top_inset - 2 * STRIP_GAP;
	if (avail_w < 200) avail_w = out_box->width;
	if (avail_h < 200) avail_h = out_box->height - top_inset;

	struct tiny_toplevel *others[64];
	int n = 0;
	struct tiny_toplevel *it;
	wl_list_for_each(it, &server->toplevels, link) {
		if (it != drag_tl && is_tiled_in_ws(it, server->current_workspace)) {
			ensure_col_id(it);
			if (n < 64) others[n++] = it;
		}
	}
	if (n == 0) {
		server->drop_preview_active = false;
		server->drop_mode = 0;
		server->drop_target_tl = NULL;
		return;
	}

	double cx = server->cursor->x;
	double cy = server->cursor->y;
	int mode = 0;
	struct tiny_toplevel *target = NULL;
	double px = 0, py = 0, pw = 0, ph = 0;

	int idx = 0;
	int first_col_x = 1 << 30;
	int last_col_r = -(1 << 30);
	struct tiny_toplevel *first_tl = others[0];
	struct tiny_toplevel *last_tl = others[n - 1];

	while (idx < n) {
		uint64_t cid = others[idx]->col_id;
		int end = idx + 1;
		while (end < n && others[end]->col_id == cid) end++;

		int col_x = others[idx]->x - server->scroll_x;
		int col_w = (others[idx]->tile_w > 0) ? others[idx]->tile_w : compute_tiled_width(others[idx], avail_w);
		if (col_x < first_col_x) first_col_x = col_x;
		if (col_x + col_w > last_col_r) last_col_r = col_x + col_w;

		if (cx >= (double)(col_x - STRIP_GAP / 2) && cx <= (double)(col_x + col_w + STRIP_GAP / 2)) {
			double edge_w = col_w * 0.18;
			if (edge_w < 28.0) edge_w = 28.0;
			if (edge_w > 96.0) edge_w = 96.0;

			if (cx < (double)col_x + edge_w) {
				mode = 3; /* new column to the left */
				target = others[idx];
				px = (double)col_x;
				py = (double)top_y;
				pw = fmax(80.0, col_w * 0.42);
				ph = (double)avail_h;
			} else if (cx > (double)(col_x + col_w) - edge_w) {
				mode = 4; /* new column to the right */
				target = others[end - 1];
				pw = fmax(80.0, col_w * 0.42);
				px = (double)(col_x + col_w) - pw;
				py = (double)top_y;
				ph = (double)avail_h;
			} else {
				struct tiny_toplevel *hit = others[idx];
				for (int k = idx; k < end; k++) {
					int wy = others[k]->y;
					int wh = (others[k]->tile_h > 0) ? others[k]->tile_h : avail_h;
					if (cy >= (double)(wy - STRIP_GAP) && cy <= (double)(wy + wh + STRIP_GAP)) {
						hit = others[k];
						break;
					}
					if (cy > (double)(wy + wh)) hit = others[k];
				}
				int hy = hit->y;
				int hh = (hit->tile_h > 0) ? hit->tile_h : avail_h;
				double half_h = fmax(60.0, ((double)hh - (double)STRIP_GAP) * 0.5);
				target = hit;
				px = (double)col_x;
				pw = (double)col_w;
				ph = half_h;
				if (cy < (double)hy + (double)hh * 0.5) {
					mode = 1; /* stack above hit */
					py = (double)hy;
				} else {
					mode = 2; /* stack below hit */
					py = (double)hy + (double)hh - half_h;
				}
			}
			break;
		}
		idx = end;
	}

	if (mode == 0) {
		if (cx < (double)first_col_x) {
			mode = 3;
			target = first_tl;
			int fw = (first_tl->tile_w > 0) ? first_tl->tile_w : compute_tiled_width(first_tl, avail_w);
			px = (double)(out_box->x + STRIP_GAP);
			py = (double)top_y;
			pw = fmax(80.0, fw * 0.46);
			ph = (double)avail_h;
		} else if (cx > (double)last_col_r) {
			mode = 4;
			target = last_tl;
			int lw = (last_tl->tile_w > 0) ? last_tl->tile_w : compute_tiled_width(last_tl, avail_w);
			pw = fmax(80.0, fmin((double)lw, (double)(out_box->x + out_box->width - STRIP_GAP - last_col_r - STRIP_GAP)));
			if (pw < 120.0) pw = fmax(80.0, lw * 0.46);
			px = (double)(last_col_r + STRIP_GAP);
			if (px + pw > (double)(out_box->x + out_box->width - STRIP_GAP)) {
				px = (double)(out_box->x + out_box->width - STRIP_GAP) - pw;
			}
			py = (double)top_y;
			ph = (double)avail_h;
		}
	}

	if (mode != 0 && target) {
		bool was_active = server->drop_preview_active;
		server->drop_preview_active = true;
		server->drop_mode = mode;
		server->drop_target_tl = target;
		server->drop_to_x = px;
		server->drop_to_y = py;
		server->drop_to_w = pw;
		server->drop_to_h = ph;
		if (!was_active && server->drop_alpha <= 0.02) {
			server->drop_cur_x = px + 10.0;
			server->drop_cur_y = py + 10.0;
			server->drop_cur_w = fmax(20.0, pw - 20.0);
			server->drop_cur_h = fmax(20.0, ph - 20.0);
		}
	} else {
		server->drop_preview_active = false;
		server->drop_mode = 0;
		server->drop_target_tl = NULL;
	}
}

static void process_cursor_move(struct tiny_server *server) {
	struct tiny_toplevel *tl = server->grabbed_toplevel;
	if (!tl || !tl->mapped) {
		reset_cursor_mode(server);
		return;
	}
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
	double mid_x = out_box.x + out_box.width * 0.5;
	int new_snap = 0;

	if (!tl->floating) {
		int new_x = server->grab_geobox.x + (int)lround(server->cursor->x - server->grab_start_x);
		int new_y = server->grab_geobox.y + (int)lround(server->cursor->y - server->grab_start_y);
		wlr_scene_node_set_position(&tl->scene_tree->node, new_x, new_y);
		update_drag_drop_target(server, tl, &out_box);
		if (!server->drop_preview_active && out_box.width > 0 &&
				fabs(server->cursor->x - server->grab_start_x) >= 14.0) {
			if (server->cursor->x >= mid_x) {
				new_snap = 2;
			} else if (tl->snap_side == 2 || server->cursor->x <= out_box.x + out_box.width * 0.25) {
				new_snap = 1;
			}
		}
	} else {
		int fw = 0, fh = 0;
		get_toplevel_size(tl, &fw, &fh);
		int top_inset = get_top_inset(server);
		int nx = (int)(server->cursor->x - server->grab_x);
		int ny = (int)(server->cursor->y - server->grab_y);
		if (out_box.width > 0 && fw > 0) {
			if (nx > out_box.x + out_box.width - 48) nx = out_box.x + out_box.width - 48;
			if (nx + fw < out_box.x + 48) nx = out_box.x + 48 - fw;
		}
		if (out_box.height > 0 && fh > 0) {
			if (ny < out_box.y + top_inset) ny = out_box.y + top_inset;
			if (ny > out_box.y + out_box.height - 48) ny = out_box.y + out_box.height - 48;
		}
		tl->float_x = nx;
		tl->float_y = ny;
		wlr_scene_node_set_position(&tl->scene_tree->node, tl->float_x, tl->float_y);
		if (tl->type == TINY_VIEW_XWAYLAND) {
			view_set_geometry(tl, tl->float_x, tl->float_y, fw, fh);
		}
	}

	server->snap_target = new_snap;
	schedule_all_outputs(server);
}

static void process_cursor_resize(struct tiny_server *server) {
	struct tiny_toplevel *tl = server->grabbed_toplevel;
	if (!tl || !tl->mapped) {
		reset_cursor_mode(server);
		return;
	}
	if (!tl->floating) {
		/* Resizing a tiled column adjusts its width_ratio in place */
		struct wlr_box out_box = {0};
		wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
		int avail_w = out_box.width - 2 * STRIP_GAP;
		if (avail_w < 200) {
			avail_w = out_box.width;
		}
		if (avail_w > 0) {
			double dx = server->cursor->x - server->grab_x;
			if (server->resize_edges & WLR_EDGE_LEFT) {
				dx = -dx;
			}
			double ratio = server->grab_start_ratio + dx / (double)avail_w;
			if (ratio < 0.2) {
				ratio = 0.2;
			} else if (ratio > 1.0) {
				ratio = 1.0;
			}
			sync_column_width_ratio(tl, ratio, false);
			relayout_tiled(server, false);
		}
		return;
	}

	double border_x = server->cursor->x - server->grab_x;
	double border_y = server->cursor->y - server->grab_y;
	int new_left = server->grab_geobox.x;
	int new_right = server->grab_geobox.x + server->grab_geobox.width;
	int new_top = server->grab_geobox.y;
	int new_bottom = server->grab_geobox.y + server->grab_geobox.height;

	const int min_w = 160;
	const int min_h = 100;

	if (server->resize_edges & WLR_EDGE_TOP) {
		new_top = (int)border_y;
		if (new_top > new_bottom - min_h) {
			new_top = new_bottom - min_h;
		}
	} else if (server->resize_edges & WLR_EDGE_BOTTOM) {
		new_bottom = (int)border_y;
		if (new_bottom < new_top + min_h) {
			new_bottom = new_top + min_h;
		}
	}
	if (server->resize_edges & WLR_EDGE_LEFT) {
		new_left = (int)border_x;
		if (new_left > new_right - min_w) {
			new_left = new_right - min_w;
		}
	} else if (server->resize_edges & WLR_EDGE_RIGHT) {
		new_right = (int)border_x;
		if (new_right < new_left + min_w) {
			new_right = new_left + min_w;
		}
	}

	tl->float_x = new_left;
	tl->float_y = new_top;
	wlr_scene_node_set_position(&tl->scene_tree->node, tl->float_x, tl->float_y);

	int new_w = new_right - new_left;
	int new_h = new_bottom - new_top;
	tl->saved_w = new_w;
	tl->saved_h = new_h;
	view_set_geometry(tl, tl->float_x, tl->float_y, new_w, new_h);
	schedule_all_outputs(server);
}

static void check_hot_corner(struct tiny_server *server) {
	struct wlr_output *out = wlr_output_layout_output_at(
		server->output_layout, server->cursor->x, server->cursor->y);
	if (!out) return;
	struct wlr_box box = {0};
	wlr_output_layout_get_box(server->output_layout, out, &box);
	double lx = server->cursor->x - (double)box.x;
	double ly = server->cursor->y - (double)box.y;
	if (lx <= 6.0 && ly <= 6.0) {
		if (server->hot_corner_armed) {
			server->hot_corner_armed = false;
			set_overview_active(server, !server->overview_active);
		}
	} else if (lx > 24.0 || ly > 24.0) {
		server->hot_corner_armed = true;
	}
}

static struct tiny_toplevel *find_floating_resize_edge(struct tiny_server *server,
		double cx, double cy, uint32_t *out_edges) {
	const int margin = 8;
	struct tiny_toplevel *tl;
	wl_list_for_each_reverse(tl, &server->toplevels, link) {
		if (!tl->mapped || tl->role != TINY_ROLE_WINDOW ||
				!tl->floating || tl->fullscreen || tl->override_redirect ||
				tl->workspace != server->current_workspace || !tl->scene_tree) {
			continue;
		}
		int x = tl->scene_tree->node.x;
		int y = tl->scene_tree->node.y;
		int w = 0, h = 0;
		get_toplevel_size(tl, &w, &h);
		if (w <= 0 || h <= 0) continue;
		if (cx < x - margin || cx > x + w + margin ||
				cy < y - margin || cy > y + h + margin) {
			continue;
		}
		uint32_t edges = 0;
		if (cx <= x + margin) edges |= WLR_EDGE_LEFT;
		else if (cx >= x + w - margin) edges |= WLR_EDGE_RIGHT;
		if (cy <= y + margin) edges |= WLR_EDGE_TOP;
		else if (cy >= y + h - margin) edges |= WLR_EDGE_BOTTOM;
		if (edges != 0) {
			struct wlr_surface *hit_s = NULL;
			double hsx = 0, hsy = 0;
			struct tiny_toplevel *hit_tl = desktop_toplevel_at(server, cx, cy, &hit_s, &hsx, &hsy);
			if (hit_tl && hit_tl != tl && hit_tl->role == TINY_ROLE_WINDOW) {
				return NULL;
			}
			*out_edges = edges;
			return tl;
		}
		return NULL;
	}
	return NULL;
}

static const char *resize_cursor_for_edges(uint32_t edges) {
	if ((edges & WLR_EDGE_LEFT) && (edges & WLR_EDGE_TOP)) return "nwse-resize";
	if ((edges & WLR_EDGE_RIGHT) && (edges & WLR_EDGE_BOTTOM)) return "nwse-resize";
	if ((edges & WLR_EDGE_RIGHT) && (edges & WLR_EDGE_TOP)) return "nesw-resize";
	if ((edges & WLR_EDGE_LEFT) && (edges & WLR_EDGE_BOTTOM)) return "nesw-resize";
	if (edges & (WLR_EDGE_LEFT | WLR_EDGE_RIGHT)) return "ew-resize";
	if (edges & (WLR_EDGE_TOP | WLR_EDGE_BOTTOM)) return "ns-resize";
	return "default";
}

static void process_cursor_motion(struct tiny_server *server, uint32_t time_msec) {
	if (server->lock_active) {
		if (server->lock_dragging && !server->lock_unlocking) {
			double dy = server->cursor->y - server->lock_drag_start_y;
			server->lock_y = (dy < 0.0) ? dy : 0.0;
			if (dy < -110.0) {
				server->lock_dragging = false;
				server->lock_unlocking = true;
				server->lock_from_y = server->lock_y;
				server->lock_anim_t = 0.0;
			}
			schedule_all_outputs(server);
		}
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
		return;
	}
	if (server->screenshot_active) {
		if (!server->shot_freeze_pending) {
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "crosshair");
			if (server->screenshot_dragging) {
				server->shot_x1 = server->cursor->x;
				server->shot_y1 = server->cursor->y;
				server->shot_has_sel =
					(fabs(server->shot_x1 - server->shot_x0) >= 6.0 &&
					 fabs(server->shot_y1 - server->shot_y0) >= 6.0);
				update_screenshot_overlay(server);
			}
		}
		wlr_seat_pointer_clear_focus(server->seat);
		return;
	}
	if (server->cursor_mode == TINY_CURSOR_MOVE) {
		process_cursor_move(server);
		return;
	}
	if (server->cursor_mode == TINY_CURSOR_RESIZE) {
		process_cursor_resize(server);
		return;
	}
	if (server->overview_active && server->ov_drag_tl) {
		if (!server->ov_dragging &&
				hypot(server->cursor->x - server->ov_drag_start_x,
					server->cursor->y - server->ov_drag_start_y) >= 8.0) {
			server->ov_dragging = true;
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "grabbing");
		}
		if (server->ov_dragging) {
			struct wlr_output *out = wlr_output_layout_output_at(
				server->output_layout, server->cursor->x, server->cursor->y);
			if (out) {
				struct wlr_box ob = {0};
				wlr_output_layout_get_box(server->output_layout, out, &ob);
				int best_ws = server->ov_drag_tl->workspace;
				double best_dist = 1e12;
				for (int ws = 1; ws <= server->num_workspaces; ws++) {
					struct wlr_box card = {0};
					double sc = 1.0;
					overview_card_box(server, ob.x, ob.y, ob.width, ob.height, ws, &card, &sc);
					double cy = (double)card.y + (double)card.height * 0.5;
					double d = fabs(server->cursor->y - cy);
					if (server->cursor->y >= card.y - 12 &&
							server->cursor->y <= card.y + card.height + 12) {
						best_ws = ws;
						break;
					}
					if (d < best_dist) {
						best_dist = d;
						best_ws = ws;
					}
				}
				server->ov_drag_target_ws = best_ws;
			}
			wlr_seat_pointer_clear_focus(server->seat);
			schedule_all_outputs(server);
			return;
		}
	}
	check_hot_corner(server);

	if (!server->overview_active) {
		uint32_t redges = 0;
		if (find_floating_resize_edge(server, server->cursor->x, server->cursor->y, &redges)) {
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
				resize_cursor_for_edges(redges));
			wlr_seat_pointer_clear_focus(server->seat);
			return;
		}
	}

	double sx = 0, sy = 0;
	struct wlr_surface *surface = NULL;
	struct tiny_toplevel *tl = desktop_toplevel_at(server,
		server->cursor->x, server->cursor->y, &surface, &sx, &sy);
	if (server->overview_active && tl != server->bar_tl) {
		tl = NULL;
		surface = NULL;
	}
	if (!tl) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
	}
	if (surface) {
		wlr_seat_pointer_notify_enter(server->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat, time_msec, sx, sy);
	} else {
		wlr_seat_pointer_clear_focus(server->seat);
	}
	if (server->active_drag_icon) {
		schedule_all_outputs(server);
	}
}

static void server_cursor_motion(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, cursor_motion);
	struct wlr_pointer_motion_event *event = data;
	wlr_cursor_move(server->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	process_cursor_motion(server, event->time_msec);
}

static void server_cursor_motion_absolute(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, cursor_motion_absolute);
	struct wlr_pointer_motion_absolute_event *event = data;
	wlr_cursor_warp_absolute(server->cursor, &event->pointer->base, event->x, event->y);
	process_cursor_motion(server, event->time_msec);
}

static void begin_interactive(struct tiny_toplevel *tl, enum tiny_cursor_mode mode,
		uint32_t edges, bool from_client) {
	if (!tl || tl->role != TINY_ROLE_WINDOW || tl->override_redirect || tl->fullscreen) {
		return;
	}
	struct tiny_server *server = tl->server;
	tl->anim_active = false;
	tl->anim_resize = false;
	server->grabbed_toplevel = tl;
	server->cursor_mode = mode;
	server->grab_from_client = from_client;
	server->grab_start_x = server->cursor->x;
	server->grab_start_y = server->cursor->y;
	server->snap_target = 0;

	if (!tl->floating) {
		server->grab_x = server->cursor->x;
		server->grab_y = server->cursor->y;
		server->grab_start_ratio = tl->maximized ? 1.0 : tl->width_ratio;
		server->resize_edges = edges ? edges : WLR_EDGE_RIGHT;
		if (mode == TINY_CURSOR_MOVE) {
			server->grab_geobox.x = tl->scene_tree->node.x;
			server->grab_geobox.y = tl->scene_tree->node.y;
			get_toplevel_size(tl, &server->grab_geobox.width, &server->grab_geobox.height);
			wlr_scene_node_raise_to_top(&tl->scene_tree->node);
			server->drop_preview_active = false;
			server->drop_mode = 0;
			server->drop_target_tl = NULL;
			if (server->cursor && server->cursor_mgr) {
				wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "grabbing");
			}
		}
		return;
	}

	if (mode == TINY_CURSOR_MOVE) {
		server->grab_x = server->cursor->x - tl->float_x;
		server->grab_y = server->cursor->y - tl->float_y;
	} else {
		struct wlr_box geo = {0};
		get_toplevel_size(tl, &geo.width, &geo.height);
		if (edges == 0) {
			double cx = tl->float_x + geo.width / 2.0;
			double cy = tl->float_y + geo.height / 2.0;
			edges |= (server->cursor->x < cx) ? WLR_EDGE_LEFT : WLR_EDGE_RIGHT;
			edges |= (server->cursor->y < cy) ? WLR_EDGE_TOP : WLR_EDGE_BOTTOM;
		}
		double border_x = tl->float_x + ((edges & WLR_EDGE_RIGHT) ? geo.width : 0);
		double border_y = tl->float_y + ((edges & WLR_EDGE_BOTTOM) ? geo.height : 0);
		server->grab_x = server->cursor->x - border_x;
		server->grab_y = server->cursor->y - border_y;
		server->grab_geobox.x = tl->float_x;
		server->grab_geobox.y = tl->float_y;
		server->grab_geobox.width = geo.width;
		server->grab_geobox.height = geo.height;
		server->resize_edges = edges;
		if (tl->type == TINY_VIEW_XDG && tl->xdg_toplevel) {
			wlr_xdg_toplevel_set_resizing(tl->xdg_toplevel, true);
		}
	}
}

static void ipc_send_output_state(struct tiny_server *server) {
	if (!ipc_has_clients(server)) {
		return;
	}
	char seed_line[96];
	snprintf(seed_line, sizeof(seed_line), "THEME_SEED %.3f %.3f %.3f\n",
		server->seed_r, server->seed_g, server->seed_b);
	ipc_send_str(server, seed_line);

	if (wl_list_empty(&server->outputs)) {
		return;
	}
	struct tiny_output *out = wl_container_of(server->outputs.next, out, link);
	struct wlr_output *wo = out->wlr_output;
	int cur_w = wo->width;
	int cur_h = wo->height;
	int cur_mhz = wo->refresh;
	if (cur_mhz <= 0 && wo->current_mode) {
		cur_mhz = wo->current_mode->refresh;
	}
	const char *oname = (wo->name && wo->name[0]) ? wo->name : "OUT-1";
	char info_line[1024];
	snprintf(info_line, sizeof(info_line),
		"OUT_INFO %s %d %d %d %s\n",
		oname, cur_w, cur_h, cur_mhz,
		server->wallpaper_path[0] ? server->wallpaper_path : "none");
	ipc_send_str(server, info_line);

	struct wlr_output_mode *m;
	wl_list_for_each(m, &wo->modes, link) {
		char mline[128];
		snprintf(mline, sizeof(mline), "OUT_MODE %d %d %d\n", m->width, m->height, m->refresh);
		ipc_send_str(server, mline);
	}
	ipc_send_str(server, "OUT_MODES_END\n");
}

static void server_cursor_button(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, cursor_button);
	struct wlr_pointer_button_event *event = data;

	if (server->lock_active) {
		if (event->button == BTN_LEFT) {
			if (event->state == WL_POINTER_BUTTON_STATE_PRESSED && !server->lock_unlocking) {
				server->lock_dragging = true;
				server->lock_drag_start_y = server->cursor->y;
			} else if (event->state == WL_POINTER_BUTTON_STATE_RELEASED && server->lock_dragging) {
				server->lock_dragging = false;
				if (server->lock_y < -70.0) {
					server->lock_unlocking = true;
					server->lock_from_y = server->lock_y;
					server->lock_anim_t = 0.0;
				} else {
					server->lock_y = 0.0;
				}
				schedule_all_outputs(server);
			}
		}
		return;
	}

	if (server->screenshot_active) {
		if (server->shot_freeze_pending) {
			return;
		}
		if (event->state == WL_POINTER_BUTTON_STATE_PRESSED) {
			if (event->button == BTN_LEFT) {
				server->screenshot_dragging = true;
				server->shot_x0 = server->shot_x1 = server->cursor->x;
				server->shot_y0 = server->shot_y1 = server->cursor->y;
				server->shot_has_sel = false;
				update_screenshot_overlay(server);
			} else if (event->button == BTN_RIGHT) {
				cancel_screenshot_mode(server);
			}
		} else if (event->state == WL_POINTER_BUTTON_STATE_RELEASED &&
				event->button == BTN_LEFT) {
			if (server->screenshot_dragging) {
				server->screenshot_dragging = false;
				server->shot_x1 = server->cursor->x;
				server->shot_y1 = server->cursor->y;
				server->shot_has_sel =
					(fabs(server->shot_x1 - server->shot_x0) >= 6.0 &&
					 fabs(server->shot_y1 - server->shot_y0) >= 6.0);
				update_screenshot_overlay(server);
			}
		}
		return;
	}

	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		if (server->cursor_mode != TINY_CURSOR_PASSTHROUGH) {
			bool from_client = server->grab_from_client;
			struct tiny_toplevel *tl = server->grabbed_toplevel;
			enum tiny_cursor_mode old_mode = server->cursor_mode;
			int snap = server->snap_target;
			bool had_drop = server->drop_preview_active;
			int drop_mode = server->drop_mode;
			struct tiny_toplevel *drop_tgt = server->drop_target_tl;
			double drag_dx = server->cursor->x - server->grab_start_x;
			reset_cursor_mode(server);

			if (old_mode == TINY_CURSOR_MOVE && tl && tl->mapped) {
				if (had_drop && drop_mode != 0 && drop_tgt && drop_tgt->mapped && drop_tgt != tl) {
					tl->floating = false;
					tl->maximized = false;
					tl->snap_side = 0;
					view_set_maximized(tl, false);
					wlr_scene_node_reparent(&tl->scene_tree->node, server->tiled_tree);
					uint64_t tgt_cid = ensure_col_id(drop_tgt);

					if (drop_mode == 1) {
						tl->col_id = tgt_cid;
						tl->width_ratio = drop_tgt->width_ratio;
						wl_list_remove(&tl->link);
						wl_list_insert(drop_tgt->link.prev, &tl->link);
					} else if (drop_mode == 2) {
						tl->col_id = tgt_cid;
						tl->width_ratio = drop_tgt->width_ratio;
						wl_list_remove(&tl->link);
						wl_list_insert(&drop_tgt->link, &tl->link);
					} else if (drop_mode == 3) {
						struct tiny_toplevel *col_first = drop_tgt;
						struct tiny_toplevel *it;
						wl_list_for_each(it, &server->toplevels, link) {
							if (it != tl && is_tiled_in_ws(it, server->current_workspace) &&
									it->col_id == tgt_cid) {
								col_first = it;
								break;
							}
						}
						tl->col_id = ++server->next_col_id;
						wl_list_remove(&tl->link);
						wl_list_insert(col_first->link.prev, &tl->link);
					} else if (drop_mode == 4) {
						struct tiny_toplevel *col_last = drop_tgt;
						struct tiny_toplevel *it;
						wl_list_for_each(it, &server->toplevels, link) {
							if (it != tl && is_tiled_in_ws(it, server->current_workspace) &&
									it->col_id == tgt_cid) {
								col_last = it;
							}
						}
						tl->col_id = ++server->next_col_id;
						wl_list_remove(&tl->link);
						wl_list_insert(&col_last->link, &tl->link);
					}
					relayout_tiled_anim(server, true, tl);
					ipc_send_window_list(server);
				} else if (snap != 0) {
					tl->floating = false;
					tl->maximized = false;
					view_set_maximized(tl, false);
					wlr_scene_node_reparent(&tl->scene_tree->node, server->tiled_tree);
					tl->width_ratio = 0.5;
					tl->snap_side = snap;
					if (snap == 2) {
						struct tiny_toplevel *cand, *last_tiled = NULL;
						wl_list_for_each(cand, &server->toplevels, link) {
							if (cand != tl && cand->mapped && cand->role == TINY_ROLE_WINDOW &&
									!cand->override_redirect && !cand->floating &&
									!cand->fullscreen && cand->workspace == tl->workspace) {
								last_tiled = cand;
							}
						}
						if (last_tiled) {
							wl_list_remove(&tl->link);
							wl_list_insert(&last_tiled->link, &tl->link);
						}
					} else if (snap == 1) {
						struct tiny_toplevel *cand, *first_tiled = NULL;
						wl_list_for_each(cand, &server->toplevels, link) {
							if (cand != tl && cand->mapped && cand->role == TINY_ROLE_WINDOW &&
									!cand->override_redirect && !cand->floating &&
									!cand->fullscreen && cand->workspace == tl->workspace) {
								first_tiled = cand;
								break;
							}
						}
						if (first_tiled) {
							wl_list_remove(&tl->link);
							wl_list_insert(first_tiled->link.prev, &tl->link);
						}
					}
					relayout_tiled_anim(server, true, tl);
				} else if (!tl->floating) {
					bool swapped = false;
					if (drag_dx > 80.0) {
						swapped = move_toplevel_in_strip(tl, 1);
					} else if (drag_dx < -80.0) {
						swapped = move_toplevel_in_strip(tl, -1);
					}
					if (!swapped) {
						relayout_tiled_anim(server, true, tl);
					}
				}
			}
			if (!from_client) {
				return;
			}
		}
		if (server->overview_active && server->ov_drag_tl && event->button == BTN_LEFT) {
			struct tiny_toplevel *dtl = server->ov_drag_tl;
			bool was_dragging = server->ov_dragging;
			int dst_ws = server->ov_drag_target_ws;
			server->ov_drag_tl = NULL;
			server->ov_dragging = false;
			server->ov_drag_target_ws = 0;
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
			if (!was_dragging) {
				if (dtl->workspace >= 1 && dtl->workspace != server->current_workspace) {
					switch_workspace(server, dtl->workspace);
				}
				if (dtl->mapped) {
					focus_toplevel(dtl);
				}
				set_overview_active(server, false);
				return;
			}
			if (dst_ws >= 1 && dst_ws <= server->num_workspaces) {
				struct wlr_output *out = wlr_output_layout_output_at(
					server->output_layout, server->cursor->x, server->cursor->y);
				struct wlr_box ob = {0};
				struct wlr_box card = {0};
				double scale = 1.0;
				struct {
					struct tiny_toplevel *tl;
					double old_rx;
					double old_ry;
					float old_alpha;
				} ov_snap[64];
				int nov_snap = 0;
				int old_ws = dtl->workspace;

				if (out) {
					wlr_output_layout_get_box(server->output_layout, out, &ob);
					overview_card_box(server, ob.x, ob.y, ob.width, ob.height,
						dst_ws, &card, &scale);

					struct tiny_toplevel *st;
					wl_list_for_each(st, &server->toplevels, link) {
						if (!st->mapped || st->role != TINY_ROLE_WINDOW ||
								st->override_redirect ||
								(st->workspace != old_ws && st->workspace != dst_ws)) {
							continue;
						}
						if (nov_snap >= 64) break;
						double orx, ory;
						float oa = 1.0f;
						if (st == dtl) {
							orx = server->cursor->x - (double)ob.x - server->ov_drag_off_x;
							ory = server->cursor->y - (double)ob.y - server->ov_drag_off_y;
							oa = 0.68f;
						} else {
							struct wlr_box scard = {0};
							double sscale = 1.0;
							overview_card_box(server, ob.x, ob.y, ob.width, ob.height,
								st->workspace, &scard, &sscale);
							double trx = (double)scard.x + ((double)st->scene_tree->node.x - (double)ob.x) * sscale;
							double try_y = (double)scard.y + ((double)st->scene_tree->node.y - (double)ob.y) * sscale;
							if (st->ov_anim_active) {
								double inv = 1.0 - st->ov_anim_t;
								double e = 1.0 - inv * inv * inv;
								orx = st->ov_anim_from_rx + (trx - st->ov_anim_from_rx) * e;
								ory = st->ov_anim_from_ry + (try_y - st->ov_anim_from_ry) * e;
								oa = st->ov_anim_from_alpha + (1.0f - st->ov_anim_from_alpha) * (float)e;
							} else {
								orx = trx;
								ory = try_y;
							}
						}
						ov_snap[nov_snap].tl = st;
						ov_snap[nov_snap].old_rx = orx;
						ov_snap[nov_snap].old_ry = ory;
						ov_snap[nov_snap].old_alpha = oa;
						nov_snap++;
					}
				}
				if (dst_ws != old_ws) {
					dtl->workspace = dst_ws;
					server->ws_last_focus[dst_ws] = dtl;
					if (server->ws_last_focus[old_ws] == dtl) {
						server->ws_last_focus[old_ws] = NULL;
					}
					if (dtl->floating && out && scale > 0.01) {
						dtl->float_x = (int)lround((double)ob.x + (server->cursor->x - server->ov_drag_off_x - (double)card.x) / scale);
						dtl->float_y = (int)lround((double)ob.y + (server->cursor->y - server->ov_drag_off_y - (double)card.y) / scale);
						wlr_scene_node_set_position(&dtl->scene_tree->node, dtl->float_x, dtl->float_y);
					}
					ensure_trailing_workspace(server);
					if (dst_ws == server->current_workspace) {
						wlr_scene_node_set_enabled(&dtl->scene_tree->node, true);
					} else {
						wlr_scene_node_set_enabled(&dtl->scene_tree->node, false);
						layout_noncurrent_workspace(server, dst_ws);
						if (server->focused_toplevel == dtl) {
							struct tiny_toplevel *next = find_adjacent_toplevel(dtl, 1);
							if (!next) next = find_adjacent_toplevel(dtl, -1);
							server->focused_toplevel = next;
							if (!next) {
								wlr_seat_keyboard_notify_clear_focus(server->seat);
							}
						}
					}
					if (old_ws != server->current_workspace) {
						layout_noncurrent_workspace(server, old_ws);
					}
					relayout_tiled(server, false);
					ipc_send_window_list(server);
				} else if (dtl->floating && out && scale > 0.01) {
					dtl->float_x = (int)lround((double)ob.x + (server->cursor->x - server->ov_drag_off_x - (double)card.x) / scale);
					dtl->float_y = (int)lround((double)ob.y + (server->cursor->y - server->ov_drag_off_y - (double)card.y) / scale);
					int dfw = 0, dfh = 0;
					get_toplevel_size(dtl, &dfw, &dfh);
					int dtop = get_top_inset(server);
					if (dtl->float_x > ob.x + ob.width - 48) dtl->float_x = ob.x + ob.width - 48;
					if (dtl->float_x + dfw < ob.x + 48) dtl->float_x = ob.x + 48 - dfw;
					if (dtl->float_y < ob.y + dtop) dtl->float_y = ob.y + dtop;
					if (dtl->float_y > ob.y + ob.height - 48) dtl->float_y = ob.y + ob.height - 48;
					wlr_scene_node_set_position(&dtl->scene_tree->node, dtl->float_x, dtl->float_y);
				} else if (!dtl->floating && !dtl->fullscreen && out && scale > 0.01) {
					int cw = 0, ch = 0;
					get_toplevel_size(dtl, &cw, &ch);
					double drop_cx = (double)ob.x + (server->cursor->x - server->ov_drag_off_x - (double)card.x) / scale + (double)cw * 0.5;
					struct tiny_toplevel *cand, *insert_before = NULL;
					wl_list_for_each(cand, &server->toplevels, link) {
						if (cand == dtl || !cand->mapped || cand->role != TINY_ROLE_WINDOW ||
								cand->override_redirect || cand->floating ||
								cand->fullscreen || cand->workspace != dst_ws) {
							continue;
						}
						int sw = 0, sh = 0;
						get_toplevel_size(cand, &sw, &sh);
						double cand_cx = (double)cand->scene_tree->node.x + (double)sw * 0.5;
						if (drop_cx < cand_cx) {
							insert_before = cand;
							break;
						}
					}
					wl_list_remove(&dtl->link);
					if (insert_before) {
						wl_list_insert(insert_before->link.prev, &dtl->link);
					} else {
						wl_list_insert(server->toplevels.prev, &dtl->link);
					}
					if (dst_ws == server->current_workspace) {
						relayout_tiled(server, false);
					} else {
						layout_noncurrent_workspace(server, dst_ws);
					}
					ipc_send_window_list(server);
				}

				if (out && nov_snap > 0) {
					bool started = false;
					for (int i = 0; i < nov_snap; i++) {
						struct tiny_toplevel *t = ov_snap[i].tl;
						struct wlr_box tcard = {0};
						double tscale = 1.0;
						overview_card_box(server, ob.x, ob.y, ob.width, ob.height,
							t->workspace, &tcard, &tscale);
						double to_rx = (double)tcard.x + ((double)t->scene_tree->node.x - (double)ob.x) * tscale;
						double to_ry = (double)tcard.y + ((double)t->scene_tree->node.y - (double)ob.y) * tscale;
						if (fabs(to_rx - ov_snap[i].old_rx) > 0.5 ||
								fabs(to_ry - ov_snap[i].old_ry) > 0.5 ||
								ov_snap[i].old_alpha < 0.99f) {
							t->ov_anim_active = true;
							t->ov_anim_t = 0.0;
							t->ov_anim_from_rx = ov_snap[i].old_rx;
							t->ov_anim_from_ry = ov_snap[i].old_ry;
							t->ov_anim_from_alpha = ov_snap[i].old_alpha;
							started = true;
						}
					}
					if (started && !server->anim_running) {
						server->ov_last_ts = (struct timespec){0};
					}
				}
			}
			schedule_all_outputs(server);
			return;
		}
	}

	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	uint32_t mods = kb ? wlr_keyboard_get_modifiers(kb) : 0;

	if (event->state == WL_POINTER_BUTTON_STATE_PRESSED) {
		double sx = 0, sy = 0;
		struct wlr_surface *surface = NULL;
		struct tiny_toplevel *tl = desktop_toplevel_at(server,
			server->cursor->x, server->cursor->y, &surface, &sx, &sy);
		if (server->overview_active && tl != server->bar_tl) {
			if (event->button == BTN_LEFT) {
				struct wlr_output *out = wlr_output_layout_output_at(
					server->output_layout, server->cursor->x, server->cursor->y);
				if (out) {
					struct wlr_box ob = {0};
					wlr_output_layout_get_box(server->output_layout, out, &ob);
					int hit_ws = -1;
					struct tiny_toplevel *hit_tl = NULL;
					for (int ws = 1; ws <= server->num_workspaces; ws++) {
						struct wlr_box card = {0};
						double scale = 1.0;
						overview_card_box(server, ob.x, ob.y, ob.width, ob.height,
							ws, &card, &scale);
						if (server->cursor->y >= card.y &&
								server->cursor->y < card.y + card.height) {
							double wx = (double)ob.x + (server->cursor->x - (double)card.x) / scale;
							double wy = (double)ob.y + (server->cursor->y - (double)card.y) / scale;
							struct tiny_toplevel *cand;
							for (int pass_float = 1; pass_float >= 0 && !hit_tl; pass_float--) {
								wl_list_for_each_reverse(cand, &server->toplevels, link) {
									if (!cand->mapped || cand->role != TINY_ROLE_WINDOW ||
											cand->override_redirect || cand->workspace != ws) {
										continue;
									}
									if ((cand->floating ? 1 : 0) != pass_float) continue;
									int cw = 0, ch = 0;
									get_toplevel_size(cand, &cw, &ch);
									int cx = cand->scene_tree->node.x;
									int cy = cand->scene_tree->node.y;
									if (wx >= cx && wx < cx + cw && wy >= cy && wy < cy + ch) {
										hit_tl = cand;
										break;
									}
								}
							}
							if (hit_tl) {
								struct wlr_box hcard = {0};
								double hscale = 1.0;
								overview_card_box(server, ob.x, ob.y, ob.width, ob.height,
									ws, &hcard, &hscale);
								double rx = (double)hcard.x + ((double)hit_tl->scene_tree->node.x - (double)ob.x) * hscale;
								double ry = (double)hcard.y + ((double)hit_tl->scene_tree->node.y - (double)ob.y) * hscale;
								if (hit_tl->ov_anim_active) {
									double inv = 1.0 - hit_tl->ov_anim_t;
									double e = 1.0 - inv * inv * inv;
									rx = hit_tl->ov_anim_from_rx + (rx - hit_tl->ov_anim_from_rx) * e;
									ry = hit_tl->ov_anim_from_ry + (ry - hit_tl->ov_anim_from_ry) * e;
									hit_tl->ov_anim_active = false;
								}
								server->ov_drag_tl = hit_tl;
								server->ov_dragging = false;
								server->ov_drag_start_x = server->cursor->x;
								server->ov_drag_start_y = server->cursor->y;
								server->ov_drag_off_x = server->cursor->x - rx;
								server->ov_drag_off_y = server->cursor->y - ry;
								server->ov_drag_target_ws = ws;
								return;
							}
							if (server->cursor->x >= card.x &&
									server->cursor->x < card.x + card.width) {
								hit_ws = ws;
								break;
							}
						}
					}
					if (hit_ws >= 1) {
						if (hit_ws != server->current_workspace) {
							switch_workspace(server, hit_ws);
						}
					}
				}
				set_overview_active(server, false);
			}
			return;
		}
		if (server->launcher_tl && tl != server->launcher_tl && tl != server->bar_tl) {
			ipc_send_str(server, "HIDE_LAUNCHER\n");
		}
		if (server->menu_tl && tl != server->menu_tl) {
			ipc_send_str(server, "HIDE_MENU\n");
		}
		if (server->draw_tl && tl != server->draw_tl) {
			ipc_send_str(server, "HIDE_DRAW\n");
		}
		if (!server->overview_active && event->button == BTN_LEFT && !(mods & server->mod_mask)) {
			uint32_t redges = 0;
			struct tiny_toplevel *rtl = find_floating_resize_edge(server,
				server->cursor->x, server->cursor->y, &redges);
			if (rtl) {
				focus_toplevel(rtl);
				begin_interactive(rtl, TINY_CURSOR_RESIZE, redges, false);
				return;
			}
		}
		if (!tl && event->button == BTN_RIGHT && !(mods & server->mod_mask)) {
			struct wlr_box out_box = {0};
			wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
			int top_inset = get_top_inset(server);
			int rx = (int)lround(server->cursor->x - out_box.x);
			int ry = (int)lround(server->cursor->y - out_box.y - top_inset);
			if (rx < 0) rx = 0;
			if (ry < 0) ry = 0;
			ipc_send_output_state(server);
			char msg[64];
			snprintf(msg, sizeof(msg), "DESKTOP_MENU %d %d\n", rx, ry);
			ipc_send_str(server, msg);
			return;
		}
		if (tl) {
			if (tl->role == TINY_ROLE_WINDOW && !tl->override_redirect) {
				focus_toplevel(tl);
				if (mods & server->mod_mask) {
					if (event->button == BTN_LEFT) {
						begin_interactive(tl, TINY_CURSOR_MOVE, 0, false);
						return;
					}
					if (event->button == BTN_RIGHT) {
						begin_interactive(tl, TINY_CURSOR_RESIZE, 0, false);
						return;
					}
				}
			} else if (tl->role == TINY_ROLE_LAUNCHER || tl->role == TINY_ROLE_MENU ||
					tl->role == TINY_ROLE_DRAW || tl->role == TINY_ROLE_HOTKEYS) {
				focus_toplevel(tl);
			}
		}
	}

	wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
}

static void server_cursor_axis(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, cursor_axis);
	struct wlr_pointer_axis_event *event = data;

	if (server->overview_active) {
		double d = event->delta;
		if (d != 0.0) {
			if ((server->ov_wheel_accum > 0.0 && d < 0.0) ||
					(server->ov_wheel_accum < 0.0 && d > 0.0)) {
				server->ov_wheel_accum = 0.0;
			}
			server->ov_wheel_accum += d;
			if (fabs(server->ov_wheel_accum) >= 10.0) {
				int step = (server->ov_wheel_accum > 0.0) ? 1 : -1;
				server->ov_wheel_accum = 0.0;
				int target = server->current_workspace + step;
				if (target >= 1 && target <= server->num_workspaces &&
						target != server->current_workspace) {
					switch_workspace(server, target);
				}
			}
		}
		return;
	}

	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	uint32_t mods = kb ? wlr_keyboard_get_modifiers(kb) : 0;

	if (mods & server->mod_mask) {
		server->scroll_x += (int)(event->delta * 2.0);
		relayout_tiled(server, false);
		return;
	}

	wlr_seat_pointer_notify_axis(server->seat, event->time_msec,
		event->orientation, event->delta, event->delta_discrete,
		event->source, event->relative_direction);
}

static void server_cursor_frame(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_server *server = wl_container_of(listener, server, cursor_frame);
	wlr_seat_pointer_notify_frame(server->seat);
}

static void seat_request_cursor(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, request_cursor);
	struct wlr_seat_pointer_request_set_cursor_event *event = data;
	if (server->seat->pointer_state.focused_client == event->seat_client) {
		wlr_cursor_set_surface(server->cursor, event->surface,
			event->hotspot_x, event->hotspot_y);
	}
}

static void seat_request_set_selection(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, request_set_selection);
	struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(server->seat, event->source, event->serial);
}

static void seat_request_set_primary_selection(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, request_set_primary_selection);
	struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(server->seat, event->source, event->serial);
}

static void drag_icon_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_server *server = wl_container_of(listener, server, drag_icon_destroy);
	wl_list_remove(&server->drag_icon_destroy.link);
	wl_list_init(&server->drag_icon_destroy.link);
	server->active_drag_icon = NULL;
	schedule_all_outputs(server);
}

static void seat_request_start_drag(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, request_start_drag);
	struct wlr_seat_request_start_drag_event *event = data;
	if (wlr_seat_validate_pointer_grab_serial(server->seat, event->origin, event->serial)) {
		wlr_seat_start_pointer_drag(server->seat, event->drag, event->serial);
	} else {
		wlr_data_source_destroy(event->drag->source);
	}
}

static void seat_start_drag(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, start_drag);
	struct wlr_drag *drag = data;
	if (drag && drag->icon) {
		if (server->active_drag_icon) {
			wl_list_remove(&server->drag_icon_destroy.link);
			wl_list_init(&server->drag_icon_destroy.link);
		}
		server->active_drag_icon = drag->icon;
		server->drag_icon_destroy.notify = drag_icon_handle_destroy;
		wl_signal_add(&drag->icon->events.destroy, &server->drag_icon_destroy);
		schedule_all_outputs(server);
	}
}

static void cursor_shape_handle_set(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, request_set_shape);
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *event = data;
	if (event->seat_client == server->seat->pointer_state.focused_client) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
			wlr_cursor_shape_v1_name(event->shape));
	}
}

static void xdg_activation_handle_request(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, request_activate);
	struct wlr_xdg_activation_v1_request_activate_event *event = data;
	struct tiny_toplevel *tl = find_toplevel_by_surface(server, event->surface);
	if (tl && tl->mapped && tl->role == TINY_ROLE_WINDOW) {
		focus_toplevel(tl);
	}
}

static void classify_toplevel_role(struct tiny_toplevel *tl) {
	struct tiny_server *server = tl->server;
	const char *app_id = tl->xdg_toplevel->app_id;
	const char *title = tl->xdg_toplevel->title;

	if (app_id && (strcmp(app_id, "org.tinyniri.shell") == 0 ||
			strcmp(app_id, "tiny-bar") == 0) && title) {
		if (strcmp(title, "__tiny_niri_bar__") == 0) {
			tl->role = TINY_ROLE_BAR;
			server->bar_tl = tl;
			wlr_scene_node_reparent(&tl->scene_tree->node, server->panel_tree);
			return;
		}
		if (strcmp(title, "__tiny_niri_launcher__") == 0 ||
				strcmp(title, "__tiny_niri_island__") == 0) {
			tl->role = TINY_ROLE_LAUNCHER;
			server->launcher_tl = tl;
			wlr_scene_node_reparent(&tl->scene_tree->node, server->panel_tree);
			return;
		}
		if (strcmp(title, "__tiny_niri_menu__") == 0) {
			tl->role = TINY_ROLE_MENU;
			server->menu_tl = tl;
			wlr_scene_node_reparent(&tl->scene_tree->node, server->panel_tree);
			return;
		}
		if (strcmp(title, "__tiny_niri_draw__") == 0) {
			tl->role = TINY_ROLE_DRAW;
			server->draw_tl = tl;
			wlr_scene_node_reparent(&tl->scene_tree->node, server->panel_tree);
			return;
		}
		if (strcmp(title, "__tiny_niri_hotkeys__") == 0) {
			tl->role = TINY_ROLE_HOTKEYS;
			server->hotkeys_tl = tl;
			wlr_scene_node_reparent(&tl->scene_tree->node, server->panel_tree);
			return;
		}
	}
	tl->role = TINY_ROLE_WINDOW;
	if (tl->xdg_toplevel->parent != NULL) {
		tl->floating = true;
	}
}

static void handle_view_map(struct tiny_toplevel *tl) {
	struct tiny_server *server = tl->server;
	tl->mapped = true;

	if (tl->role == TINY_ROLE_BAR) {
		server->bar_tl = tl;
		wlr_scene_node_set_enabled(&tl->scene_tree->node, true);
		relayout_tiled(server, true);
		schedule_all_outputs(server);
		return;
	}
	if (tl->role == TINY_ROLE_LAUNCHER) {
		server->launcher_tl = tl;
		wlr_scene_node_set_enabled(&tl->scene_tree->node, true);
		relayout_tiled(server, false);
		focus_toplevel(tl);
		schedule_all_outputs(server);
		return;
	}
	if (tl->role == TINY_ROLE_DRAW) {
		server->draw_tl = tl;
		wlr_scene_node_set_enabled(&tl->scene_tree->node, true);
		relayout_tiled(server, false);
		schedule_all_outputs(server);
		return;
	}
	if (tl->role == TINY_ROLE_MENU) {
		server->menu_tl = tl;
		wlr_scene_node_set_enabled(&tl->scene_tree->node, true);
		relayout_tiled(server, false);
		focus_toplevel(tl);
		schedule_all_outputs(server);
		return;
	}
	if (tl->role == TINY_ROLE_HOTKEYS) {
		server->hotkeys_tl = tl;
		wlr_scene_node_set_enabled(&tl->scene_tree->node, true);
		relayout_tiled(server, false);
		focus_toplevel(tl);
		schedule_all_outputs(server);
		return;
	}

	if (tl->override_redirect) {
		wlr_scene_node_reparent(&tl->scene_tree->node, server->panel_tree);
		wlr_scene_node_raise_to_top(&tl->scene_tree->node);
		if (tl->type == TINY_VIEW_XWAYLAND && tl->xwayland_surface) {
			wlr_scene_node_set_position(&tl->scene_tree->node,
				tl->xwayland_surface->x, tl->xwayland_surface->y);
		}
		schedule_all_outputs(server);
		return;
	}

	tl->workspace = server->current_workspace;
	wlr_scene_node_set_enabled(&tl->scene_tree->node, true);

	if (tl->floating) {
		struct wlr_box out_box = {0};
		wlr_output_layout_get_box(server->output_layout, NULL, &out_box);
		int top_inset = get_top_inset(server);
		int w = 0, h = 0;
		get_toplevel_size(tl, &w, &h);
		if (w <= 0) {
			w = (out_box.width > 0) ? (int)(out_box.width * 0.5) : 520;
		}
		if (h <= 0) {
			h = (out_box.height > 0) ? (int)((out_box.height - top_inset) * 0.6) : 420;
		}
		tl->saved_w = w;
		tl->saved_h = h;
		tl->float_x = out_box.x + (out_box.width - w) / 2;
		tl->float_y = out_box.y + top_inset + (out_box.height - top_inset - h) / 2;
		wlr_scene_node_reparent(&tl->scene_tree->node, server->float_tree);
		wlr_scene_node_set_position(&tl->scene_tree->node, tl->float_x, tl->float_y);
		view_set_geometry(tl, tl->float_x, tl->float_y, w, h);
	}

	if (server->focused_toplevel && !wl_list_empty(&server->focused_toplevel->link)) {
		wl_list_insert(&server->focused_toplevel->link, &tl->link);
	} else {
		wl_list_insert(server->toplevels.prev, &tl->link);
	}
	ensure_trailing_workspace(server);
	if (tl->role == TINY_ROLE_WINDOW && !tl->override_redirect) {
		tl->open_anim = true;
		tl->open_t = 0.0;
	}
	focus_toplevel(tl);
}

static void clear_close_anim(struct tiny_server *server) {
	if (!server) return;
	if (server->close_tex) {
		wlr_texture_destroy(server->close_tex);
		server->close_tex = NULL;
	}
	server->close_anim_active = false;
	server->close_has_blur = false;
}

static void capture_close_snapshot(struct tiny_server *server, struct tiny_toplevel *tl) {
	if (!server || !server->renderer || !tl) return;
	struct wlr_surface *surf = view_surface(tl);
	if (!surf) return;
	struct wlr_texture *src_tex = wlr_surface_get_texture(surf);
	if (!src_tex || src_tex->width == 0 || src_tex->height == 0) return;

	int tw = (int)src_tex->width;
	int th = (int)src_tex->height;
	if (tw > 8192 || th > 8192) return;

	size_t stride = (size_t)tw * 4;
	uint8_t *pixels = malloc(stride * (size_t)th);
	if (!pixels) return;

	struct wlr_texture_read_pixels_options ropts = {
		.data = pixels,
		.format = DRM_FORMAT_ARGB8888,
		.stride = (uint32_t)stride,
	};
	if (!wlr_texture_read_pixels(src_tex, &ropts)) {
		free(pixels);
		return;
	}

	const char *aid = (tl->type == TINY_VIEW_XDG && tl->xdg_toplevel)
		? tl->xdg_toplevel->app_id
		: (tl->xwayland_surface ? tl->xwayland_surface->class : NULL);
	bool is_blur_app = (aid && (strstr(aid, "kitty") || strstr(aid, "Alacritty") ||
		strstr(aid, "alacritty") || strstr(aid, "org.tinyniri.files")));

	pixman_box32_t full_box = { 0, 0, surf->current.width, surf->current.height };
	bool is_opaque = !is_blur_app &&
		(pixman_region32_contains_rectangle(&surf->opaque_region, &full_box) == PIXMAN_REGION_IN);

	if (!is_opaque && !is_blur_app) {
		/* Fallback check: if client used XRGB with 0 alpha bytes, make snapshot opaque */
		bool any_alpha = false;
		int step_y = (th > 16) ? (th / 16) : 1;
		int step_x = (tw > 16) ? (tw / 16) : 1;
		for (int y = 0; y < th && !any_alpha; y += step_y) {
			const uint32_t *row = (const uint32_t *)(pixels + (size_t)y * stride);
			for (int x = 0; x < tw; x += step_x) {
				if ((row[x] & 0xFF000000u) != 0) {
					any_alpha = true;
					break;
				}
			}
		}
		if (!any_alpha) {
			is_opaque = true;
		}
	}
	if (is_opaque) {
		for (int y = 0; y < th; y++) {
			uint32_t *row = (uint32_t *)(pixels + (size_t)y * stride);
			for (int x = 0; x < tw; x++) {
				row[x] |= 0xFF000000u;
			}
		}
	}

	struct wlr_texture *snap = wlr_texture_from_pixels(server->renderer,
		DRM_FORMAT_ARGB8888, (uint32_t)stride, (uint32_t)tw, (uint32_t)th, pixels);
	free(pixels);
	if (!snap) return;

	int sw = (surf->current.width > 0) ? surf->current.width : tw;
	int sh = (surf->current.height > 0) ? surf->current.height : th;
	double gx = 0.0, gy = 0.0, gw = (double)sw, gh = (double)sh;
	if (tl->type == TINY_VIEW_XDG && tl->xdg_toplevel) {
		struct wlr_box geo = tl->xdg_toplevel->base->geometry;
		if (geo.width > 0 && geo.height > 0) {
			gx = (double)geo.x;
			gy = (double)geo.y;
			gw = (double)geo.width;
			gh = (double)geo.height;
		}
	}
	double sx_scale = (double)tw / (double)sw;
	double sy_scale = (double)th / (double)sh;
	double src_x = fmax(0.0, fmin((double)tw - 1.0, gx * sx_scale));
	double src_y = fmax(0.0, fmin((double)th - 1.0, gy * sy_scale));
	double src_w = fmax(1.0, fmin((double)tw - src_x, gw * sx_scale));
	double src_h = fmax(1.0, fmin((double)th - src_y, gh * sy_scale));

	server->close_tex = snap;
	server->close_src_x = src_x;
	server->close_src_y = src_y;
	server->close_src_w = src_w;
	server->close_src_h = src_h;
	server->close_transform = surf->current.transform;
	server->close_has_blur = is_blur_app;
}

static void handle_view_unmap(struct tiny_toplevel *tl) {
	struct tiny_server *server = tl->server;
	int gw = tl->last_w, gh = tl->last_h;
	if (tl->mapped &&
			tl->role == TINY_ROLE_WINDOW && !tl->override_redirect && !tl->fullscreen &&
			tl->workspace == tl->server->current_workspace &&
			gw > 0 && gh > 0 && tl->scene_tree) {
		clear_close_anim(server);
		capture_close_snapshot(server, tl);
		server->close_anim_active = true;
		server->close_x = (int)lround(tl->anim_active ? tl->anim_pos_x : (double)tl->scene_tree->node.x);
		server->close_y = (int)lround(tl->anim_active ? tl->anim_pos_y : (double)tl->scene_tree->node.y);
		server->close_w = gw;
		server->close_h = gh;
		server->close_t = 0.0;
		server->close_was_focused = (tl == server->focused_toplevel);
		schedule_all_outputs(server);
	}
	tl->mapped = false;

	if (tl == server->grabbed_toplevel) {
		reset_cursor_mode(server);
	}
	if (tl == server->ov_drag_tl) {
		server->ov_drag_tl = NULL;
		server->ov_dragging = false;
		server->ov_drag_target_ws = 0;
	}
	if (tl == server->drop_target_tl) {
		server->drop_target_tl = NULL;
		server->drop_preview_active = false;
		server->drop_mode = 0;
	}
	if (tl == server->focus_glide_target) {
		server->focus_glide_target = NULL;
		server->focus_glide_active = false;
	}

	if (tl->role == TINY_ROLE_BAR) {
		if (server->bar_tl == tl) {
			server->bar_tl = NULL;
			if (!server->shutting_down) {
				schedule_bar_respawn(server);
			}
		}
		relayout_tiled(server, true);
		return;
	}
	if (tl->role == TINY_ROLE_LAUNCHER) {
		if (server->launcher_tl == tl) {
			server->launcher_tl = NULL;
		}
		restore_window_focus(server);
		return;
	}
	if (tl->role == TINY_ROLE_MENU) {
		if (server->menu_tl == tl) {
			server->menu_tl = NULL;
		}
		restore_window_focus(server);
		return;
	}
	if (tl->role == TINY_ROLE_DRAW) {
		if (server->draw_tl == tl) {
			server->draw_tl = NULL;
		}
		return;
	}
	if (tl->role == TINY_ROLE_HOTKEYS) {
		if (server->hotkeys_tl == tl) {
			server->hotkeys_tl = NULL;
		}
		restore_window_focus(server);
		return;
	}
	if (tl->override_redirect) {
		schedule_all_outputs(server);
		return;
	}

	struct tiny_toplevel *next_focus = NULL;
	if (tl == server->focused_toplevel) {
		next_focus = find_adjacent_toplevel(tl, 1);
		if (!next_focus) {
			next_focus = find_adjacent_toplevel(tl, -1);
		}
		server->focused_toplevel = NULL;
	}
	for (int i = 1; i <= MAX_WORKSPACES; i++) {
		if (server->ws_last_focus[i] == tl) {
			server->ws_last_focus[i] = NULL;
		}
	}

	if (!wl_list_empty(&tl->link)) {
		wl_list_remove(&tl->link);
		wl_list_init(&tl->link);
	}

	update_toplevel_borders(tl);
	if (next_focus) {
		focus_toplevel(next_focus);
	} else {
		relayout_tiled(server, true);
		ipc_send_window_list(server);
	}
}

static void xdg_toplevel_map(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, map);
	handle_view_map(tl);
}

static void xdg_toplevel_unmap(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, unmap);
	handle_view_unmap(tl);
}

static void xdg_toplevel_commit(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, commit);

	if (tl->xdg_toplevel->base->initial_commit) {
		classify_toplevel_role(tl);
		struct wlr_box out_box = {0};
		wlr_output_layout_get_box(tl->server->output_layout, NULL, &out_box);
		if (tl->role == TINY_ROLE_BAR) {
			int bw = (out_box.width > 2 * BAR_MARGIN_X) ? (out_box.width - 2 * BAR_MARGIN_X) : 1200;
			view_set_geometry(tl, out_box.x + BAR_MARGIN_X, out_box.y + BAR_TOP, bw, BAR_HEIGHT);
		} else if (tl->role == TINY_ROLE_LAUNCHER || tl->role == TINY_ROLE_MENU ||
				tl->role == TINY_ROLE_DRAW || tl->role == TINY_ROLE_HOTKEYS) {
			int top_inset = get_top_inset(tl->server);
			int ow = (out_box.width > 0) ? out_box.width : 1280;
			int oh = (out_box.height > top_inset + 200) ? (out_box.height - top_inset) : 640;
			view_set_geometry(tl, out_box.x, out_box.y + top_inset, ow, oh);
		} else if (out_box.width > 0 && out_box.height > 0 && !tl->floating) {
			int top_inset = get_top_inset(tl->server);
			int avail_w = out_box.width - 2 * STRIP_GAP;
			int avail_h = out_box.height - top_inset - 2 * STRIP_GAP;
			view_set_geometry(tl, 0, 0, compute_tiled_width(tl, avail_w), avail_h);
		} else {
			wlr_xdg_toplevel_set_size(tl->xdg_toplevel, 0, 0);
		}
		return;
	}

	if (tl->mapped) {
		if (tl->floating) {
			get_toplevel_size(tl, &tl->saved_w, &tl->saved_h);
		}
		update_toplevel_borders(tl);
		if (tl->role != TINY_ROLE_WINDOW) {
			schedule_all_outputs(tl->server);
		}
	}
}

static void xdg_toplevel_set_title(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, set_title);
	if (tl->role == TINY_ROLE_WINDOW && tl->mapped) {
		ipc_send_window_list(tl->server);
	}
}

static void xdg_toplevel_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, destroy);
	struct tiny_server *server = tl->server;

	wl_list_remove(&tl->map.link);
	wl_list_remove(&tl->unmap.link);
	wl_list_remove(&tl->commit.link);
	wl_list_remove(&tl->destroy.link);
	wl_list_remove(&tl->set_title.link);
	wl_list_remove(&tl->request_move.link);
	wl_list_remove(&tl->request_resize.link);
	wl_list_remove(&tl->request_maximize.link);
	wl_list_remove(&tl->request_fullscreen.link);

	if (tl == server->bar_tl) {
		server->bar_tl = NULL;
		if (!server->shutting_down) {
			schedule_bar_respawn(server);
		}
	}
	if (tl == server->launcher_tl) {
		server->launcher_tl = NULL;
	}
	if (tl == server->menu_tl) {
		server->menu_tl = NULL;
	}
	if (tl == server->draw_tl) {
		server->draw_tl = NULL;
	}
	if (tl == server->focused_toplevel) {
		server->focused_toplevel = NULL;
	}
	if (tl == server->grabbed_toplevel) {
		reset_cursor_mode(server);
	}
	if (tl == server->ov_drag_tl) {
		server->ov_drag_tl = NULL;
		server->ov_dragging = false;
		server->ov_drag_target_ws = 0;
	}
	if (tl == server->drop_target_tl) {
		server->drop_target_tl = NULL;
		server->drop_preview_active = false;
		server->drop_mode = 0;
	}
	for (int i = 1; i <= MAX_WORKSPACES; i++) {
		if (server->ws_last_focus[i] == tl) {
			server->ws_last_focus[i] = NULL;
		}
	}
	if (!wl_list_empty(&tl->link)) {
		wl_list_remove(&tl->link);
	}
	if (tl->scene_tree) {
		wlr_scene_node_destroy(&tl->scene_tree->node);
	}
	free(tl);
}

static void xdg_toplevel_request_move(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_move);
	begin_interactive(tl, TINY_CURSOR_MOVE, 0, true);
}

static void xdg_toplevel_request_resize(struct wl_listener *listener, void *data) {
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_resize);
	struct wlr_xdg_toplevel_resize_event *event = data;
	begin_interactive(tl, TINY_CURSOR_RESIZE, event->edges, true);
}

static void xdg_toplevel_request_maximize(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_maximize);
	if (tl->xdg_toplevel->base->initialized) {
		if (!tl->floating && !tl->fullscreen && tl->role == TINY_ROLE_WINDOW) {
			tl->maximized = tl->xdg_toplevel->requested.maximized;
			view_set_maximized(tl, tl->maximized);
			relayout_tiled(tl->server, true);
		} else {
			wlr_xdg_surface_schedule_configure(tl->xdg_toplevel->base);
		}
	}
}

static void xdg_toplevel_request_fullscreen(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_fullscreen);
	if (tl->xdg_toplevel->base->initialized) {
		if (tl->fullscreen != tl->xdg_toplevel->requested.fullscreen) {
			toggle_fullscreen(tl);
		} else {
			wlr_xdg_surface_schedule_configure(tl->xdg_toplevel->base);
		}
	}
}

static void server_new_xdg_toplevel(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_xdg_toplevel);
	struct wlr_xdg_toplevel *xdg_toplevel = data;

	struct tiny_toplevel *tl = calloc(1, sizeof(*tl));
	tl->server = server;
	tl->type = TINY_VIEW_XDG;
	tl->xdg_toplevel = xdg_toplevel;
	tl->width_ratio = 0.5;
	tl->id = ++server->next_toplevel_id;
	tl->role = TINY_ROLE_WINDOW;
	wl_list_init(&tl->link);

	tl->scene_tree = wlr_scene_tree_create(server->tiled_tree);
	tl->scene_tree->node.data = tl;
	xdg_toplevel->base->data = tl->scene_tree;

	for (int i = 0; i < 4; i++) {
		tl->borders[i] = wlr_scene_rect_create(tl->scene_tree, 0, 0, COLOR_INACTIVE);
		wlr_scene_node_set_enabled(&tl->borders[i]->node, false);
	}
	wlr_scene_xdg_surface_create(tl->scene_tree, xdg_toplevel->base);

	tl->map.notify = xdg_toplevel_map;
	wl_signal_add(&xdg_toplevel->base->surface->events.map, &tl->map);
	tl->unmap.notify = xdg_toplevel_unmap;
	wl_signal_add(&xdg_toplevel->base->surface->events.unmap, &tl->unmap);
	tl->commit.notify = xdg_toplevel_commit;
	wl_signal_add(&xdg_toplevel->base->surface->events.commit, &tl->commit);
	tl->destroy.notify = xdg_toplevel_destroy;
	wl_signal_add(&xdg_toplevel->events.destroy, &tl->destroy);
	tl->set_title.notify = xdg_toplevel_set_title;
	wl_signal_add(&xdg_toplevel->events.set_title, &tl->set_title);
	tl->request_move.notify = xdg_toplevel_request_move;
	wl_signal_add(&xdg_toplevel->events.request_move, &tl->request_move);
	tl->request_resize.notify = xdg_toplevel_request_resize;
	wl_signal_add(&xdg_toplevel->events.request_resize, &tl->request_resize);
	tl->request_maximize.notify = xdg_toplevel_request_maximize;
	wl_signal_add(&xdg_toplevel->events.request_maximize, &tl->request_maximize);
	tl->request_fullscreen.notify = xdg_toplevel_request_fullscreen;
	wl_signal_add(&xdg_toplevel->events.request_fullscreen, &tl->request_fullscreen);
}

static struct wlr_scene_tree *find_popup_parent_tree(struct tiny_server *server,
		struct wlr_surface *parent_surf) {
	struct wlr_surface *cur = parent_surf;
	while (cur) {
		struct wlr_xdg_surface *xdg = wlr_xdg_surface_try_from_wlr_surface(cur);
		if (xdg && xdg->data) {
			return xdg->data;
		}
		struct wlr_subsurface *sub = wlr_subsurface_try_from_wlr_surface(cur);
		if (!sub) {
			break;
		}
		cur = sub->parent;
	}
	return server->panel_tree;
}

static void xdg_popup_commit(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_popup *popup = wl_container_of(listener, popup, commit);
	if (popup->xdg_popup->base->initial_commit) {
		struct wlr_box out_box = {0};
		wlr_output_layout_get_box(popup->server->output_layout, NULL, &out_box);
		if (out_box.width > 0 && out_box.height > 0 && popup->xdg_popup->parent) {
			struct wlr_scene_tree *ptree = popup->xdg_popup->base->data;
			int lx = 0, ly = 0;
			if (ptree && ptree->node.parent &&
					wlr_scene_node_coords(&ptree->node.parent->node, &lx, &ly)) {
				struct wlr_box local_box = {
					.x = out_box.x - lx,
					.y = out_box.y - ly,
					.width = out_box.width,
					.height = out_box.height,
				};
				wlr_xdg_popup_unconstrain_from_box(popup->xdg_popup, &local_box);
			}
		}
		wlr_xdg_surface_schedule_configure(popup->xdg_popup->base);
	}
}

static void xdg_popup_reposition(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_popup *popup = wl_container_of(listener, popup, reposition);
	struct wlr_box out_box = {0};
	wlr_output_layout_get_box(popup->server->output_layout, NULL, &out_box);
	if (out_box.width > 0 && out_box.height > 0 && popup->xdg_popup->parent) {
		struct wlr_scene_tree *ptree = popup->xdg_popup->base->data;
		int lx = 0, ly = 0;
		if (ptree && ptree->node.parent &&
				wlr_scene_node_coords(&ptree->node.parent->node, &lx, &ly)) {
			struct wlr_box local_box = {
				.x = out_box.x - lx,
				.y = out_box.y - ly,
				.width = out_box.width,
				.height = out_box.height,
			};
			wlr_xdg_popup_unconstrain_from_box(popup->xdg_popup, &local_box);
		}
	}
	wlr_xdg_surface_schedule_configure(popup->xdg_popup->base);
}

static void xdg_popup_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_popup *popup = wl_container_of(listener, popup, destroy);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->reposition.link);
	wl_list_remove(&popup->destroy.link);
	free(popup);
}

static void server_new_xdg_popup(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_xdg_popup);
	struct wlr_xdg_popup *xdg_popup = data;

	struct wlr_scene_tree *parent_tree = find_popup_parent_tree(server, xdg_popup->parent);
	xdg_popup->base->data = wlr_scene_xdg_surface_create(parent_tree, xdg_popup->base);

	struct tiny_popup *popup = calloc(1, sizeof(*popup));
	popup->server = server;
	popup->xdg_popup = xdg_popup;
	popup->commit.notify = xdg_popup_commit;
	wl_signal_add(&xdg_popup->base->surface->events.commit, &popup->commit);
	popup->reposition.notify = xdg_popup_reposition;
	wl_signal_add(&xdg_popup->events.reposition, &popup->reposition);
	popup->destroy.notify = xdg_popup_destroy;
	wl_signal_add(&xdg_popup->events.destroy, &popup->destroy);
}

/* --- Xwayland support --- */

static void xwayland_surface_map(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, map);
	handle_view_map(tl);
}

static void xwayland_surface_unmap(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, unmap);
	handle_view_unmap(tl);
}

static void xwayland_surface_commit(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, commit);
	if (tl->mapped) {
		if (tl->floating) {
			get_toplevel_size(tl, &tl->saved_w, &tl->saved_h);
		}
		update_toplevel_borders(tl);
		if (tl->override_redirect) {
			schedule_all_outputs(tl->server);
		}
	}
}

static void xwayland_surface_associate(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, associate);
	struct wlr_xwayland_surface *xs = tl->xwayland_surface;
	if (!xs || !xs->surface || tl->associated) {
		return;
	}
	tl->xwayland_scene = wlr_scene_subsurface_tree_create(tl->scene_tree, xs->surface);
	tl->associated = true;

	tl->map.notify = xwayland_surface_map;
	wl_signal_add(&xs->surface->events.map, &tl->map);
	tl->unmap.notify = xwayland_surface_unmap;
	wl_signal_add(&xs->surface->events.unmap, &tl->unmap);
	tl->commit.notify = xwayland_surface_commit;
	wl_signal_add(&xs->surface->events.commit, &tl->commit);
}

static void xwayland_surface_dissociate(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, dissociate);
	if (!tl->associated) {
		return;
	}
	if (tl->mapped) {
		handle_view_unmap(tl);
	}
	wl_list_remove(&tl->map.link);
	wl_list_remove(&tl->unmap.link);
	wl_list_remove(&tl->commit.link);
	tl->associated = false;
	if (tl->xwayland_scene) {
		wlr_scene_node_destroy(&tl->xwayland_scene->node);
		tl->xwayland_scene = NULL;
	}
}

static void xwayland_surface_request_configure(struct wl_listener *listener, void *data) {
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_configure);
	struct wlr_xwayland_surface_configure_event *ev = data;
	struct wlr_xwayland_surface *xs = tl->xwayland_surface;

	if (tl->override_redirect || tl->floating) {
		if (tl->server->grabbed_toplevel == tl &&
				tl->server->cursor_mode != TINY_CURSOR_PASSTHROUGH) {
			return;
		}
		wlr_xwayland_surface_configure(xs, ev->x, ev->y, ev->width, ev->height);
		tl->cfg_x = ev->x;
		tl->cfg_y = ev->y;
		tl->cfg_w = ev->width;
		tl->cfg_h = ev->height;
		tl->float_x = ev->x;
		tl->float_y = ev->y;
		if (tl->mapped) {
			wlr_scene_node_set_position(&tl->scene_tree->node, ev->x, ev->y);
		}
	} else {
		/* Keep tiled size if already mapped, else grant initial hint */
		int w = (tl->cfg_w > 0) ? tl->cfg_w : ev->width;
		int h = (tl->cfg_h > 0) ? tl->cfg_h : ev->height;
		int x = tl->mapped ? (tl->x - tl->server->scroll_x) : ev->x;
		int y = tl->mapped ? tl->y : ev->y;
		wlr_xwayland_surface_configure(xs, (int16_t)x, (int16_t)y,
			(uint16_t)w, (uint16_t)h);
	}
}

static void xwayland_surface_request_activate(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_activate);
	if (tl->mapped && !tl->override_redirect) {
		focus_toplevel(tl);
	}
}

static void xwayland_surface_request_move(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_move);
	begin_interactive(tl, TINY_CURSOR_MOVE, 0, true);
}

static void xwayland_surface_request_resize(struct wl_listener *listener, void *data) {
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_resize);
	struct wlr_xwayland_resize_event *ev = data;
	begin_interactive(tl, TINY_CURSOR_RESIZE, ev->edges, true);
}

static void xwayland_surface_request_maximize(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_maximize);
	if (!tl->floating && !tl->fullscreen && !tl->override_redirect) {
		tl->maximized = !tl->maximized;
		view_set_maximized(tl, tl->maximized);
		relayout_tiled(tl->server, true);
	}
}

static void xwayland_surface_request_fullscreen(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, request_fullscreen);
	if (tl->fullscreen != tl->xwayland_surface->fullscreen) {
		toggle_fullscreen(tl);
	}
}

static void xwayland_surface_set_title(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, set_title);
	if (tl->mapped && !tl->override_redirect) {
		ipc_send_window_list(tl->server);
	}
}

static void xwayland_surface_set_or(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, set_override_redirect);
	tl->override_redirect = tl->xwayland_surface->override_redirect;
	if (tl->override_redirect) {
		tl->floating = true;
		if (tl->scene_tree && tl->server->panel_tree) {
			wlr_scene_node_reparent(&tl->scene_tree->node, tl->server->panel_tree);
			wlr_scene_node_raise_to_top(&tl->scene_tree->node);
		}
	}
}

static void xwayland_surface_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_toplevel *tl = wl_container_of(listener, tl, destroy);
	struct tiny_server *server = tl->server;

	if (tl->associated) {
		wl_list_remove(&tl->map.link);
		wl_list_remove(&tl->unmap.link);
		wl_list_remove(&tl->commit.link);
		tl->associated = false;
	}
	wl_list_remove(&tl->associate.link);
	wl_list_remove(&tl->dissociate.link);
	wl_list_remove(&tl->destroy.link);
	wl_list_remove(&tl->request_configure.link);
	wl_list_remove(&tl->request_activate.link);
	wl_list_remove(&tl->request_move.link);
	wl_list_remove(&tl->request_resize.link);
	wl_list_remove(&tl->request_maximize.link);
	wl_list_remove(&tl->request_fullscreen.link);
	wl_list_remove(&tl->set_title.link);
	wl_list_remove(&tl->set_override_redirect.link);

	if (tl == server->focused_toplevel) {
		server->focused_toplevel = NULL;
	}
	if (tl == server->grabbed_toplevel) {
		reset_cursor_mode(server);
	}
	if (tl == server->ov_drag_tl) {
		server->ov_drag_tl = NULL;
		server->ov_dragging = false;
		server->ov_drag_target_ws = 0;
	}
	if (tl == server->drop_target_tl) {
		server->drop_target_tl = NULL;
		server->drop_preview_active = false;
		server->drop_mode = 0;
	}
	for (int i = 1; i <= MAX_WORKSPACES; i++) {
		if (server->ws_last_focus[i] == tl) {
			server->ws_last_focus[i] = NULL;
		}
	}
	if (tl == server->grabbed_toplevel) {
		reset_cursor_mode(server);
	}
	if (tl == server->ov_drag_tl) {
		server->ov_drag_tl = NULL;
		server->ov_dragging = false;
		server->ov_drag_target_ws = 0;
	}
	if (tl == server->drop_target_tl) {
		server->drop_target_tl = NULL;
		server->drop_preview_active = false;
		server->drop_mode = 0;
	}
	if (!wl_list_empty(&tl->link)) {
		wl_list_remove(&tl->link);
	}
	if (tl->scene_tree) {
		wlr_scene_node_destroy(&tl->scene_tree->node);
	}
	free(tl);
}

static bool is_xwayland_floating(struct wlr_xwayland_surface *xs) {
	if (xs->override_redirect || xs->parent != NULL || xs->modal) {
		return true;
	}
	return wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DIALOG) ||
		wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_UTILITY) ||
		wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_SPLASH) ||
		wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_TOOLTIP) ||
		wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_POPUP_MENU) ||
		wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_DROPDOWN_MENU) ||
		wlr_xwayland_surface_has_window_type(xs, WLR_XWAYLAND_NET_WM_WINDOW_TYPE_NOTIFICATION);
}

static void server_new_xwayland_surface(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_xwayland_surface);
	struct wlr_xwayland_surface *xs = data;

	struct tiny_toplevel *tl = calloc(1, sizeof(*tl));
	tl->server = server;
	tl->type = TINY_VIEW_XWAYLAND;
	tl->xwayland_surface = xs;
	tl->role = TINY_ROLE_WINDOW;
	tl->override_redirect = xs->override_redirect;
	tl->floating = is_xwayland_floating(xs);
	tl->width_ratio = 0.5;
	tl->id = ++server->next_toplevel_id;
	wl_list_init(&tl->link);

	tl->scene_tree = wlr_scene_tree_create(
		tl->override_redirect ? server->panel_tree :
		(tl->floating ? server->float_tree : server->tiled_tree));
	tl->scene_tree->node.data = tl;

	for (int i = 0; i < 4; i++) {
		tl->borders[i] = wlr_scene_rect_create(tl->scene_tree, 0, 0, COLOR_INACTIVE);
		wlr_scene_node_set_enabled(&tl->borders[i]->node, false);
	}

	tl->associate.notify = xwayland_surface_associate;
	wl_signal_add(&xs->events.associate, &tl->associate);
	tl->dissociate.notify = xwayland_surface_dissociate;
	wl_signal_add(&xs->events.dissociate, &tl->dissociate);
	tl->destroy.notify = xwayland_surface_destroy;
	wl_signal_add(&xs->events.destroy, &tl->destroy);
	tl->request_configure.notify = xwayland_surface_request_configure;
	wl_signal_add(&xs->events.request_configure, &tl->request_configure);
	tl->request_activate.notify = xwayland_surface_request_activate;
	wl_signal_add(&xs->events.request_activate, &tl->request_activate);
	tl->request_move.notify = xwayland_surface_request_move;
	wl_signal_add(&xs->events.request_move, &tl->request_move);
	tl->request_resize.notify = xwayland_surface_request_resize;
	wl_signal_add(&xs->events.request_resize, &tl->request_resize);
	tl->request_maximize.notify = xwayland_surface_request_maximize;
	wl_signal_add(&xs->events.request_maximize, &tl->request_maximize);
	tl->request_fullscreen.notify = xwayland_surface_request_fullscreen;
	wl_signal_add(&xs->events.request_fullscreen, &tl->request_fullscreen);
	tl->set_title.notify = xwayland_surface_set_title;
	wl_signal_add(&xs->events.set_title, &tl->set_title);
	tl->set_override_redirect.notify = xwayland_surface_set_or;
	wl_signal_add(&xs->events.set_override_redirect, &tl->set_override_redirect);
}

static void server_xwayland_ready(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_server *server = wl_container_of(listener, server, xwayland_ready);
	wlr_xwayland_set_seat(server->xwayland, server->seat);
}

static void decoration_handle_request_mode(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_decoration *deco = wl_container_of(listener, deco, request_mode);
	if (deco->wlr_decoration->toplevel->base->initialized) {
		wlr_xdg_toplevel_decoration_v1_set_mode(deco->wlr_decoration,
			WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
}

static void decoration_handle_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_decoration *deco = wl_container_of(listener, deco, destroy);
	wl_list_remove(&deco->request_mode.link);
	wl_list_remove(&deco->destroy.link);
	free(deco);
}

static void server_new_toplevel_decoration(struct wl_listener *listener, void *data) {
	(void)listener;
	struct wlr_xdg_toplevel_decoration_v1 *wlr_deco = data;
	struct tiny_decoration *deco = calloc(1, sizeof(*deco));
	deco->wlr_decoration = wlr_deco;

	deco->request_mode.notify = decoration_handle_request_mode;
	wl_signal_add(&wlr_deco->events.request_mode, &deco->request_mode);
	deco->destroy.notify = decoration_handle_destroy;
	wl_signal_add(&wlr_deco->events.destroy, &deco->destroy);
}

static void schedule_all_outputs(struct tiny_server *server) {
	struct tiny_output *out;
	wl_list_for_each(out, &server->outputs, link) {
		wlr_output_schedule_frame(out->wlr_output);
	}
}

static bool apply_output_mode_dims(struct tiny_server *server, struct wlr_output *wo,
		int w, int h, int mhz) {
	if (!wo || w <= 0 || h <= 0) {
		return false;
	}
	/* Clamp output dimensions and refresh rate so UI/buffers stay usable */
	if (w < 800) w = 800;
	if (w > 3840) w = 3840;
	if (h < 600) h = 600;
	if (h > 2160) h = 2160;
	if (mhz > 0) {
		if (mhz < 30000) mhz = 30000;
		if (mhz > 240000) mhz = 240000;
	}
	struct wlr_output_mode *best = NULL;
	int best_diff = 1000000000;
	struct wlr_output_mode *m;
	wl_list_for_each(m, &wo->modes, link) {
		if (m->width == w && m->height == h) {
			if (mhz <= 0) {
				if (!best || m->refresh > best->refresh) {
					best = m;
				}
			} else {
				int diff = abs(m->refresh - mhz);
				if (diff < best_diff) {
					best_diff = diff;
					best = m;
				}
			}
		}
	}

	struct wlr_scene_output *so = (server && server->scene) ?
		wlr_scene_get_scene_output(server->scene, wo) : NULL;

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	if (!wl_list_empty(&wo->modes)) {
		/* On hardware/DRM outputs with EDID modes, never force an arbitrary
		 * custom modeline (e.g. 90Hz on a 60Hz/75Hz panel) that can pass
		 * atomic commit yet leave the physical monitor black-screened. */
		struct wlr_output_mode *chosen = best;
		if (!chosen) {
			chosen = wlr_output_preferred_mode(wo);
		}
		if (!chosen) {
			chosen = wl_container_of(wo->modes.next, chosen, link);
		}
		wlr_output_state_set_mode(&state, chosen);
	} else {
		wlr_output_state_set_custom_mode(&state, w, h, mhz > 0 ? mhz : 0);
	}
	if (so) {
		wlr_damage_ring_add_whole(&so->damage_ring);
		wlr_scene_output_build_state(so, &state, NULL);
	}
	bool ok = wlr_output_test_state(wo, &state) && wlr_output_commit_state(wo, &state);
	if (!ok && best) {
		wlr_output_state_finish(&state);
		wlr_output_state_init(&state);
		wlr_output_state_set_enabled(&state, true);
		wlr_output_state_set_mode(&state, best);
		if (so) {
			wlr_damage_ring_add_whole(&so->damage_ring);
			wlr_scene_output_build_state(so, &state, NULL);
		}
		ok = wlr_output_commit_state(wo, &state);
	}
	wlr_output_state_finish(&state);
	return ok;
}

struct ov_render_ctx {
	struct wlr_render_pass *pass;
	struct tiny_toplevel *tl;
	double card_x;
	double card_y;
	double scale;
	double surf_scale_x;
	double surf_scale_y;
	float alpha;
	bool override_pos;
	double pos_x;
	double pos_y;
	int out_x;
	int out_y;
	const pixman_region32_t *clip;
	const struct timespec *now;
};

static void send_frame_done_iter(struct wlr_surface *surface, int sx, int sy, void *data) {
	(void)sx;
	(void)sy;
	const struct timespec *now = data;
	wlr_surface_send_frame_done(surface, now);
}

static void ov_render_surface_iter(struct wlr_surface *surface, int sx, int sy, void *data) {
	struct ov_render_ctx *ctx = data;
	wlr_surface_send_frame_done(surface, ctx->now);
	struct wlr_texture *tex = wlr_surface_get_texture(surface);
	if (!tex) return;
	int gx = 0, gy = 0;
	if (ctx->tl->type == TINY_VIEW_XDG && ctx->tl->xdg_toplevel) {
		gx = ctx->tl->xdg_toplevel->base->geometry.x;
		gy = ctx->tl->xdg_toplevel->base->geometry.y;
	}
	double ssx = (ctx->surf_scale_x > 0.0) ? ctx->surf_scale_x : 1.0;
	double ssy = (ctx->surf_scale_y > 0.0) ? ctx->surf_scale_y : 1.0;
	int rx, ry;
	if (ctx->override_pos) {
		rx = (int)lround(ctx->pos_x + ((double)sx - (double)gx) * ctx->scale * ssx);
		ry = (int)lround(ctx->pos_y + ((double)sy - (double)gy) * ctx->scale * ssy);
	} else {
		double wx = (double)ctx->tl->scene_tree->node.x - (double)ctx->out_x;
		double wy = (double)ctx->tl->scene_tree->node.y - (double)ctx->out_y;
		rx = (int)lround(ctx->card_x + (wx + ((double)sx - (double)gx) * ssx) * ctx->scale);
		ry = (int)lround(ctx->card_y + (wy + ((double)sy - (double)gy) * ssy) * ctx->scale);
	}
	int rw = (int)lround((double)surface->current.width * ctx->scale * ssx);
	int rh = (int)lround((double)surface->current.height * ctx->scale * ssy);
	if (rw <= 0 || rh <= 0) return;

	float opt_alpha = (ctx->alpha > 0.0f && ctx->alpha < 0.995f) ? ctx->alpha : 1.0f;
	bool unit_scale = (fabs(ctx->scale * ssx - 1.0) < 0.001 &&
		fabs(ctx->scale * ssy - 1.0) < 0.001);
	pixman_box32_t full_box = { 0, 0, surface->current.width, surface->current.height };
	bool is_opaque = (opt_alpha >= 0.995f) && unit_scale &&
		(pixman_region32_contains_rectangle(&surface->opaque_region, &full_box) == PIXMAN_REGION_IN);

	struct wlr_render_texture_options opts = {
		.texture = tex,
		.dst_box = { .x = rx, .y = ry, .width = rw, .height = rh },
		.transform = surface->current.transform,
		.alpha = (opt_alpha < 0.995f) ? &opt_alpha : NULL,
		.filter_mode = unit_scale ? WLR_SCALE_FILTER_NEAREST : WLR_SCALE_FILTER_BILINEAR,
		.blend_mode = is_opaque ? WLR_RENDER_BLEND_MODE_NONE : WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
		.clip = ctx->clip,
	};
	wlr_render_pass_add_texture(ctx->pass, &opts);
}

static cairo_surface_t *buf_to_cairo_surface(struct tiny_server *server, struct wlr_buffer *buf) {
	if (!server || !server->renderer || !buf) return NULL;
	struct wlr_texture *tex = wlr_texture_from_buffer(server->renderer, buf);
	if (!tex) return NULL;

	int w = (int)tex->width;
	int h = (int)tex->height;
	uint32_t stride = (uint32_t)w * 4;
	cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	if (cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(surf);
		wlr_texture_destroy(tex);
		return NULL;
	}
	uint8_t *pixels = cairo_image_surface_get_data(surf);
	int dst_stride = cairo_image_surface_get_stride(surf);

	struct wlr_texture_read_pixels_options opts = {
		.data = pixels,
		.format = DRM_FORMAT_ARGB8888,
		.stride = (uint32_t)dst_stride,
	};
	if (!wlr_texture_read_pixels(tex, &opts)) {
		cairo_surface_destroy(surf);
		wlr_texture_destroy(tex);
		return NULL;
	}
	for (int y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)(pixels + (size_t)y * (size_t)dst_stride);
		for (int x = 0; x < w; x++) {
			row[x] |= 0xFF000000u;
		}
	}
	(void)stride;
	cairo_surface_mark_dirty(surf);
	wlr_texture_destroy(tex);
	return surf;
}

static void save_cairo_surface_png(struct tiny_server *server, cairo_surface_t *surf, const struct wlr_box *crop) {
	if (!surf || cairo_surface_status(surf) != CAIRO_STATUS_SUCCESS) return;
	cairo_surface_flush(surf);
	int w = cairo_image_surface_get_width(surf);
	int h = cairo_image_surface_get_height(surf);
	int stride = cairo_image_surface_get_stride(surf);
	uint8_t *pixels = cairo_image_surface_get_data(surf);
	if (w <= 0 || h <= 0 || !pixels) return;

	int cx = 0, cy = 0, cw = w, ch = h;
	if (crop && crop->width > 4 && crop->height > 4) {
		cx = crop->x < 0 ? 0 : (crop->x >= w ? w - 1 : crop->x);
		cy = crop->y < 0 ? 0 : (crop->y >= h ? h - 1 : crop->y);
		cw = crop->width;
		ch = crop->height;
		if (cx + cw > w) cw = w - cx;
		if (cy + ch > h) ch = h - cy;
		if (cw < 4 || ch < 4) {
			cx = 0; cy = 0; cw = w; ch = h;
		}
	}

	cairo_surface_t *cs = cairo_image_surface_create_for_data(
		pixels + (size_t)cy * (size_t)stride + (size_t)cx * 4,
		CAIRO_FORMAT_ARGB32, cw, ch, stride);

	const char *home = getenv("HOME");
	char dir[512];
	if (home && home[0]) {
		snprintf(dir, sizeof(dir), "%s/Pictures", home);
		mkdir(dir, 0755);
	} else {
		snprintf(dir, sizeof(dir), "/tmp");
	}
	time_t t = time(NULL);
	struct tm tm_now;
	localtime_r(&t, &tm_now);
	char ts[32];
	strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", &tm_now);

	char path[600];
	snprintf(path, sizeof(path), "%s/screenshot_%s.png", dir, ts);
	if (access(path, F_OK) == 0) {
		struct timespec mts;
		clock_gettime(CLOCK_MONOTONIC, &mts);
		snprintf(path, sizeof(path), "%s/screenshot_%s_%03ld.png",
			dir, ts, mts.tv_nsec / 1000000L);
	}

	if (cairo_surface_write_to_png(cs, path) == CAIRO_STATUS_SUCCESS) {
		wlr_log(WLR_INFO, "Saved screenshot: %s", path);
		if (server) {
			char ipc_buf[640];
			snprintf(ipc_buf, sizeof(ipc_buf), "SHOT_CLIPBOARD %s\n", path);
			ipc_send_str(server, ipc_buf);
		}
	} else {
		wlr_log(WLR_ERROR, "Failed to write screenshot: %s", path);
	}
	cairo_surface_destroy(cs);
}

static void save_buffer_screenshot(struct tiny_server *server, struct wlr_buffer *buf,
		const struct wlr_box *crop) {
	cairo_surface_t *surf = buf_to_cairo_surface(server, buf);
	if (!surf) return;
	save_cairo_surface_png(server, surf, crop);
	cairo_surface_destroy(surf);
}

static void build_rounded_clip_r(pixman_region32_t *clip, int wx, int wy, int w, int h, int radius);

static void render_ov_window(struct tiny_server *server, struct wlr_render_pass *pass,
		struct wlr_output *wo, const struct wlr_box *ob, struct tiny_toplevel *tl,
		double px, double py, double scale, float alpha, int clip_y, int clip_h,
		bool focused, const struct timespec *now) {
	struct wlr_surface *surf = view_surface(tl);
	if (!surf) return;
	int cur_w = 0, cur_h = 0;
	get_toplevel_size(tl, &cur_w, &cur_h);
	int rx = (int)lround(px);
	int ry = (int)lround(py);
	int rw = (int)lround((double)cur_w * scale);
	int rh = (int)lround((double)cur_h * scale);
	if (cur_w > 0 && cur_h > 0 && (rx + rw <= 0 || rx >= wo->width)) {
		wlr_surface_for_each_surface(surf, send_frame_done_iter, (void *)now);
		return;
	}
	int ov_r = (int)lround((double)CORNER_R * scale);
	if (ov_r < 2) ov_r = 2;
	bool do_round = !tl->fullscreen && (rw >= 2 * ov_r + 4 && rh >= 2 * ov_r + 4);
	pixman_region32_t win_clip;
	if (do_round) {
		build_rounded_clip_r(&win_clip, rx, ry, rw, rh, ov_r);
		pixman_region32_intersect_rect(&win_clip, &win_clip, 0, clip_y, wo->width, clip_h);
	} else {
		pixman_region32_init_rect(&win_clip, 0, clip_y, wo->width, clip_h);
	}
	struct ov_render_ctx ctx = {
		.pass = pass,
		.tl = tl,
		.scale = scale,
		.alpha = alpha,
		.override_pos = true,
		.pos_x = px,
		.pos_y = py,
		.out_x = ob->x,
		.out_y = ob->y,
		.clip = &win_clip,
		.now = now,
	};
	wlr_surface_for_each_surface(surf, ov_render_surface_iter, &ctx);
	if (!tl->fullscreen && rw > 0 && rh > 0 && do_round) {
		ensure_corner_textures(server);
		float ba = (alpha > 0.0f && alpha < 0.995f) ? fminf(1.0f, alpha + 0.12f) : 1.0f;
		const float *col = focused ? COLOR_ACTIVE : COLOR_INACTIVE;
		struct wlr_render_color brd = { col[0] * ba, col[1] * ba, col[2] * ba, col[3] * ba };
		int b = (int)lround((double)BORDER_PX * scale);
		if (b < 1) b = 1;
		int cs = ov_r + b;
		struct wlr_render_rect_options edges[4] = {
			{ .box = { rx + ov_r, ry - b, rw - 2 * ov_r, b }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { rx + ov_r, ry + rh, rw - 2 * ov_r, b }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { rx - b, ry + ov_r, b, rh - 2 * ov_r }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { rx + rw, ry + ov_r, b, rh - 2 * ov_r }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
		};
		for (int i = 0; i < 4; i++) {
			if (edges[i].box.width > 0 && edges[i].box.height > 0) {
				wlr_render_pass_add_rect(pass, &edges[i]);
			}
		}
		const int cx[4] = { rx - b, rx + rw - ov_r, rx - b, rx + rw - ov_r };
		const int cy[4] = { ry - b, ry - b, ry + rh - ov_r, ry + rh - ov_r };
		int fi = focused ? 1 : 0;
		for (int i = 0; i < 4; i++) {
			if (server->corner_tex[fi][i]) {
				struct wlr_render_texture_options copt = {
					.texture = server->corner_tex[fi][i],
					.dst_box = { cx[i], cy[i], cs, cs },
					.alpha = (ba < 0.995f) ? &ba : NULL,
					.filter_mode = WLR_SCALE_FILTER_BILINEAR,
					.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				};
				wlr_render_pass_add_texture(pass, &copt);
			}
		}
	}
	pixman_region32_fini(&win_clip);
}

static void render_overview_frame(struct tiny_output *output, const struct timespec *now,
		bool still_animating) {
	struct tiny_server *server = output->server;
	struct wlr_output *wo = output->wlr_output;
	struct wlr_box ob = {0};
	wlr_output_layout_get_box(server->output_layout, wo, &ob);
	if (ob.width <= 0 || ob.height <= 0) {
		ob.width = wo->width;
		ob.height = wo->height;
	}
	ensure_overview_textures(server, ob.width, ob.height);

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	struct wlr_render_pass *pass = wlr_output_begin_render_pass(wo, &state, NULL);
	if (!pass) {
		wlr_output_state_finish(&state);
		return;
	}

	double ease = 1.0 - pow(1.0 - server->overview_t, 3.0);
	float alpha_t = (float)ease;

	/* Overview dark backdrop (#1f2023) */
	struct wlr_render_rect_options bg_rect = {
		.box = { .x = 0, .y = 0, .width = wo->width, .height = wo->height },
		.color = { 0.122f, 0.125f, 0.137f, 1.0f },
		.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
	};
	wlr_render_pass_add_rect(pass, &bg_rect);

	for (int ws = 1; ws <= server->num_workspaces; ws++) {
		struct wlr_box card = {0};
		double scale = 1.0;
		overview_card_box(server, 0, 0, ob.width, ob.height, ws, &card, &scale);
		if (card.y + card.height <= 0 || card.y >= wo->height) continue;

		pixman_region32_t card_clip;
		pixman_region32_init_rect(&card_clip, card.x, card.y, card.width, card.height);

		if (server->ov_bg_tex) {
			struct wlr_render_texture_options wp = {
				.texture = server->ov_bg_tex,
				.dst_box = card,
				.filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				.clip = &card_clip,
			};
			wlr_render_pass_add_texture(pass, &wp);
		} else {
			struct wlr_render_rect_options fallback_bg = {
				.box = card,
				.color = { 0.078f, 0.071f, 0.094f, 1.0f },
				.clip = &card_clip,
				.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
			};
			wlr_render_pass_add_rect(pass, &fallback_bg);
		}
		if (server->ov_mask_tex && alpha_t > 0.01f) {
			struct wlr_render_texture_options mk = {
				.texture = server->ov_mask_tex,
				.dst_box = card,
				.alpha = &alpha_t,
				.filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_texture(pass, &mk);
		}
		int ring_ws = (server->ov_dragging && server->ov_drag_target_ws >= 1)
			? server->ov_drag_target_ws : server->current_workspace;
		if (ws == ring_ws && server->ov_ring_tex && alpha_t > 0.01f) {
			struct wlr_render_texture_options rg = {
				.texture = server->ov_ring_tex,
				.dst_box = card,
				.alpha = &alpha_t,
				.filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_texture(pass, &rg);
		}
		pixman_region32_fini(&card_clip);

		for (int layer = 0; layer < 3; layer++) {
			struct tiny_toplevel *tl;
			wl_list_for_each(tl, &server->toplevels, link) {
				if (!tl->mapped || tl->role != TINY_ROLE_WINDOW ||
						tl->override_redirect || tl->workspace != ws) {
					continue;
				}
				if (server->ov_dragging && tl == server->ov_drag_tl) {
					continue;
				}
				if (tl->ov_anim_active && tl->ov_anim_from_alpha < 0.99f) {
					continue;
				}
				int tl_layer = tl->fullscreen ? 2 : (tl->floating ? 1 : 0);
				if (tl_layer != layer) continue;
				double px = (double)card.x + ((double)tl->scene_tree->node.x - (double)ob.x) * scale;
				double py = (double)card.y + ((double)tl->scene_tree->node.y - (double)ob.y) * scale;
				if (tl->ov_anim_active) {
					double inv = 1.0 - tl->ov_anim_t;
					double e = 1.0 - inv * inv * inv;
					px = tl->ov_anim_from_rx + (px - tl->ov_anim_from_rx) * e;
					py = tl->ov_anim_from_ry + (py - tl->ov_anim_from_ry) * e;
				}
				bool focused = (tl == server->focused_toplevel && ws == server->current_workspace);
				render_ov_window(server, pass, wo, &ob, tl, px, py, scale,
					1.0f, card.y, card.height, focused, now);
			}
		}
	}

	struct tiny_toplevel *ftl;
	wl_list_for_each(ftl, &server->toplevels, link) {
		if (!ftl->mapped || ftl->role != TINY_ROLE_WINDOW || ftl->override_redirect) {
			continue;
		}
		if (!ftl->ov_anim_active || ftl->ov_anim_from_alpha >= 0.99f) {
			continue;
		}
		if (server->ov_dragging && ftl == server->ov_drag_tl) {
			continue;
		}
		struct wlr_box fcard = {0};
		double fscale = 1.0;
		overview_card_box(server, 0, 0, ob.width, ob.height,
			ftl->workspace, &fcard, &fscale);
		double to_rx = (double)fcard.x + ((double)ftl->scene_tree->node.x - (double)ob.x) * fscale;
		double to_ry = (double)fcard.y + ((double)ftl->scene_tree->node.y - (double)ob.y) * fscale;
		double inv = 1.0 - ftl->ov_anim_t;
		double e = 1.0 - inv * inv * inv;
		double px = ftl->ov_anim_from_rx + (to_rx - ftl->ov_anim_from_rx) * e;
		double py = ftl->ov_anim_from_ry + (to_ry - ftl->ov_anim_from_ry) * e;
		float a = ftl->ov_anim_from_alpha + (1.0f - ftl->ov_anim_from_alpha) * (float)e;
		render_ov_window(server, pass, wo, &ob, ftl, px, py, fscale,
			a, 0, wo->height, true, now);
	}

	if (server->ov_dragging && server->ov_drag_tl && server->ov_drag_tl->mapped) {
		struct tiny_toplevel *dtl = server->ov_drag_tl;
		struct wlr_box dummy_card = {0};
		double dscale = 1.0;
		overview_card_box(server, 0, 0, ob.width, ob.height,
			dtl->workspace, &dummy_card, &dscale);
		double px = server->cursor->x - (double)ob.x - server->ov_drag_off_x;
		double py = server->cursor->y - (double)ob.y - server->ov_drag_off_y;
		render_ov_window(server, pass, wo, &ob, dtl, px, py, dscale,
			0.68f, 0, wo->height, true, now);
	}

	if (server->bar_tl && server->bar_tl->mapped) {
		struct wlr_surface *bs = view_surface(server->bar_tl);
		if (bs) {
			struct ov_render_ctx bctx = {
				.pass = pass,
				.tl = server->bar_tl,
				.card_x = 0.0,
				.card_y = 0.0,
				.scale = 1.0,
				.out_x = ob.x,
				.out_y = ob.y,
				.clip = NULL,
				.now = now,
			};
			wlr_surface_for_each_surface(bs, ov_render_surface_iter, &bctx);
		}
	}

	if (server->screenshot_active && !server->shot_freeze_pending) {
		struct wlr_box ov_ob = { .x = 0, .y = 0, .width = wo->width, .height = wo->height };
		struct wlr_render_color scrim = { 0.0f, 0.0f, 0.0f, 0.46f };
		struct wlr_render_color brd = { 1.0f, 1.0f, 1.0f, 0.95f };
		if (!server->shot_has_sel) {
			struct wlr_render_rect_options dr = {
				.box = ov_ob, .color = scrim,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_rect(pass, &dr);
		} else {
			struct wlr_box sb = {0};
			get_shot_sel_box(server, &ob, &sb);
			sb.x -= ob.x; sb.y -= ob.y;
			struct wlr_render_rect_options rects[8] = {
				{ .box = { 0, 0, wo->width, sb.y }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { 0, sb.y + sb.height, wo->width, wo->height - (sb.y + sb.height) }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { 0, sb.y, sb.x, sb.height }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { sb.x + sb.width, sb.y, wo->width - (sb.x + sb.width), sb.height }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { sb.x - 2, sb.y - 2, sb.width + 4, 2 }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { sb.x - 2, sb.y + sb.height, sb.width + 4, 2 }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { sb.x - 2, sb.y, 2, sb.height }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { sb.x + sb.width, sb.y, 2, sb.height }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			};
			for (int i = 0; i < 8; i++) {
				if (rects[i].box.width > 0 && rects[i].box.height > 0) {
					wlr_render_pass_add_rect(pass, &rects[i]);
				}
			}
		}
		if (server->shot_hint_tex) {
			struct wlr_render_texture_options ht = {
				.texture = server->shot_hint_tex,
				.dst_box = { (wo->width - 460) / 2, wo->height - 56, 460, 36 },
				.filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_texture(pass, &ht);
		}
	}

	wlr_output_add_software_cursors_to_render_pass(wo, pass, NULL);
	wlr_render_pass_submit(pass);
	if (server->shot_freeze_pending && server->screenshot_active && state.buffer) {
		server->shot_freeze_pending = false;
		free_shot_frozen(server);
		server->shot_frozen_ptr = buf_to_cairo_surface(server, state.buffer);
		wlr_seat_pointer_clear_focus(server->seat);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "crosshair");
		still_animating = true;
	}
	if (server->pending_screenshot && state.buffer) {
		save_buffer_screenshot(server, state.buffer, &server->pending_shot_crop);
		server->pending_screenshot = false;
	}
	wlr_output_commit_state(wo, &state);
	wlr_output_state_finish(&state);

	if (still_animating) {
		wlr_output_schedule_frame(wo);
	}
}

static void build_rounded_clip_r(pixman_region32_t *clip, int wx, int wy, int w, int h, int radius) {
	int r = radius;
	if (r < 1) r = 1;
	if (r > CORNER_R) r = CORNER_R;
	pixman_box32_t rects[2 * CORNER_R + 1];
	int n = 0;
	for (int dy = 0; dy < r; dy++) {
		double cy = (double)r - ((double)dy + 0.5);
		double max_r = (double)r + 0.5;
		double span = sqrt(fmax(0.0, max_r * max_r - cy * cy));
		int inset = (int)floor((double)r - span);
		if (inset < 0) inset = 0;
		int rw = w - 2 * inset;
		if (rw > 0) {
			rects[n++] = (pixman_box32_t){ wx + inset, wy + dy, wx + inset + rw, wy + dy + 1 };
			rects[n++] = (pixman_box32_t){ wx + inset, wy + h - 1 - dy, wx + inset + rw, wy + h - dy };
		}
	}
	if (h > 2 * r) {
		rects[n++] = (pixman_box32_t){ wx, wy + r, wx + w, wy + h - r };
	}
	pixman_region32_init_rects(clip, rects, n);
}

static void build_win_rounded_clip(pixman_region32_t *clip, int wx, int wy, int w, int h) {
	build_rounded_clip_r(clip, wx, wy, w, h, CORNER_R);
}

static void render_desktop_tree(struct tiny_server *server, struct wlr_render_pass *pass,
		struct wlr_scene_tree *tree, const struct wlr_box *ob,
		const struct timespec *now, bool allow_rounded) {
	if (!tree) return;
	struct wlr_scene_node *node;
	wl_list_for_each(node, &tree->children, link) {
		if (node->type != WLR_SCENE_NODE_TREE || !node->enabled || !node->data) {
			continue;
		}
		struct tiny_toplevel *tl = node->data;
		if (!tl->mapped) {
			continue;
		}
		struct wlr_surface *surf = view_surface(tl);
		if (!surf) {
			continue;
		}
		int ws_dx = 0;
		if (allow_rounded && server->ws_anim_active) {
			double inv = 1.0 - server->ws_anim_t;
			double e = 1.0 - inv * inv * inv;
			int dir = (server->ws_anim_to >= server->ws_anim_from) ? 1 : -1;
			if (tl->workspace == server->ws_anim_from) {
				ws_dx = (int)lround(-(double)dir * e * (double)ob->width);
			} else if (tl->workspace == server->ws_anim_to) {
				ws_dx = (int)lround((double)dir * (1.0 - e) * (double)ob->width);
			} else {
				continue;
			}
		}
		double dwx = (tl->anim_active ? tl->anim_pos_x : (double)tl->scene_tree->node.x) - (double)ob->x + (double)ws_dx;
		double dwy = (tl->anim_active ? tl->anim_pos_y : (double)tl->scene_tree->node.y) - (double)ob->y;
		int cur_w = 0, cur_h = 0;
		get_toplevel_size(tl, &cur_w, &cur_h);
		int w = cur_w, h = cur_h;
		double ssx = 1.0, ssy = 1.0;
		float win_alpha = 1.0f;
		if (tl->anim_active && tl->anim_resize && cur_w > 0 && cur_h > 0 &&
				tl->anim_cur_w > 0 && tl->anim_cur_h > 0) {
			double aw = (tl->anim_pos_w > 1.0) ? tl->anim_pos_w : (double)tl->anim_cur_w;
			double ah = (tl->anim_pos_h > 1.0) ? tl->anim_pos_h : (double)tl->anim_cur_h;
			w = (int)lround(aw);
			h = (int)lround(ah);
			ssx = aw / (double)cur_w;
			ssy = ah / (double)cur_h;
		}
		if (w > 0 && h > 0) {
			tl->last_w = w;
			tl->last_h = h;
		}
		if (tl->open_anim) {
			double ot = fmax(0.0, fmin(1.0, tl->open_t));
			double e = hypr_window_curve(ot);
			double sc = 0.90 + 0.10 * e;
			double nw_d = (double)w * sc;
			double nh_d = (double)h * sc;
			dwx += ((double)w - nw_d) * 0.5;
			dwy += ((double)h - nh_d) * 0.5 + 12.0 * (1.0 - e);
			w = (int)lround(nw_d);
			h = (int)lround(nh_d);
			ssx *= sc;
			ssy *= sc;
			double af = fmin(1.0, ot / 0.65);
			win_alpha = (float)(0.12 + 0.88 * (af * af * (3.0 - 2.0 * af)));
		}
		int wx = (int)lround(dwx);
		int wy = (int)lround(dwy);
		if (w > 0 && h > 0 &&
				(wx + w + BORDER_PX <= 0 || wx - BORDER_PX >= ob->width ||
				 wy + h + BORDER_PX <= 0 || wy - BORDER_PX >= ob->height)) {
			wlr_surface_for_each_surface(surf, send_frame_done_iter, (void *)now);
			continue;
		}

		bool is_win = (tl->role == TINY_ROLE_WINDOW && !tl->override_redirect && !tl->fullscreen);
		bool do_round = allow_rounded && is_win && (w >= 2 * CORNER_R + 4 && h >= 2 * CORNER_R + 4);

		pixman_region32_t win_clip;
		if (do_round) {
			build_win_rounded_clip(&win_clip, wx, wy, w, h);
			pixman_region32_intersect_rect(&win_clip, &win_clip, 0, 0, ob->width, ob->height);
		}
		if (is_win && server->blur_bg_tex && w > 0 && h > 0 && ob->width > 0 && ob->height > 0) {
			const char *aid = (tl->type == TINY_VIEW_XDG && tl->xdg_toplevel)
				? tl->xdg_toplevel->app_id
				: (tl->xwayland_surface ? tl->xwayland_surface->class : NULL);
			if (aid && (strstr(aid, "kitty") || strstr(aid, "Alacritty") ||
					strstr(aid, "alacritty") || strstr(aid, "org.tinyniri.files"))) {
				double bw = (double)server->blur_bg_tex->width;
				double bh = (double)server->blur_bg_tex->height;
				double sx0 = fmax(0.0, fmin(bw - 1.0, ((double)wx / (double)ob->width) * bw));
				double sy0 = fmax(0.0, fmin(bh - 1.0, ((double)wy / (double)ob->height) * bh));
				double sw = fmax(1.0, fmin(bw - sx0, ((double)w / (double)ob->width) * bw));
				double sh = fmax(1.0, fmin(bh - sy0, ((double)h / (double)ob->height) * bh));
				if (server->wp_anim_active && server->wp_prev_blur_tex) {
					double pbw = (double)server->wp_prev_blur_tex->width;
					double pbh = (double)server->wp_prev_blur_tex->height;
					double psx0 = fmax(0.0, fmin(pbw - 1.0, ((double)wx / (double)ob->width) * pbw));
					double psy0 = fmax(0.0, fmin(pbh - 1.0, ((double)wy / (double)ob->height) * pbh));
					double psw = fmax(1.0, fmin(pbw - psx0, ((double)w / (double)ob->width) * pbw));
					double psh = fmax(1.0, fmin(pbh - psy0, ((double)h / (double)ob->height) * pbh));
					struct wlr_render_texture_options pbopt = {
						.texture = server->wp_prev_blur_tex,
						.src_box = { psx0, psy0, psw, psh },
						.dst_box = { wx, wy, w, h },
						.clip = do_round ? &win_clip : NULL,
						.filter_mode = WLR_SCALE_FILTER_BILINEAR,
						.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
					};
					wlr_render_pass_add_texture(pass, &pbopt);
					double wt = server->wp_anim_t;
					float wa = (float)(wt * wt * (3.0 - 2.0 * wt));
					struct wlr_render_texture_options bopt = {
						.texture = server->blur_bg_tex,
						.src_box = { sx0, sy0, sw, sh },
						.dst_box = { wx, wy, w, h },
						.alpha = &wa,
						.clip = do_round ? &win_clip : NULL,
						.filter_mode = WLR_SCALE_FILTER_BILINEAR,
						.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
					};
					wlr_render_pass_add_texture(pass, &bopt);
				} else {
					bool fade_blur = (win_alpha < 0.995f);
					struct wlr_render_texture_options bopt = {
						.texture = server->blur_bg_tex,
						.src_box = { sx0, sy0, sw, sh },
						.dst_box = { wx, wy, w, h },
						.alpha = fade_blur ? &win_alpha : NULL,
						.clip = do_round ? &win_clip : NULL,
						.filter_mode = WLR_SCALE_FILTER_BILINEAR,
						.blend_mode = fade_blur ? WLR_RENDER_BLEND_MODE_PREMULTIPLIED : WLR_RENDER_BLEND_MODE_NONE,
					};
					wlr_render_pass_add_texture(pass, &bopt);
				}
			}
		}

		struct ov_render_ctx ctx = {
			.pass = pass,
			.tl = tl,
			.card_x = (double)ws_dx,
			.card_y = 0.0,
			.scale = 1.0,
			.surf_scale_x = ssx,
			.surf_scale_y = ssy,
			.alpha = win_alpha,
			.override_pos = (tl->open_anim || tl->anim_active),
			.pos_x = dwx,
			.pos_y = dwy,
			.out_x = ob->x,
			.out_y = ob->y,
			.clip = do_round ? &win_clip : NULL,
			.now = now,
		};
		wlr_surface_for_each_surface(surf, ov_render_surface_iter, &ctx);

		if (is_win && w > 0 && h > 0) {
			double ft = fmax(0.0, fmin(1.0, tl->focus_anim_t));
			float fa = (float)(ft * ft * (3.0 - 2.0 * ft));
			if (server->focus_glide_active && tl == server->focus_glide_target &&
					!server->ws_anim_active && !server->overview_active) {
				fa = 0.0f;
			}
			if (do_round) {
				ensure_corner_textures(server);
				const int cx[4] = { wx - BORDER_PX, wx + w - CORNER_R, wx - BORDER_PX, wx + w - CORNER_R };
				const int cy[4] = { wy - BORDER_PX, wy - BORDER_PX, wy + h - CORNER_R, wy + h - CORNER_R };
				for (int pass_idx = 0; pass_idx < 2; pass_idx++) {
					if (pass_idx == 0 && fa >= 0.995f) continue;
					if (pass_idx == 1 && fa <= 0.005f) continue;
					float a = ((pass_idx == 1) ? fa : 1.0f) * win_alpha;
					const float *col = (pass_idx == 1) ? COLOR_ACTIVE : COLOR_INACTIVE;
					struct wlr_render_color brd = { col[0] * a, col[1] * a, col[2] * a, col[3] * a };
					struct wlr_render_rect_options edges[4] = {
						{ .box = { wx + CORNER_R, wy - BORDER_PX, w - 2 * CORNER_R, BORDER_PX }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
						{ .box = { wx + CORNER_R, wy + h, w - 2 * CORNER_R, BORDER_PX }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
						{ .box = { wx - BORDER_PX, wy + CORNER_R, BORDER_PX, h - 2 * CORNER_R }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
						{ .box = { wx + w, wy + CORNER_R, BORDER_PX, h - 2 * CORNER_R }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					};
					for (int i = 0; i < 4; i++) {
						if (edges[i].box.width > 0 && edges[i].box.height > 0) {
							wlr_render_pass_add_rect(pass, &edges[i]);
						}
					}
					for (int i = 0; i < 4; i++) {
						if (server->corner_tex[pass_idx][i]) {
							struct wlr_render_texture_options copt = {
								.texture = server->corner_tex[pass_idx][i],
								.dst_box = { cx[i], cy[i], CORNER_CS, CORNER_CS },
								.alpha = (a < 0.995f) ? &a : NULL,
								.filter_mode = WLR_SCALE_FILTER_NEAREST,
								.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
							};
							wlr_render_pass_add_texture(pass, &copt);
						}
					}
				}
			} else {
				struct wlr_render_color brd = {
					COLOR_INACTIVE[0] + (COLOR_ACTIVE[0] - COLOR_INACTIVE[0]) * fa,
					COLOR_INACTIVE[1] + (COLOR_ACTIVE[1] - COLOR_INACTIVE[1]) * fa,
					COLOR_INACTIVE[2] + (COLOR_ACTIVE[2] - COLOR_INACTIVE[2]) * fa,
					1.0f,
				};
				struct wlr_render_rect_options edges[4] = {
					{ .box = { wx - BORDER_PX, wy - BORDER_PX, w + 2 * BORDER_PX, BORDER_PX }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					{ .box = { wx - BORDER_PX, wy + h, w + 2 * BORDER_PX, BORDER_PX }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					{ .box = { wx - BORDER_PX, wy, BORDER_PX, h }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					{ .box = { wx + w, wy, BORDER_PX, h }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				};
				for (int i = 0; i < 4; i++) {
					wlr_render_pass_add_rect(pass, &edges[i]);
				}
			}
		}
		if (do_round) {
			pixman_region32_fini(&win_clip);
		}

		if (tl->type == TINY_VIEW_XDG && tl->xdg_toplevel) {
			ctx.clip = NULL;
			wlr_xdg_surface_for_each_popup_surface(
				tl->xdg_toplevel->base, ov_render_surface_iter, &ctx);
		}
	}
}

static struct wlr_texture *tex_from_cairo_surface(struct tiny_server *server, cairo_surface_t *surf) {
	if (!server || !server->renderer || !surf) return NULL;
	cairo_surface_flush(surf);
	return wlr_texture_from_pixels(server->renderer, DRM_FORMAT_ARGB8888,
		(uint32_t)cairo_image_surface_get_stride(surf),
		(uint32_t)cairo_image_surface_get_width(surf),
		(uint32_t)cairo_image_surface_get_height(surf),
		cairo_image_surface_get_data(surf));
}

static void render_screenshot_overlay_pass(struct tiny_server *server,
		struct wlr_render_pass *pass, struct wlr_output *wo, const struct wlr_box *ob) {
	ensure_shot_hint(server);
	struct wlr_render_color scrim = { 0.0f, 0.0f, 0.0f, 0.46f };
	struct wlr_render_color brd = { 1.0f, 1.0f, 1.0f, 0.95f };
	if (!server->shot_has_sel) {
		struct wlr_render_rect_options dr = {
			.box = { 0, 0, wo->width, wo->height },
			.color = scrim,
			.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
		};
		wlr_render_pass_add_rect(pass, &dr);
	} else {
		struct wlr_box sb = {0};
		get_shot_sel_box(server, ob, &sb);
		sb.x -= ob->x;
		sb.y -= ob->y;
		struct wlr_render_rect_options rects[8] = {
			{ .box = { 0, 0, wo->width, sb.y }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { 0, sb.y + sb.height, wo->width, wo->height - (sb.y + sb.height) }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { 0, sb.y, sb.x, sb.height }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { sb.x + sb.width, sb.y, wo->width - (sb.x + sb.width), sb.height }, .color = scrim, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { sb.x - 2, sb.y - 2, sb.width + 4, 2 }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { sb.x - 2, sb.y + sb.height, sb.width + 4, 2 }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { sb.x - 2, sb.y, 2, sb.height }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { sb.x + sb.width, sb.y, 2, sb.height }, .color = brd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
		};
		for (int i = 0; i < 8; i++) {
			if (rects[i].box.width > 0 && rects[i].box.height > 0) {
				wlr_render_pass_add_rect(pass, &rects[i]);
			}
		}
	}
	if (server->shot_hint_tex) {
		struct wlr_render_texture_options ht = {
			.texture = server->shot_hint_tex,
			.dst_box = { (wo->width - 460) / 2, wo->height - 56, 460, 36 },
			.filter_mode = WLR_SCALE_FILTER_BILINEAR,
			.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
		};
		wlr_render_pass_add_texture(pass, &ht);
	}
}

static void ensure_screen_corner_textures(struct tiny_server *server) {
	if (server->screen_corner_ready || !server->renderer) return;
	const int sr = 8;
	const int sz = sr;
	for (int i = 0; i < 4; i++) {
		cairo_surface_t *cs = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sz, sz);
		cairo_t *cr = cairo_create(cs);
		cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
		cairo_set_source_rgba(cr, 0, 0, 0, 1.0);
		cairo_paint(cr);
		double cx = (i == 0 || i == 2) ? (double)sz : 0.0;
		double cy = (i == 0 || i == 1) ? (double)sz : 0.0;
		cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
		cairo_arc(cr, cx, cy, (double)sr, 0, 2.0 * G_PI);
		cairo_fill(cr);
		cairo_destroy(cr);
		cairo_surface_flush(cs);
		server->screen_corner_tex[i] = wlr_texture_from_pixels(server->renderer,
			DRM_FORMAT_ARGB8888, (uint32_t)cairo_image_surface_get_stride(cs),
			(uint32_t)sz, (uint32_t)sz, cairo_image_surface_get_data(cs));
		cairo_surface_destroy(cs);
	}
	server->screen_corner_ready = true;
}

static void lock_cava_stop(struct tiny_server *server) {
	if (server->cava_src) {
		wl_event_source_remove(server->cava_src);
		server->cava_src = NULL;
	}
	if (server->cava_fd >= 0) {
		close(server->cava_fd);
		server->cava_fd = -1;
	}
	if (server->cava_pid > 0) {
		kill(server->cava_pid, SIGTERM);
		waitpid(server->cava_pid, NULL, WNOHANG);
		server->cava_pid = -1;
	}
	if (server->lock_cava_tex) {
		wlr_texture_destroy(server->lock_cava_tex);
		server->lock_cava_tex = NULL;
	}
	server->cava_read_len = 0;
	server->cava_vis_alpha = 0.0;
	memset(server->cava_target, 0, sizeof(server->cava_target));
	memset(server->cava_front, 0, sizeof(server->cava_front));
	memset(server->cava_back, 0, sizeof(server->cava_back));
}

static int lock_cava_on_data(int fd, uint32_t mask, void *data) {
	struct tiny_server *server = data;
	if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
		lock_cava_stop(server);
		return 0;
	}
	uint8_t tmp[36 * 8];
	bool got_frame = false;
	for (;;) {
		ssize_t n = read(fd, tmp, sizeof(tmp));
		if (n < 0) {
			if (errno == EAGAIN || errno == EWOULDBLOCK) {
				break;
			}
			lock_cava_stop(server);
			return 0;
		}
		if (n == 0) {
			lock_cava_stop(server);
			return 0;
		}
		for (ssize_t i = 0; i < n; i++) {
			server->cava_read_buf[server->cava_read_len++] = tmp[i];
			if (server->cava_read_len == 36) {
				for (int b = 0; b < 36; b++) {
					server->cava_target[b] = (double)server->cava_read_buf[b] / 255.0;
				}
				server->cava_read_len = 0;
				got_frame = true;
			}
		}
	}
	if (got_frame && server->lock_active) {
		schedule_all_outputs(server);
	}
	return 0;
}

static void lock_cava_start(struct tiny_server *server) {
	lock_cava_stop(server);
	if (!server->wl_display) return;

	const char *conf_path = "/tmp/tiny_niri_cava.conf";
	FILE *f = fopen(conf_path, "w");
	if (!f) return;
	fprintf(f,
		"[general]\n"
		"framerate = 60\n"
		"bars = 36\n"
		"autosens = 1\n"
		"sensitivity = 100\n"
		"\n"
		"[output]\n"
		"method = raw\n"
		"raw_target = /dev/stdout\n"
		"data_format = binary\n"
		"bit_format = 8bit\n"
		"channels = mono\n"
		"mono_option = average\n"
		"\n"
		"[smoothing]\n"
		"monstercat = 1\n"
		"waves = 0\n"
		"noise_reduction = 72\n");
	fclose(f);

	int pfd[2];
	if (pipe(pfd) != 0) return;

	pid_t pid = fork();
	if (pid < 0) {
		close(pfd[0]);
		close(pfd[1]);
		return;
	}
	if (pid == 0) {
		dup2(pfd[1], STDOUT_FILENO);
		int devnull = open("/dev/null", O_WRONLY);
		if (devnull >= 0) {
			dup2(devnull, STDERR_FILENO);
			close(devnull);
		}
		close(pfd[0]);
		close(pfd[1]);
		execlp("cava", "cava", "-p", conf_path, (char *)NULL);
		_exit(127);
	}

	close(pfd[1]);
	int flags = fcntl(pfd[0], F_GETFL, 0);
	if (flags >= 0) {
		fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);
	}
	fcntl(pfd[0], F_SETFD, FD_CLOEXEC);

	server->cava_pid = pid;
	server->cava_fd = pfd[0];
	server->cava_read_len = 0;
	struct wl_event_loop *loop = wl_display_get_event_loop(server->wl_display);
	server->cava_src = wl_event_loop_add_fd(
		loop, pfd[0], WL_EVENT_READABLE, lock_cava_on_data, server);
	if (!server->cava_src) {
		lock_cava_stop(server);
	}
}

static void trace_smooth_cava_wave(cairo_t *cr, const double *bars, int nbars,
		int w, int h, double max_amp, double x_shift, bool close_bottom) {
	double px[38];
	double py[38];
	int npts = nbars + 2;
	const double pi = 3.14159265358979323846;

	px[0] = 0.0;
	py[0] = (double)h;
	for (int i = 0; i < nbars; i++) {
		double prev = (i > 0) ? bars[i - 1] : 0.0;
		double cur = bars[i];
		double next = (i + 1 < nbars) ? bars[i + 1] : 0.0;
		double sm = 0.24 * prev + 0.52 * cur + 0.24 * next;
		double u = (double)(i + 1) / (double)(nbars + 1);
		double env = pow(sin(pi * u), 0.48);
		double amp = pow(fmax(0.0, fmin(1.0, sm)), 0.82) * env;
		double x = u * (double)w + x_shift;
		if (x < 0.0) x = 0.0;
		if (x > (double)w) x = (double)w;
		px[i + 1] = x;
		py[i + 1] = (double)h - 3.0 - amp * max_amp;
	}
	px[npts - 1] = (double)w;
	py[npts - 1] = (double)h;

	cairo_new_path(cr);
	if (close_bottom) {
		cairo_move_to(cr, 0.0, (double)h);
		cairo_line_to(cr, px[0], py[0]);
	} else {
		cairo_move_to(cr, px[0], py[0]);
	}
	for (int i = 0; i < npts - 1; i++) {
		double mx = (px[i] + px[i + 1]) * 0.5;
		double my = (py[i] + py[i + 1]) * 0.5;
		if (i == 0) {
			cairo_line_to(cr, mx, my);
		} else {
			/* Quadratic Bezier promoted to exact cubic Bezier for C1 smoothness */
			double cx0 = (px[i - 1] + px[i]) * 0.5;
			double cy0 = (py[i - 1] + py[i]) * 0.5;
			double c1x = cx0 + (2.0 / 3.0) * (px[i] - cx0);
			double c1y = cy0 + (2.0 / 3.0) * (py[i] - cy0);
			double c2x = mx + (2.0 / 3.0) * (px[i] - mx);
			double c2y = my + (2.0 / 3.0) * (py[i] - my);
			cairo_curve_to(cr, c1x, c1y, c2x, c2y, mx, my);
		}
	}
	cairo_line_to(cr, px[npts - 1], py[npts - 1]);
	if (close_bottom) {
		cairo_line_to(cr, (double)w, (double)h);
		cairo_close_path(cr);
	}
}

static void render_lock_cava_tex(struct tiny_server *server, int out_w) {
	if (!server->renderer || out_w <= 0) return;
	if (server->lock_cava_tex) {
		wlr_texture_destroy(server->lock_cava_tex);
		server->lock_cava_tex = NULL;
	}
	if (server->cava_vis_alpha <= 0.005) return;

	int w = out_w / 2;
	if (w < 320) w = 320;
	if (w > 1280) w = 1280;
	int h = 148;

	cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(surf);
	cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
	cairo_paint(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

	/* Material You tonal palette derived from wallpaper seed_r/g/b */
	double sr = server->seed_r;
	double sg = server->seed_g;
	double sb = server->seed_b;
	double pr = fmin(1.0, 0.38 + sr * 0.60);
	double pg = fmin(1.0, 0.38 + sg * 0.60);
	double pb = fmin(1.0, 0.38 + sb * 0.60);
	double tr = fmin(1.0, 0.44 + (sb * 0.55 + sr * 0.45) * 0.54);
	double tg = fmin(1.0, 0.44 + (sr * 0.45 + sg * 0.55) * 0.54);
	double tb = fmin(1.0, 0.44 + (sg * 0.55 + sb * 0.45) * 0.54);
	double hr = 0.74 + pr * 0.26;
	double hg = 0.74 + pg * 0.26;
	double hb = 0.74 + pb * 0.26;
	double va = server->cava_vis_alpha;

	/* Layer 1: soft Material You tertiary echo wave behind */
	trace_smooth_cava_wave(cr, server->cava_back, 36, w, h, 122.0, 12.0, true);
	cairo_pattern_t *back_pat = cairo_pattern_create_linear(0.0, 0.0, (double)w, (double)h);
	cairo_pattern_add_color_stop_rgba(back_pat, 0.0, tr, tg, tb, 0.34 * va);
	cairo_pattern_add_color_stop_rgba(back_pat, 0.5, pr, pg, pb, 0.28 * va);
	cairo_pattern_add_color_stop_rgba(back_pat, 1.0, tr, tg, tb, 0.14 * va);
	cairo_set_source(cr, back_pat);
	cairo_fill(cr);
	cairo_pattern_destroy(back_pat);

	/* Layer 2: main Material You primary-to-tertiary filled wave */
	trace_smooth_cava_wave(cr, server->cava_front, 36, w, h, 108.0, 0.0, true);
	cairo_pattern_t *front_pat = cairo_pattern_create_linear(0.0, 0.0, (double)w, 0.0);
	cairo_pattern_add_color_stop_rgba(front_pat, 0.0, pr, pg, pb, 0.48 * va);
	cairo_pattern_add_color_stop_rgba(front_pat, 0.5,
		(pr + tr) * 0.5, (pg + tg) * 0.5, (pb + tb) * 0.5, 0.58 * va);
	cairo_pattern_add_color_stop_rgba(front_pat, 1.0, tr, tg, tb, 0.48 * va);
	cairo_set_source(cr, front_pat);
	cairo_fill(cr);
	cairo_pattern_destroy(front_pat);

	/* Layer 3: subtle luminous crest rim */
	trace_smooth_cava_wave(cr, server->cava_front, 36, w, h, 108.0, 0.0, false);
	cairo_set_source_rgba(cr, hr, hg, hb, 0.78 * va);
	cairo_set_line_width(cr, 2.0);
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
	cairo_stroke(cr);

	cairo_destroy(cr);
	cairo_surface_flush(surf);

	server->lock_cava_tex = wlr_texture_from_pixels(server->renderer,
		DRM_FORMAT_ARGB8888,
		(uint32_t)cairo_image_surface_get_stride(surf),
		(uint32_t)w, (uint32_t)h,
		cairo_image_surface_get_data(surf));
	server->lock_cava_w = w;
	server->lock_cava_h = h;
	cairo_surface_destroy(surf);
}

static void ensure_lock_clock_tex(struct tiny_server *server) {
	if (!server->renderer) return;
	time_t t = time(NULL);
	struct tm tm_now;
	localtime_r(&t, &tm_now);
	int cur_min = tm_now.tm_hour * 60 + tm_now.tm_min;
	if (server->lock_clock_tex && server->lock_clock_min == cur_min) return;
	if (server->lock_clock_tex) {
		wlr_texture_destroy(server->lock_clock_tex);
		server->lock_clock_tex = NULL;
	}
	server->lock_clock_min = cur_min;
	const int w = 520, h = 220;
	server->lock_clock_w = w;
	server->lock_clock_h = h;
	cairo_surface_t *cs = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(cs);
	cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
	cairo_set_source_rgba(cr, 0, 0, 0, 0);
	cairo_paint(cr);
	cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

	char tbuf[16], dbuf[64];
	strftime(tbuf, sizeof(tbuf), "%H:%M", &tm_now);
	static const char *wdays[7] = {"日", "一", "二", "三", "四", "五", "六"};
	snprintf(dbuf, sizeof(dbuf), "%02d月%02d日 · 星期%s",
		tm_now.tm_mon + 1, tm_now.tm_mday, wdays[tm_now.tm_wday % 7]);

	cairo_text_extents_t ext;
	cairo_select_font_face(cr, "JetBrainsMono Nerd Font", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
	cairo_set_font_size(cr, 104.0);
	cairo_text_extents(cr, tbuf, &ext);
	cairo_set_source_rgba(cr, 0.96, 0.97, 0.99, 0.96);
	cairo_move_to(cr, (w - ext.width) * 0.5 - ext.x_bearing, 108.0);
	cairo_show_text(cr, tbuf);

	cairo_select_font_face(cr, "Source Han Sans CN", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
	cairo_set_font_size(cr, 20.0);
	cairo_text_extents(cr, dbuf, &ext);
	cairo_set_source_rgba(cr, 0.90, 0.93, 0.96, 0.85);
	cairo_move_to(cr, (w - ext.width) * 0.5 - ext.x_bearing, 146.0);
	cairo_show_text(cr, dbuf);

	const char *hint = "↑ 向上滑动进入桌面";
	cairo_set_font_size(cr, 14.0);
	cairo_text_extents(cr, hint, &ext);
	cairo_set_source_rgba(cr, 0.88, 0.91, 0.95, 0.65);
	cairo_move_to(cr, (w - ext.width) * 0.5 - ext.x_bearing, 196.0);
	cairo_show_text(cr, hint);

	cairo_destroy(cr);
	cairo_surface_flush(cs);
	server->lock_clock_tex = wlr_texture_from_pixels(server->renderer,
		DRM_FORMAT_ARGB8888, (uint32_t)cairo_image_surface_get_stride(cs),
		(uint32_t)w, (uint32_t)h, cairo_image_surface_get_data(cs));
	cairo_surface_destroy(cs);
}

struct ime_render_ctx {
	struct wlr_render_pass *pass;
	int base_x;
	int base_y;
	const struct timespec *now;
};

static void ime_render_surface_iter(struct wlr_surface *surface, int sx, int sy, void *data) {
	struct ime_render_ctx *ctx = data;
	wlr_surface_send_frame_done(surface, ctx->now);
	struct wlr_texture *tex = wlr_surface_get_texture(surface);
	if (!tex) return;
	int rw = surface->current.width;
	int rh = surface->current.height;
	if (rw <= 0 || rh <= 0) return;
	struct wlr_render_texture_options opts = {
		.texture = tex,
		.dst_box = { .x = ctx->base_x + sx, .y = ctx->base_y + sy, .width = rw, .height = rh },
		.transform = surface->current.transform,
		.filter_mode = WLR_SCALE_FILTER_NEAREST,
		.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
	};
	wlr_render_pass_add_texture(ctx->pass, &opts);
}

static void render_input_popups(struct tiny_server *server, struct wlr_render_pass *pass,
		const struct wlr_box *ob, const struct timespec *now) {
	struct tiny_input_popup *ip;
	wl_list_for_each(ip, &server->input_popups, link) {
		if (!ip->popup || !ip->popup->surface) {
			continue;
		}
		int bx = (ip->scene_tree ? ip->scene_tree->node.x : 200) - ob->x;
		int by = (ip->scene_tree ? ip->scene_tree->node.y : 200) - ob->y;
		int rw = ip->popup->surface->current.width;
		int rh = ip->popup->surface->current.height;
		if (rw > 0 && bx + rw > ob->width - 8) bx = ob->width - rw - 8;
		if (bx < 8) bx = 8;
		if (rh > 0 && by + rh > ob->height - 8) by = ob->height - rh - 8;
		if (by < 8) by = 8;
		struct ime_render_ctx ctx = {
			.pass = pass,
			.base_x = bx,
			.base_y = by,
			.now = now,
		};
		wlr_surface_for_each_surface(ip->popup->surface, ime_render_surface_iter, &ctx);
	}
}

static void render_desktop_frame(struct tiny_output *output, const struct timespec *now,
		bool still_animating) {
	struct tiny_server *server = output->server;
	struct wlr_output *wo = output->wlr_output;
	struct wlr_box ob = {0};
	wlr_output_layout_get_box(server->output_layout, wo, &ob);

	bool lock_sw_cursor = (server->screenshot_active && server->shot_freeze_pending == 2);
	if (lock_sw_cursor) {
		wlr_output_lock_software_cursors(wo, true);
	}

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	struct wlr_render_pass *pass = wlr_output_begin_render_pass(wo, &state, NULL);
	if (!pass) {
		wlr_output_state_finish(&state);
		if (lock_sw_cursor) {
			wlr_output_lock_software_cursors(wo, false);
		}
		return;
	}

	if (server->screenshot_active && server->shot_freeze_pending == 0) {
		struct wlr_texture *ftex = server->shot_show_pointer
			? (server->shot_frozen_ptr_tex ? server->shot_frozen_ptr_tex : server->shot_frozen_noptr_tex)
			: (server->shot_frozen_noptr_tex ? server->shot_frozen_noptr_tex : server->shot_frozen_ptr_tex);
		if (ftex) {
			struct wlr_render_texture_options ft = {
				.texture = ftex,
				.dst_box = { 0, 0, wo->width, wo->height },
				.filter_mode = WLR_SCALE_FILTER_NEAREST,
				.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
			};
			wlr_render_pass_add_texture(pass, &ft);
		}
		render_screenshot_overlay_pass(server, pass, wo, &ob);
		wlr_output_add_software_cursors_to_render_pass(wo, pass, NULL);
		wlr_render_pass_submit(pass);
		wlr_output_commit_state(wo, &state);
		wlr_output_state_finish(&state);
		if (still_animating) {
			wlr_output_schedule_frame(wo);
		}
		return;
	}

	if (server->wp_anim_active) {
		pixman_region32_t scr_clip;
		pixman_region32_init_rect(&scr_clip, 0, 0, wo->width, wo->height);
		double wt = server->wp_anim_t;
		if (wt < 0.0) wt = 0.0;
		if (wt > 1.0) wt = 1.0;
		double we = hypr_window_curve(wt);
		float alpha_in = (float)(wt * wt * (3.0 - 2.0 * wt));

		/* Outgoing wallpaper (gentle scale-out 1.00 -> 1.035) or fallback solid bg */
		if (server->wp_prev_tex) {
			double sc_out = 1.0 + 0.035 * we;
			int ow = (int)lround((double)wo->width * sc_out);
			int oh = (int)lround((double)wo->height * sc_out);
			int ox = (wo->width - ow) / 2;
			int oy = (wo->height - oh) / 2;
			if (!server->ov_bg_tex) {
				struct wlr_render_rect_options bg = {
					.box = { 0, 0, wo->width, wo->height },
					.color = { COLOR_BG[0], COLOR_BG[1], COLOR_BG[2], 1.0f },
					.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
				};
				wlr_render_pass_add_rect(pass, &bg);
				float alpha_out = 1.0f - alpha_in;
				struct wlr_render_texture_options wp_old = {
					.texture = server->wp_prev_tex,
					.dst_box = { ox, oy, ow, oh },
					.alpha = &alpha_out,
					.clip = &scr_clip,
					.filter_mode = WLR_SCALE_FILTER_BILINEAR,
					.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				};
				wlr_render_pass_add_texture(pass, &wp_old);
			} else {
				struct wlr_render_texture_options wp_old = {
					.texture = server->wp_prev_tex,
					.dst_box = { ox, oy, ow, oh },
					.clip = &scr_clip,
					.filter_mode = WLR_SCALE_FILTER_BILINEAR,
					.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
				};
				wlr_render_pass_add_texture(pass, &wp_old);
			}
		} else {
			struct wlr_render_rect_options bg = {
				.box = { 0, 0, wo->width, wo->height },
				.color = { COLOR_BG[0], COLOR_BG[1], COLOR_BG[2], 1.0f },
				.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
			};
			wlr_render_pass_add_rect(pass, &bg);
		}

		/* Incoming wallpaper (subtle zoom-in settle 1.055 -> 1.00 + smoothstep crossfade) */
		if (server->ov_bg_tex) {
			double sc_in = 1.0 + 0.055 * (1.0 - we);
			int nw = (int)lround((double)wo->width * sc_in);
			int nh = (int)lround((double)wo->height * sc_in);
			int nx = (wo->width - nw) / 2;
			int ny = (wo->height - nh) / 2;
			struct wlr_render_texture_options wp_new = {
				.texture = server->ov_bg_tex,
				.dst_box = { nx, ny, nw, nh },
				.alpha = &alpha_in,
				.clip = &scr_clip,
				.filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_texture(pass, &wp_new);
		}
		pixman_region32_fini(&scr_clip);
	} else if (server->ov_bg_tex) {
		struct wlr_render_texture_options wp = {
			.texture = server->ov_bg_tex,
			.dst_box = { 0, 0, wo->width, wo->height },
			.filter_mode = (server->ov_bg_tex->width == (uint32_t)wo->width && server->ov_bg_tex->height == (uint32_t)wo->height)
				? WLR_SCALE_FILTER_NEAREST : WLR_SCALE_FILTER_BILINEAR,
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		};
		wlr_render_pass_add_texture(pass, &wp);
		if (server->wp_vid_seam_tex && server->wp_vid_seam_alpha > 0.005) {
			double s = server->wp_vid_seam_alpha;
			float sa = (float)(s * s * (3.0 - 2.0 * s));
			struct wlr_render_texture_options seam = {
				.texture = server->wp_vid_seam_tex,
				.dst_box = { 0, 0, wo->width, wo->height },
				.alpha = &sa,
				.filter_mode = WLR_SCALE_FILTER_BILINEAR,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_texture(pass, &seam);
		}
	} else if (server->wp_prev_tex && server->wp_vid_pid > 0) {
		struct wlr_render_texture_options wp = {
			.texture = server->wp_prev_tex,
			.dst_box = { 0, 0, wo->width, wo->height },
			.filter_mode = WLR_SCALE_FILTER_BILINEAR,
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		};
		wlr_render_pass_add_texture(pass, &wp);
	} else {
		struct wlr_render_rect_options bg = {
			.box = { 0, 0, wo->width, wo->height },
			.color = { COLOR_BG[0], COLOR_BG[1], COLOR_BG[2], 1.0f },
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		};
		wlr_render_pass_add_rect(pass, &bg);
	}

	struct wlr_scene_node *sn;
	wl_list_for_each(sn, &server->scene->tree.children, link) {
		if (sn == &server->tiled_tree->node) {
			render_desktop_tree(server, pass, server->tiled_tree, &ob, now, true);
		} else if (sn == &server->float_tree->node) {
			render_desktop_tree(server, pass, server->float_tree, &ob, now, true);
		}
	}
	if (server->focus_glide_active && server->focus_glide_target &&
			server->focus_glide_target->mapped && server->focus_glide_target->scene_tree &&
			!server->ws_anim_active && !server->overview_active &&
			server->focus_glide_target->workspace == server->current_workspace) {
		struct tiny_toplevel *gtl = server->focus_glide_target;
		int gtw = 0, gth = 0;
		get_toplevel_size(gtl, &gtw, &gth);
		if (gtw <= 0) gtw = gtl->last_w;
		if (gth <= 0) gth = gtl->last_h;
		double tx = gtl->anim_active ? gtl->anim_pos_x : (double)gtl->scene_tree->node.x;
		double ty = gtl->anim_active ? gtl->anim_pos_y : (double)gtl->scene_tree->node.y;
		double tw = (gtl->anim_active && gtl->anim_resize && gtl->anim_pos_w > 1.0)
			? gtl->anim_pos_w : (double)gtw;
		double th = (gtl->anim_active && gtl->anim_resize && gtl->anim_pos_h > 1.0)
			? gtl->anim_pos_h : (double)gth;
		if (tw > 1.0 && th > 1.0) {
			double gt = fmax(0.0, fmin(1.0, server->focus_glide_t));
			double ge = hypr_cushion_curve(gt);
			double cur_x = server->focus_glide_from_x + (tx - server->focus_glide_from_x) * ge;
			double cur_y = server->focus_glide_from_y + (ty - server->focus_glide_from_y) * ge;
			double cur_w = server->focus_glide_from_w + (tw - server->focus_glide_from_w) * ge;
			double cur_h = server->focus_glide_from_h + (th - server->focus_glide_from_h) * ge;
			server->focus_glide_cur_x = cur_x;
			server->focus_glide_cur_y = cur_y;
			server->focus_glide_cur_w = cur_w;
			server->focus_glide_cur_h = cur_h;
			int gx = (int)lround(cur_x - (double)ob.x);
			int gy = (int)lround(cur_y - (double)ob.y);
			int gw = (int)lround(cur_w);
			int gh = (int)lround(cur_h);
			if (gw >= 2 * CORNER_R + 4 && gh >= 2 * CORNER_R + 4) {
				ensure_corner_textures(server);
				struct wlr_render_color gbrd = {
					COLOR_ACTIVE[0], COLOR_ACTIVE[1], COLOR_ACTIVE[2], COLOR_ACTIVE[3],
				};
				struct wlr_render_rect_options gedges[4] = {
					{ .box = { gx + CORNER_R, gy - BORDER_PX, gw - 2 * CORNER_R, BORDER_PX }, .color = gbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					{ .box = { gx + CORNER_R, gy + gh, gw - 2 * CORNER_R, BORDER_PX }, .color = gbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					{ .box = { gx - BORDER_PX, gy + CORNER_R, BORDER_PX, gh - 2 * CORNER_R }, .color = gbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
					{ .box = { gx + gw, gy + CORNER_R, BORDER_PX, gh - 2 * CORNER_R }, .color = gbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				};
				for (int i = 0; i < 4; i++) {
					if (gedges[i].box.width > 0 && gedges[i].box.height > 0) {
						wlr_render_pass_add_rect(pass, &gedges[i]);
					}
				}
				const int gcx[4] = { gx - BORDER_PX, gx + gw - CORNER_R, gx - BORDER_PX, gx + gw - CORNER_R };
				const int gcy[4] = { gy - BORDER_PX, gy - BORDER_PX, gy + gh - CORNER_R, gy + gh - CORNER_R };
				for (int i = 0; i < 4; i++) {
					if (server->corner_tex[1][i]) {
						struct wlr_render_texture_options gopt = {
							.texture = server->corner_tex[1][i],
							.dst_box = { gcx[i], gcy[i], CORNER_CS, CORNER_CS },
							.filter_mode = WLR_SCALE_FILTER_NEAREST,
							.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
						};
						wlr_render_pass_add_texture(pass, &gopt);
					}
				}
			}
			still_animating = true;
		}
	}
	if (server->close_anim_active) {
		double ct = fmax(0.0, fmin(1.0, server->close_t));
		double ce = hypr_window_curve(ct);
		double rem = 1.0 - ce;
		double sc = 0.88 + 0.12 * rem;
		double cw_d = (double)server->close_w * sc;
		double ch_d = (double)server->close_h * sc;
		int cw = (int)lround(cw_d);
		int ch = (int)lround(ch_d);
		int cx = (int)lround((double)(server->close_x - ob.x) + ((double)server->close_w - cw_d) * 0.5);
		int cy = (int)lround((double)(server->close_y - ob.y) + ((double)server->close_h - ch_d) * 0.5 + 14.0 * ce);
		float a = (float)(rem * rem * (3.0 - 2.0 * rem));
		if (cw >= 2 * CORNER_R + 4 && ch >= 2 * CORNER_R + 4 && a > 0.005f) {
			pixman_region32_t cclip;
			build_win_rounded_clip(&cclip, cx, cy, cw, ch);
			pixman_region32_intersect_rect(&cclip, &cclip, 0, 0, ob.width, ob.height);
			if (server->close_tex) {
				if (server->close_has_blur && server->blur_bg_tex && ob.width > 0 && ob.height > 0) {
					double bw = (double)server->blur_bg_tex->width;
					double bh = (double)server->blur_bg_tex->height;
					double sx0 = fmax(0.0, fmin(bw - 1.0, ((double)cx / (double)ob.width) * bw));
					double sy0 = fmax(0.0, fmin(bh - 1.0, ((double)cy / (double)ob.height) * bh));
					double sw = fmax(1.0, fmin(bw - sx0, ((double)cw / (double)ob.width) * bw));
					double sh = fmax(1.0, fmin(bh - sy0, ((double)ch / (double)ob.height) * bh));
					struct wlr_render_texture_options cbopt = {
						.texture = server->blur_bg_tex,
						.src_box = { sx0, sy0, sw, sh },
						.dst_box = { cx, cy, cw, ch },
						.alpha = &a,
						.clip = &cclip,
						.filter_mode = WLR_SCALE_FILTER_BILINEAR,
						.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
					};
					wlr_render_pass_add_texture(pass, &cbopt);
				}
				struct wlr_render_texture_options ctopt = {
					.texture = server->close_tex,
					.src_box = { server->close_src_x, server->close_src_y, server->close_src_w, server->close_src_h },
					.dst_box = { cx, cy, cw, ch },
					.transform = server->close_transform,
					.alpha = &a,
					.clip = &cclip,
					.filter_mode = WLR_SCALE_FILTER_BILINEAR,
					.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				};
				wlr_render_pass_add_texture(pass, &ctopt);
			} else {
				float fa = 0.42f * a;
				struct wlr_render_rect_options cbg = {
					.box = { cx, cy, cw, ch },
					.color = { 0.10f * fa, 0.12f * fa, 0.15f * fa, fa },
					.clip = &cclip,
					.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				};
				wlr_render_pass_add_rect(pass, &cbg);
			}
			pixman_region32_fini(&cclip);

			ensure_corner_textures(server);
			int bidx = server->close_was_focused ? 1 : 0;
			const float *bcol = server->close_was_focused ? COLOR_ACTIVE : COLOR_INACTIVE;
			struct wlr_render_color cbrd = {
				bcol[0] * a, bcol[1] * a,
				bcol[2] * a, bcol[3] * a,
			};
			struct wlr_render_rect_options cedges[4] = {
				{ .box = { cx + CORNER_R, cy - BORDER_PX, cw - 2 * CORNER_R, BORDER_PX }, .color = cbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { cx + CORNER_R, cy + ch, cw - 2 * CORNER_R, BORDER_PX }, .color = cbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { cx - BORDER_PX, cy + CORNER_R, BORDER_PX, ch - 2 * CORNER_R }, .color = cbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
				{ .box = { cx + cw, cy + CORNER_R, BORDER_PX, ch - 2 * CORNER_R }, .color = cbrd, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			};
			for (int i = 0; i < 4; i++) {
				if (cedges[i].box.width > 0 && cedges[i].box.height > 0) {
					wlr_render_pass_add_rect(pass, &cedges[i]);
				}
			}
			const int ccx[4] = { cx - BORDER_PX, cx + cw - CORNER_R, cx - BORDER_PX, cx + cw - CORNER_R };
			const int ccy[4] = { cy - BORDER_PX, cy - BORDER_PX, cy + ch - CORNER_R, cy + ch - CORNER_R };
			for (int i = 0; i < 4; i++) {
				if (server->corner_tex[bidx][i]) {
					struct wlr_render_texture_options copt = {
						.texture = server->corner_tex[bidx][i],
						.dst_box = { ccx[i], ccy[i], CORNER_CS, CORNER_CS },
						.alpha = &a,
						.filter_mode = WLR_SCALE_FILTER_NEAREST,
						.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
					};
					wlr_render_pass_add_texture(pass, &copt);
				}
			}
		}
		still_animating = true;
	}
	/* Animated translucent blue drop-zone preview (drag-to-stack / drag-to-split) */
	if (server->drop_alpha > 0.01 && server->drop_cur_w > 4.0 && server->drop_cur_h > 4.0) {
		int dx = (int)lround(server->drop_cur_x);
		int dy = (int)lround(server->drop_cur_y);
		int dw = (int)lround(server->drop_cur_w);
		int dh = (int)lround(server->drop_cur_h);
		float a = (float)server->drop_alpha;
		pixman_region32_t dclip;
		build_win_rounded_clip(&dclip, dx, dy, dw, dh);
		pixman_region32_intersect_rect(&dclip, &dclip, 0, 0, ob.width, ob.height);
		struct wlr_render_rect_options dbg = {
			.box = { dx, dy, dw, dh },
			.color = { 0.22f * 0.36f * a, 0.56f * 0.36f * a, 0.94f * 0.36f * a, 0.36f * a },
			.clip = &dclip,
			.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
		};
		wlr_render_pass_add_rect(pass, &dbg);
		pixman_region32_fini(&dclip);

		struct wlr_render_color dcol = {
			0.48f * 0.88f * a, 0.80f * 0.88f * a, 1.00f * 0.88f * a, 0.88f * a
		};
		int bw = 2;
		struct wlr_render_rect_options dbrd[4] = {
			{ .box = { dx + CORNER_R, dy, dw - 2 * CORNER_R, bw }, .color = dcol, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { dx + CORNER_R, dy + dh - bw, dw - 2 * CORNER_R, bw }, .color = dcol, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { dx, dy + CORNER_R, bw, dh - 2 * CORNER_R }, .color = dcol, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
			{ .box = { dx + dw - bw, dy + CORNER_R, bw, dh - 2 * CORNER_R }, .color = dcol, .blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED },
		};
		for (int i = 0; i < 4; i++) {
			if (dbrd[i].box.width > 0 && dbrd[i].box.height > 0) {
				wlr_render_pass_add_rect(pass, &dbrd[i]);
			}
		}
		still_animating = true;
	}
	/* float_tree is rendered in scene tree order above */
	render_desktop_tree(server, pass, server->fullscreen_tree, &ob, now, false);
	render_desktop_tree(server, pass, server->panel_tree, &ob, now, false);
	render_input_popups(server, pass, &ob, now);
	if (server->active_drag_icon && server->active_drag_icon->surface &&
			server->active_drag_icon->surface->mapped) {
		struct wlr_surface *dsurf = server->active_drag_icon->surface;
		struct ime_render_ctx dctx = {
			.pass = pass,
			.base_x = (int)lround(server->cursor->x) - ob.x + dsurf->current.dx,
			.base_y = (int)lround(server->cursor->y) - ob.y + dsurf->current.dy,
			.now = now,
		};
		wlr_surface_for_each_surface(dsurf, ime_render_surface_iter, &dctx);
	}

	if (server->lock_active) {
		int ly = (int)lround(server->lock_y);
		int vis_h = wo->height + ly;
		if (vis_h > 0) {
			if (server->blur_bg_tex) {
				double bw = (double)server->blur_bg_tex->width;
				double bh = (double)server->blur_bg_tex->height;
				double sh = ((double)vis_h / (double)wo->height) * bh;
				double sy0 = bh - sh;
				if (sy0 < 0.0) sy0 = 0.0;
				if (sh < 1.0) sh = 1.0;
				struct wlr_render_texture_options lbg = {
					.texture = server->blur_bg_tex,
					.src_box = { 0.0, sy0, bw, sh },
					.dst_box = { 0, 0, wo->width, vis_h },
					.filter_mode = WLR_SCALE_FILTER_BILINEAR,
					.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
				};
				wlr_render_pass_add_texture(pass, &lbg);
			}
			struct wlr_render_rect_options ldim = {
				.box = { 0, 0, wo->width, vis_h },
				.color = { 0.05f, 0.07f, 0.10f, 0.28f },
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_rect(pass, &ldim);
			ensure_lock_clock_tex(server);
			if (server->lock_clock_tex) {
				int cx = (wo->width - server->lock_clock_w) / 2;
				int cy = ly + (int)(wo->height * 0.22);
				struct wlr_render_texture_options copt = {
					.texture = server->lock_clock_tex,
					.dst_box = { cx, cy, server->lock_clock_w, server->lock_clock_h },
					.filter_mode = WLR_SCALE_FILTER_NEAREST,
					.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				};
				wlr_render_pass_add_texture(pass, &copt);
			}
			render_lock_cava_tex(server, wo->width);
			if (server->lock_cava_tex) {
				int wave_h = server->lock_cava_h;
				pixman_region32_t lock_clip;
				pixman_region32_init_rect(&lock_clip, 0, 0, wo->width, vis_h);
				struct wlr_render_texture_options wopt = {
					.texture = server->lock_cava_tex,
					.dst_box = { 0, vis_h - wave_h, wo->width, wave_h },
					.clip = &lock_clip,
					.filter_mode = WLR_SCALE_FILTER_BILINEAR,
					.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
				};
				wlr_render_pass_add_texture(pass, &wopt);
				pixman_region32_fini(&lock_clip);
			}
		}
	}

	ensure_screen_corner_textures(server);
	const int sc_sz = 8;
	const int scx[4] = { 0, wo->width - sc_sz, 0, wo->width - sc_sz };
	const int scy[4] = { 0, 0, wo->height - sc_sz, wo->height - sc_sz };
	for (int i = 0; i < 4; i++) {
		if (server->screen_corner_tex[i]) {
			struct wlr_render_texture_options sopt = {
				.texture = server->screen_corner_tex[i],
				.dst_box = { scx[i], scy[i], sc_sz, sc_sz },
				.filter_mode = WLR_SCALE_FILTER_NEAREST,
				.blend_mode = WLR_RENDER_BLEND_MODE_PREMULTIPLIED,
			};
			wlr_render_pass_add_texture(pass, &sopt);
		}
	}

	if (!(server->screenshot_active && server->shot_freeze_pending == 1)) {
		wlr_output_add_software_cursors_to_render_pass(wo, pass, NULL);
	}
	wlr_render_pass_submit(pass);

	if (server->screenshot_active && server->shot_freeze_pending == 1 && state.buffer) {
		free_shot_frozen(server);
		server->shot_frozen_noptr = buf_to_cairo_surface(server, state.buffer);
		server->shot_frozen_noptr_tex = tex_from_cairo_surface(server, server->shot_frozen_noptr);
		server->shot_freeze_pending = 2;
		still_animating = true;
	} else if (server->screenshot_active && server->shot_freeze_pending == 2 && state.buffer) {
		server->shot_frozen_ptr = buf_to_cairo_surface(server, state.buffer);
		server->shot_frozen_ptr_tex = tex_from_cairo_surface(server, server->shot_frozen_ptr);
		server->shot_freeze_pending = 0;
		wlr_seat_pointer_clear_focus(server->seat);
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "crosshair");
		still_animating = true;
	} else if (server->pending_screenshot && state.buffer) {
		save_buffer_screenshot(server, state.buffer, &server->pending_shot_crop);
		server->pending_screenshot = false;
	}

	wlr_output_commit_state(wo, &state);
	wlr_output_state_finish(&state);
	if (lock_sw_cursor) {
		wlr_output_lock_software_cursors(wo, false);
	}
	if (still_animating) {
		wlr_output_schedule_frame(wo);
	}
}

static void output_frame(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_output *output = wl_container_of(listener, output, frame);
	struct tiny_server *server = output->server;
	struct wlr_scene_output *scene_output = wlr_scene_get_scene_output(
		server->scene, output->wlr_output);
	if (!scene_output) {
		return;
	}

	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);

	double hz = (output->wlr_output->refresh > 0)
		? ((double)output->wlr_output->refresh / 1000.0) : 60.0;
	if (hz < 30.0) hz = 30.0;
	if (hz > 240.0) hz = 240.0;
	double nom_dt = 1.0 / hz;

	double dt = nom_dt;
	if (server->anim_running && server->ov_last_ts.tv_sec != 0) {
		dt = (double)(now.tv_sec - server->ov_last_ts.tv_sec) +
			(double)(now.tv_nsec - server->ov_last_ts.tv_nsec) / 1e9;
		if (dt <= 0.0 || dt > nom_dt * 3.0) {
			dt = nom_dt;
		} else {
			double max_dt = fmin(0.033, nom_dt * 1.8);
			if (dt > max_dt) dt = max_dt;
		}
	}
	server->ov_last_ts = now;

	bool still_anim = false;
	if (server->lock_active) {
		double max_bar = 0.0;
		double max_cur = 0.0;
		double k_rise_f = 1.0 - exp(-20.0 * dt);
		double k_fall_f = 1.0 - exp(-8.5 * dt);
		double k_rise_b = 1.0 - exp(-11.0 * dt);
		double k_fall_b = 1.0 - exp(-5.0 * dt);
		for (int i = 0; i < 36; i++) {
			double t = server->cava_target[i];
			if (t > max_bar) max_bar = t;
			double kf = (t > server->cava_front[i]) ? k_rise_f : k_fall_f;
			double kb = (t > server->cava_back[i]) ? k_rise_b : k_fall_b;
			server->cava_front[i] += (t - server->cava_front[i]) * kf;
			server->cava_back[i] += (t - server->cava_back[i]) * kb;
			if (server->cava_front[i] > max_cur) max_cur = server->cava_front[i];
			if (server->cava_back[i] > max_cur) max_cur = server->cava_back[i];
		}
		double vis_tgt = (max_bar > 0.012 || max_cur > 0.015) ? 1.0 : 0.0;
		double k_vis = 1.0 - exp(-(vis_tgt > server->cava_vis_alpha ? 10.0 : 3.5) * dt);
		server->cava_vis_alpha += (vis_tgt - server->cava_vis_alpha) * k_vis;
		if (server->cava_vis_alpha < 0.004 && vis_tgt == 0.0) {
			server->cava_vis_alpha = 0.0;
		}
		if (max_bar > 0.01 || max_cur > 0.004 || server->cava_vis_alpha > 0.005) {
			still_anim = true;
		}
	}

	if (server->lock_active && server->lock_unlocking) {
		server->lock_anim_t += dt / 0.26;
		if (server->lock_anim_t >= 1.0) {
			server->lock_anim_t = 1.0;
			server->lock_active = false;
			server->lock_unlocking = false;
			server->lock_y = 0.0;
			lock_cava_stop(server);
			restore_window_focus(server);
		} else {
			double inv = 1.0 - server->lock_anim_t;
			double e = 1.0 - inv * inv * inv;
			int oh = output->wlr_output->height > 0 ? output->wlr_output->height : 1200;
			server->lock_y = server->lock_from_y + ((double)(-oh) - server->lock_from_y) * e;
			still_anim = true;
		}
	}
	{
		double alpha_tgt = server->drop_preview_active ? 1.0 : 0.0;
		if (fabs(server->drop_alpha - alpha_tgt) > 0.005) {
			double step = dt / 0.14;
			if (server->drop_alpha < alpha_tgt) {
				server->drop_alpha = fmin(alpha_tgt, server->drop_alpha + step);
			} else {
				server->drop_alpha = fmax(alpha_tgt, server->drop_alpha - step);
			}
			still_anim = true;
		} else {
			server->drop_alpha = alpha_tgt;
		}
		if (server->drop_preview_active || server->drop_alpha > 0.01) {
			double k = 1.0 - exp(-22.0 * dt);
			double dx = server->drop_to_x - server->drop_cur_x;
			double dy = server->drop_to_y - server->drop_cur_y;
			double dw = server->drop_to_w - server->drop_cur_w;
			double dh = server->drop_to_h - server->drop_cur_h;
			if (fabs(dx) > 0.4 || fabs(dy) > 0.4 || fabs(dw) > 0.4 || fabs(dh) > 0.4) {
				server->drop_cur_x += dx * k;
				server->drop_cur_y += dy * k;
				server->drop_cur_w += dw * k;
				server->drop_cur_h += dh * k;
				still_anim = true;
			} else {
				server->drop_cur_x = server->drop_to_x;
				server->drop_cur_y = server->drop_to_y;
				server->drop_cur_w = server->drop_to_w;
				server->drop_cur_h = server->drop_to_h;
			}
		}
	}
	if (server->focus_glide_active) {
		server->focus_glide_t += dt / 0.28;
		if (server->focus_glide_t >= 1.0 || !server->focus_glide_target ||
				!server->focus_glide_target->mapped || server->ws_anim_active || server->overview_active) {
			server->focus_glide_t = 1.0;
			server->focus_glide_active = false;
			server->focus_glide_target = NULL;
		} else {
			still_anim = true;
		}
	}
	if (server->close_anim_active) {
		server->close_t += dt / 0.22;
		if (server->close_t >= 1.0) {
			server->close_t = 1.0;
			clear_close_anim(server);
		} else {
			still_anim = true;
		}
	}
	struct tiny_toplevel *atl;
	wl_list_for_each(atl, &server->toplevels, link) {
		if (atl->mapped && atl->role == TINY_ROLE_WINDOW && !atl->override_redirect &&
				atl->workspace == server->current_workspace) {
			double ftgt = (atl == server->focused_toplevel) ? 1.0 : 0.0;
			if (fabs(atl->focus_anim_t - ftgt) > 0.003) {
				double fk = 1.0 - exp(-14.0 * dt);
				atl->focus_anim_t += (ftgt - atl->focus_anim_t) * fk;
				still_anim = true;
			} else {
				atl->focus_anim_t = ftgt;
			}
		}
		if (atl->open_anim) {
			atl->open_t += dt / 0.28;
			if (atl->open_t >= 1.0) {
				atl->open_t = 1.0;
				atl->open_anim = false;
			} else {
				still_anim = true;
			}
		}
		if (atl->ov_anim_active) {
			atl->ov_anim_t += dt / 0.22;
			if (atl->ov_anim_t >= 1.0) {
				atl->ov_anim_t = 1.0;
				atl->ov_anim_active = false;
			} else {
				still_anim = true;
			}
		}
		if (!atl->anim_active) continue;
		double dur = (atl->anim_dur > 0.01) ? atl->anim_dur : 0.34;
		atl->anim_t += dt / dur;
		if (atl->anim_t >= 1.0) {
			atl->anim_t = 1.0;
			atl->anim_active = false;
			atl->anim_resize = false;
			atl->anim_pos_x = (double)atl->anim_to_x;
			atl->anim_pos_y = (double)atl->anim_to_y;
			atl->anim_pos_w = (double)atl->anim_to_w;
			atl->anim_pos_h = (double)atl->anim_to_h;
			atl->anim_cur_w = 0;
			atl->anim_cur_h = 0;
			wlr_scene_node_set_position(&atl->scene_tree->node, atl->anim_to_x, atl->anim_to_y);
			continue;
		}
		double e = atl->anim_resize ? hypr_window_curve(atl->anim_t) : hypr_cushion_curve(atl->anim_t);
		double nx = atl->anim_from_x + ((double)atl->anim_to_x - atl->anim_from_x) * e;
		double ny = atl->anim_from_y + ((double)atl->anim_to_y - atl->anim_from_y) * e;
		atl->anim_pos_x = nx;
		atl->anim_pos_y = ny;
		if (atl->anim_resize) {
			double nw = atl->anim_from_w + ((double)atl->anim_to_w - atl->anim_from_w) * e;
			double nh = atl->anim_from_h + ((double)atl->anim_to_h - atl->anim_from_h) * e;
			if (nw < 64.0) nw = 64.0;
			if (nh < 64.0) nh = 64.0;
			atl->anim_pos_w = nw;
			atl->anim_pos_h = nh;
			atl->anim_cur_w = (int)lround(nw);
			atl->anim_cur_h = (int)lround(nh);
		} else {
			atl->anim_cur_w = 0;
			atl->anim_cur_h = 0;
		}
		wlr_scene_node_set_position(&atl->scene_tree->node, (int)lround(nx), (int)lround(ny));
		if (atl->anim_active) {
			still_anim = true;
		}
	}

	if (server->wp_vid_seam_tex && server->wp_vid_seam_alpha > 0.0) {
		server->wp_vid_seam_alpha -= dt / 0.55;
		if (server->wp_vid_seam_alpha <= 0.0) {
			server->wp_vid_seam_alpha = 0.0;
			wlr_texture_destroy(server->wp_vid_seam_tex);
			server->wp_vid_seam_tex = NULL;
		} else {
			still_anim = true;
		}
	}

	if (server->wp_anim_active) {
		server->wp_anim_t += dt / 0.65;
		if (server->wp_anim_t >= 1.0) {
			server->wp_anim_t = 1.0;
			server->wp_anim_active = false;
			if (server->wp_prev_tex) {
				wlr_texture_destroy(server->wp_prev_tex);
				server->wp_prev_tex = NULL;
			}
			if (server->wp_prev_blur_tex) {
				wlr_texture_destroy(server->wp_prev_blur_tex);
				server->wp_prev_blur_tex = NULL;
			}
		} else {
			still_anim = true;
		}
	}

	if (server->ws_anim_active) {
		server->ws_anim_t += dt / 0.24;
		if (server->ws_anim_t >= 1.0) {
			server->ws_anim_t = 1.0;
			server->ws_anim_active = false;
			relayout_tiled(server, false);
		} else {
			still_anim = true;
		}
	}

	double prev_t = server->overview_t;
	double tgt_t = server->overview_active ? 1.0 : 0.0;
	if (server->overview_t < tgt_t) {
		server->overview_t = fmin(tgt_t, server->overview_t + dt / 0.22);
	} else if (server->overview_t > tgt_t) {
		server->overview_t = fmax(tgt_t, server->overview_t - dt / 0.22);
	}

	bool ov_edge_scrolling = false;
	double max_scroll_ws = (server->num_workspaces > 1) ? (double)(server->num_workspaces - 1) : 0.0;
	if (server->overview_active && !server->screenshot_active && server->ov_dragging && server->ov_drag_tl && server->num_workspaces > 1) {
		struct wlr_box ob = {0};
		wlr_output_layout_get_box(server->output_layout, output->wlr_output, &ob);
		if (ob.height > 100 &&
				server->cursor->x >= (double)ob.x && server->cursor->x <= (double)(ob.x + ob.width)) {
			double rel_y = server->cursor->y - (double)ob.y;
			double zone = 48.0;
			double target_vel = 0.0;
			if (rel_y <= zone && server->overview_scroll_y > 0.0005) {
				double f = (zone - rel_y) / zone;
				if (f < 0.0) f = 0.0;
				if (f > 1.0) f = 1.0;
				double ease_f = f * f * (3.0 - 2.0 * f);
				target_vel = -(0.45 + 1.95 * ease_f);
			} else if (rel_y >= (double)ob.height - zone && server->overview_scroll_y < max_scroll_ws - 0.0005) {
				double f = (rel_y - ((double)ob.height - zone)) / zone;
				if (f < 0.0) f = 0.0;
				if (f > 1.0) f = 1.0;
				double ease_f = f * f * (3.0 - 2.0 * f);
				target_vel = 0.45 + 1.95 * ease_f;
			}
			if (target_vel != 0.0) {
				double k_vel = 1.0 - exp(-7.5 * dt);
				server->overview_scroll_vel += (target_vel - server->overview_scroll_vel) * k_vel;
				server->overview_scroll_y += server->overview_scroll_vel * dt;
				if (server->overview_scroll_y <= 0.0) {
					server->overview_scroll_y = 0.0;
					server->overview_scroll_vel = 0.0;
				} else if (server->overview_scroll_y >= max_scroll_ws) {
					server->overview_scroll_y = max_scroll_ws;
					server->overview_scroll_vel = 0.0;
				}
				int new_ws = (int)lround(server->overview_scroll_y) + 1;
				if (new_ws < 1) new_ws = 1;
				if (new_ws > server->num_workspaces) new_ws = server->num_workspaces;
				if (new_ws != server->current_workspace) {
					server->current_workspace = new_ws;
					ipc_send_window_list(server);
				}
				/* Recompute highlighted target workspace while holding cursor at edge */
				int best_ws = server->current_workspace;
				double best_dist = 1e12;
				for (int ws = 1; ws <= server->num_workspaces; ws++) {
					struct wlr_box card = {0};
					double sc = 1.0;
					overview_card_box(server, ob.x, ob.y, ob.width, ob.height, ws, &card, &sc);
					double cy = (double)card.y + (double)card.height * 0.5;
					double d = fabs(server->cursor->y - cy);
					if (server->cursor->y >= card.y - 12 &&
							server->cursor->y <= card.y + card.height + 12) {
						best_ws = ws;
						break;
					}
					if (d < best_dist) {
						best_dist = d;
						best_ws = ws;
					}
				}
				server->ov_drag_target_ws = best_ws;
				ov_edge_scrolling = true;
			}
		}
	}

	double tgt_scroll = (double)(server->current_workspace - 1);
	if (!ov_edge_scrolling) {
		double disp = server->overview_scroll_y - tgt_scroll;
		if (fabs(disp) > 0.0005 || fabs(server->overview_scroll_vel) > 0.002) {
			double omega = 9.5;
			double exp_f = exp(-omega * dt);
			double b = server->overview_scroll_vel + omega * disp;
			double new_disp = (disp + b * dt) * exp_f;
			double new_vel = (server->overview_scroll_vel - b * omega * dt) * exp_f;
			server->overview_scroll_y = tgt_scroll + new_disp;
			server->overview_scroll_vel = new_vel;
			if (server->overview_scroll_y < 0.0) {
				server->overview_scroll_y = 0.0;
				server->overview_scroll_vel = 0.0;
			} else if (server->overview_scroll_y > max_scroll_ws) {
				server->overview_scroll_y = max_scroll_ws;
				server->overview_scroll_vel = 0.0;
			}
			if (fabs(server->overview_scroll_y - tgt_scroll) < 0.0005 &&
					fabs(server->overview_scroll_vel) < 0.002) {
				server->overview_scroll_y = tgt_scroll;
				server->overview_scroll_vel = 0.0;
			}
		} else {
			server->overview_scroll_y = tgt_scroll;
			server->overview_scroll_vel = 0.0;
		}
	}

	still_anim = still_anim || ov_edge_scrolling || (fabs(server->overview_t - tgt_t) > 0.001) ||
		(fabs(server->overview_scroll_y - tgt_scroll) > 0.0005) ||
		(fabs(server->overview_scroll_vel) > 0.002);
	server->anim_running = still_anim;

	if (server->overview_active || server->overview_t > 0.001) {
		render_overview_frame(output, &now, still_anim);
		return;
	}
	if (prev_t > 0.001) {
		output->full_damage_frames = 2;
	}
	render_desktop_frame(output, &now, still_anim);
}

static void output_request_state(struct wl_listener *listener, void *data) {
	struct tiny_output *output = wl_container_of(listener, output, request_state);
	const struct wlr_output_event_request_state *event = data;
	wlr_output_commit_state(output->wlr_output, event->state);
	struct wlr_scene_output *so = output->server->scene ?
		wlr_scene_get_scene_output(output->server->scene, output->wlr_output) : NULL;
	if (so) {
		wlr_damage_ring_add_whole(&so->damage_ring);
	}
	output->full_damage_frames = 6;
	update_background(output->server);
	relayout_tiled(output->server, true);
	schedule_all_outputs(output->server);
}

static void output_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct tiny_output *output = wl_container_of(listener, output, destroy);
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	wl_list_remove(&output->link);
	free(output);
}

static void server_new_output(struct wl_listener *listener, void *data) {
	struct tiny_server *server = wl_container_of(listener, server, new_output);
	struct wlr_output *wlr_output = data;

	wlr_output_init_render(wlr_output, server->allocator, server->renderer);

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
	if (mode) {
		wlr_output_state_set_mode(&state, mode);
	} else {
		wlr_output_state_set_custom_mode(&state, 1280, 720, 0);
	}
	wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);

	if (server->saved_mode_w > 0 && server->saved_mode_h > 0) {
		apply_output_mode_dims(server, wlr_output, server->saved_mode_w,
			server->saved_mode_h, server->saved_mode_mhz);
	}

	struct tiny_output *output = calloc(1, sizeof(*output));
	output->server = server;
	output->wlr_output = wlr_output;

	output->frame.notify = output_frame;
	wl_signal_add(&wlr_output->events.frame, &output->frame);
	output->request_state.notify = output_request_state;
	wl_signal_add(&wlr_output->events.request_state, &output->request_state);
	output->destroy.notify = output_destroy;
	wl_signal_add(&wlr_output->events.destroy, &output->destroy);

	wl_list_insert(&server->outputs, &output->link);

	struct wlr_output_layout_output *l_output =
		wlr_output_layout_add_auto(server->output_layout, wlr_output);
	struct wlr_scene_output *scene_output =
		wlr_scene_output_create(server->scene, wlr_output);
	wlr_scene_output_layout_add_output(server->scene_layout, l_output, scene_output);

	update_background(server);
	relayout_tiled(server, true);
}

static void ipc_handle_line(struct tiny_server *server, const char *line) {
	if (strcmp(line, "QUIT") == 0) {
		wl_display_terminate(server->wl_display);
		return;
	}
	if (strcmp(line, "GET_OUT") == 0) {
		ipc_send_output_state(server);
		return;
	}
	if (strcmp(line, "SPAWN_TERMINAL") == 0) {
		spawn_terminal();
		return;
	}
	if (strcmp(line, "RESTORE_FOCUS") == 0) {
		restore_window_focus(server);
		return;
	}
	if (strcmp(line, "TOGGLE_OVERVIEW") == 0) {
		set_overview_active(server, !server->overview_active);
		return;
	}
	if (strcmp(line, "SCREENSHOT") == 0) {
		begin_screenshot_mode(server);
		return;
	}
	if (strcmp(line, "SCREENSHOT_NOW") == 0) {
		server->pending_shot_crop = (struct wlr_box){0};
		server->pending_screenshot = true;
		schedule_all_outputs(server);
		return;
	}
	if (strncmp(line, "WS ", 3) == 0) {
		int ws = atoi(line + 3);
		switch_workspace(server, ws);
		return;
	}
	if (strncmp(line, "FOCUS ", 6) == 0) {
		uint64_t target_id = strtoull(line + 6, NULL, 10);
		struct tiny_toplevel *tl;
		wl_list_for_each(tl, &server->toplevels, link) {
			if (tl->id == target_id && tl->mapped) {
				if (tl->workspace != server->current_workspace) {
					server->current_workspace = tl->workspace;
				}
				focus_toplevel(tl);
				break;
			}
		}
		return;
	}
	if (strncmp(line, "CLOSE ", 6) == 0) {
		uint64_t target_id = strtoull(line + 6, NULL, 10);
		struct tiny_toplevel *tl;
		wl_list_for_each(tl, &server->toplevels, link) {
			if (tl->id == target_id) {
				view_send_close(tl);
				break;
			}
		}
		return;
	}
	if (strcmp(line, "RELOAD_DESKTOP") == 0) {
		load_config(server);
		update_background(server);
		relayout_tiled(server, true);
		ipc_send_window_list(server);
		ipc_send_output_state(server);
		schedule_all_outputs(server);
		return;
	}
	if (strncmp(line, "SET_WALLPAPER ", 14) == 0) {
		const char *wp = line + 14;
		if (strcmp(wp, "none") == 0 || !wp[0]) {
			server->wallpaper_path[0] = '\0';
		} else {
			snprintf(server->wallpaper_path, sizeof(server->wallpaper_path), "%.*s",
				(int)(sizeof(server->wallpaper_path) - 1), wp);
		}
		update_background_ex(server, true);
		save_config(server);
		relayout_tiled(server, false);
		struct tiny_output *out;
		wl_list_for_each(out, &server->outputs, link) {
			struct wlr_scene_output *so = server->scene ?
				wlr_scene_get_scene_output(server->scene, out->wlr_output) : NULL;
			if (so) {
				wlr_damage_ring_add_whole(&so->damage_ring);
			}
			out->full_damage_frames = 4;
		}
		ipc_send_output_state(server);
		schedule_all_outputs(server);
		return;
	}
	if (strncmp(line, "LOCK_SCREEN", 11) == 0) {
		server->lock_active = true;
		server->lock_unlocking = false;
		server->lock_dragging = false;
		server->lock_y = 0.0;
		lock_cava_start(server);
		wlr_seat_keyboard_notify_clear_focus(server->seat);
		wlr_seat_pointer_clear_focus(server->seat);
		schedule_all_outputs(server);
		return;
	}
	if (strncmp(line, "SPAWN_PENDING", 13) == 0) {
		return;
	}
	if (strncmp(line, "SET_OUTPUT ", 11) == 0) {
		int w = 0, h = 0, mhz = 0;
		if (sscanf(line + 11, "%d %d %d", &w, &h, &mhz) >= 2 &&
				!wl_list_empty(&server->outputs)) {
			struct tiny_output *out = wl_container_of(server->outputs.next, out, link);
			if (apply_output_mode_dims(server, out->wlr_output, w, h, mhz)) {
				server->saved_mode_w = out->wlr_output->width;
				server->saved_mode_h = out->wlr_output->height;
				server->saved_mode_mhz = out->wlr_output->refresh;
				save_config(server);
				update_background(server);
				relayout_tiled(server, true);
				struct wlr_scene_output *so = server->scene ?
					wlr_scene_get_scene_output(server->scene, out->wlr_output) : NULL;
				if (so) {
					wlr_damage_ring_add_whole(&so->damage_ring);
				}
				out->full_damage_frames = 6;
				ipc_send_output_state(server);
				schedule_all_outputs(server);
			}
		}
		return;
	}
}

static int ipc_on_client_data(int fd, uint32_t mask, void *data) {
	struct tiny_ipc_client *cl = data;
	struct tiny_server *server = cl->server;
	int idx = (int)(cl - server->ipc_clients);
	if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
		ipc_close_slot(server, idx);
		return 0;
	}

	char buf[512];
	ssize_t n = read(fd, buf, sizeof(buf));
	if (n <= 0) {
		if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
			ipc_close_slot(server, idx);
		}
		return 0;
	}

	for (ssize_t i = 0; i < n; i++) {
		char c = buf[i];
		if (c == '\n') {
			cl->inbuf[cl->inlen] = '\0';
			ipc_handle_line(server, cl->inbuf);
			cl->inlen = 0;
		} else if (c != '\r' && cl->inlen < sizeof(cl->inbuf) - 1) {
			cl->inbuf[cl->inlen++] = c;
		}
	}
	return 0;
}

static int ipc_on_accept(int listen_fd, uint32_t mask, void *data) {
	(void)mask;
	struct tiny_server *server = data;
	int cfd = accept(listen_fd, NULL, NULL);
	if (cfd < 0) {
		return 0;
	}
	int flags = fcntl(cfd, F_GETFL, 0);
	if (flags >= 0) {
		fcntl(cfd, F_SETFL, flags | O_NONBLOCK);
	}
	fcntl(cfd, F_SETFD, FD_CLOEXEC);

	int slot = -1;
	for (int i = 0; i < MAX_IPC_CLIENTS; i++) {
		if (server->ipc_clients[i].fd < 0) {
			slot = i;
			break;
		}
	}
	if (slot < 0) {
		close(cfd);
		return 0;
	}
	struct tiny_ipc_client *cl = &server->ipc_clients[slot];
	cl->server = server;
	cl->fd = cfd;
	cl->inlen = 0;
	struct wl_event_loop *loop = wl_display_get_event_loop(server->wl_display);
	cl->src = wl_event_loop_add_fd(
		loop, cfd, WL_EVENT_READABLE, ipc_on_client_data, cl);
	ipc_send_window_list(server);
	ipc_send_output_state(server);
	return 0;
}

static void ipc_setup(struct tiny_server *server, const char *wl_socket) {
	const char *runtime_dir = getenv("XDG_RUNTIME_DIR");
	if (runtime_dir && runtime_dir[0]) {
		snprintf(server->ipc_sock_path, sizeof(server->ipc_sock_path),
			"%s/tiny-niri-%s.sock", runtime_dir, wl_socket);
	} else {
		snprintf(server->ipc_sock_path, sizeof(server->ipc_sock_path),
			"/tmp/tiny-niri-%d.sock", (int)getpid());
	}
	unlink(server->ipc_sock_path);

	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) {
		server->ipc_sock_path[0] = '\0';
		return;
	}
	int flags = fcntl(fd, F_GETFL, 0);
	if (flags >= 0) {
		fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	}
	fcntl(fd, F_SETFD, FD_CLOEXEC);

	struct sockaddr_un addr = {0};
	addr.sun_family = AF_UNIX;
	snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", server->ipc_sock_path);
	if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(fd, 4) < 0) {
		close(fd);
		server->ipc_sock_path[0] = '\0';
		return;
	}

	server->ipc_listen_fd = fd;
	struct wl_event_loop *loop = wl_display_get_event_loop(server->wl_display);
	server->ipc_listen_src = wl_event_loop_add_fd(
		loop, fd, WL_EVENT_READABLE, ipc_on_accept, server);
	setenv("TINY_NIRI_SOCK", server->ipc_sock_path, true);
}

static void ipc_cleanup(struct tiny_server *server) {
	server->shutting_down = true;
	if (server->bar_respawn_timer) {
		wl_event_source_remove(server->bar_respawn_timer);
		server->bar_respawn_timer = NULL;
	}
	ipc_close_client(server);
	if (server->ipc_listen_src) {
		wl_event_source_remove(server->ipc_listen_src);
		server->ipc_listen_src = NULL;
	}
	if (server->ipc_listen_fd >= 0) {
		close(server->ipc_listen_fd);
		server->ipc_listen_fd = -1;
	}
	if (server->ipc_sock_path[0]) {
		unlink(server->ipc_sock_path);
		server->ipc_sock_path[0] = '\0';
	}
}

static int handle_sigchld(int signal_number, void *data) {
	(void)signal_number;
	(void)data;
	while (waitpid(-1, NULL, WNOHANG) > 0) {
	}
	return 0;
}

static int handle_term_signal(int signal_number, void *data) {
	(void)signal_number;
	struct wl_display *display = data;
	wl_display_terminate(display);
	return 0;
}

static void cleanup_server_listeners(struct tiny_server *server) {
	wl_list_remove(&server->new_output.link);
	wl_list_remove(&server->new_input.link);
	wl_list_remove(&server->new_xdg_toplevel.link);
	wl_list_remove(&server->new_xdg_popup.link);
	wl_list_remove(&server->new_toplevel_decoration.link);
	wl_list_remove(&server->request_activate.link);
	wl_list_remove(&server->request_set_shape.link);
	wl_list_remove(&server->cursor_motion.link);
	wl_list_remove(&server->cursor_motion_absolute.link);
	wl_list_remove(&server->cursor_button.link);
	wl_list_remove(&server->cursor_axis.link);
	wl_list_remove(&server->cursor_frame.link);
	wl_list_remove(&server->request_cursor.link);
	wl_list_remove(&server->request_set_selection.link);
	wl_list_remove(&server->request_set_primary_selection.link);
	wl_list_remove(&server->request_start_drag.link);
	wl_list_remove(&server->start_drag.link);
	wl_list_remove(&server->drag_icon_destroy.link);
	if (server->xwayland) {
		wl_list_remove(&server->xwayland_ready.link);
		wl_list_remove(&server->new_xwayland_surface.link);
	}
}

int main(int argc, char *argv[]) {
	const char *startup_cmd = NULL;
	int opt;
	while ((opt = getopt(argc, argv, "s:h")) != -1) {
		switch (opt) {
		case 's':
			startup_cmd = optarg;
			break;
		default:
			fprintf(stderr, "Usage: %s [-s startup_command]\n", argv[0]);
			return 0;
		}
	}

	signal(SIGPIPE, SIG_IGN);
	wlr_log_init(WLR_INFO, NULL);

	bool nested = (getenv("WAYLAND_DISPLAY") != NULL || getenv("DISPLAY") != NULL);
	if (!nested && !getenv("DBUS_SESSION_BUS_ADDRESS") && !getenv("TINY_NIRI_DBUS_TRIED")) {
		setenv("TINY_NIRI_DBUS_TRIED", "1", true);
		char **dbus_argv = calloc((size_t)argc + 2, sizeof(char *));
		if (dbus_argv) {
			dbus_argv[0] = "dbus-run-session";
			for (int i = 0; i < argc; i++) {
				dbus_argv[i + 1] = argv[i];
			}
			dbus_argv[argc + 1] = NULL;
			execvp("dbus-run-session", dbus_argv);
			free(dbus_argv);
		}
	}
	const char *mod_override = getenv("TINY_MOD");

	struct tiny_server server = {0};
	server.ipc_listen_fd = -1;
	for (int i = 0; i < MAX_IPC_CLIENTS; i++) {
		server.ipc_clients[i].server = &server;
		server.ipc_clients[i].fd = -1;
	}
	server.cava_fd = -1;
	server.cava_pid = -1;
	server.wp_vid_fd = -1;
	server.wp_vid_pid = -1;
	server.current_workspace = 1;
	server.num_workspaces = 1;
	server.hot_corner_armed = false;
	load_config(&server);

	if (mod_override && strcmp(mod_override, "super") == 0) {
		server.mod_mask = WLR_MODIFIER_LOGO;
		server.mod_name = "Super";
	} else if (mod_override && strcmp(mod_override, "alt") == 0) {
		server.mod_mask = WLR_MODIFIER_ALT;
		server.mod_name = "Alt";
	} else if (nested) {
		server.mod_mask = WLR_MODIFIER_ALT;
		server.mod_name = "Alt (nested)";
	} else {
		server.mod_mask = WLR_MODIFIER_LOGO;
		server.mod_name = "Super";
	}

	server.wl_display = wl_display_create();
	struct wl_event_loop *loop = wl_display_get_event_loop(server.wl_display);
	struct wl_event_source *sigint_src = wl_event_loop_add_signal(
		loop, SIGINT, handle_term_signal, server.wl_display);
	struct wl_event_source *sigterm_src = wl_event_loop_add_signal(
		loop, SIGTERM, handle_term_signal, server.wl_display);
	struct wl_event_source *sigchld_src = wl_event_loop_add_signal(
		loop, SIGCHLD, handle_sigchld, NULL);

	server.backend = wlr_backend_autocreate(loop, &server.session);
	if (!server.backend) {
		wlr_log(WLR_ERROR, "Failed to create wlr_backend");
		if (sigint_src) wl_event_source_remove(sigint_src);
		if (sigterm_src) wl_event_source_remove(sigterm_src);
		if (sigchld_src) wl_event_source_remove(sigchld_src);
		wl_display_destroy(server.wl_display);
		return 1;
	}

	server.renderer = wlr_renderer_autocreate(server.backend);
	if (!server.renderer) {
		wlr_log(WLR_ERROR, "Failed to create wlr_renderer");
		return 1;
	}
	wlr_renderer_init_wl_display(server.renderer, server.wl_display);

	server.allocator = wlr_allocator_autocreate(server.backend, server.renderer);
	if (!server.allocator) {
		wlr_log(WLR_ERROR, "Failed to create wlr_allocator");
		return 1;
	}

	server.compositor = wlr_compositor_create(server.wl_display, 5, server.renderer);
	wlr_subcompositor_create(server.wl_display);
	wlr_data_device_manager_create(server.wl_display);
	wlr_data_control_manager_v1_create(server.wl_display);
	wlr_primary_selection_v1_device_manager_create(server.wl_display);
	wlr_viewporter_create(server.wl_display);
	wlr_fractional_scale_manager_v1_create(server.wl_display, 1);

	server.output_layout = wlr_output_layout_create(server.wl_display);
	wlr_xdg_output_manager_v1_create(server.wl_display, server.output_layout);
	wl_list_init(&server.outputs);
	server.new_output.notify = server_new_output;
	wl_signal_add(&server.backend->events.new_output, &server.new_output);

	server.scene = wlr_scene_create();
	server.scene_layout = wlr_scene_attach_output_layout(server.scene, server.output_layout);
	server.bg_tree = wlr_scene_tree_create(&server.scene->tree);
	server.tiled_tree = wlr_scene_tree_create(&server.scene->tree);
	server.float_tree = wlr_scene_tree_create(&server.scene->tree);
	server.panel_tree = wlr_scene_tree_create(&server.scene->tree);
	server.fullscreen_tree = wlr_scene_tree_create(&server.scene->tree);
	server.shot_tree = wlr_scene_tree_create(&server.scene->tree);
	static const float shot_dim[4] = {0.0f, 0.0f, 0.0f, 0.46f};
	static const float shot_brd[4] = {1.0f, 1.0f, 1.0f, 0.95f};
	for (int i = 0; i < 4; i++) {
		server.shot_scrim[i] = wlr_scene_rect_create(server.shot_tree, 0, 0, shot_dim);
		server.shot_border[i] = wlr_scene_rect_create(server.shot_tree, 0, 0, shot_brd);
	}
	wlr_scene_node_set_enabled(&server.shot_tree->node, false);
	server.bg_rect = wlr_scene_rect_create(server.bg_tree, 1280, 720, COLOR_BG);

	wl_list_init(&server.toplevels);
	server.xdg_shell = wlr_xdg_shell_create(server.wl_display, 6);
	server.new_xdg_toplevel.notify = server_new_xdg_toplevel;
	wl_signal_add(&server.xdg_shell->events.new_toplevel, &server.new_xdg_toplevel);
	server.new_xdg_popup.notify = server_new_xdg_popup;
	wl_signal_add(&server.xdg_shell->events.new_popup, &server.new_xdg_popup);

	server.xdg_decoration_mgr = wlr_xdg_decoration_manager_v1_create(server.wl_display);
	server.new_toplevel_decoration.notify = server_new_toplevel_decoration;
	wl_signal_add(&server.xdg_decoration_mgr->events.new_toplevel_decoration,
		&server.new_toplevel_decoration);

	server.xdg_activation = wlr_xdg_activation_v1_create(server.wl_display);
	server.request_activate.notify = xdg_activation_handle_request;
	wl_signal_add(&server.xdg_activation->events.request_activate, &server.request_activate);

	server.cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(server.cursor, server.output_layout);
	server.cursor_mgr = wlr_xcursor_manager_create(NULL, 24);
	wlr_xcursor_manager_load(server.cursor_mgr, 1);

	server.cursor_shape_mgr = wlr_cursor_shape_manager_v1_create(server.wl_display, 1);
	server.request_set_shape.notify = cursor_shape_handle_set;
	wl_signal_add(&server.cursor_shape_mgr->events.request_set_shape, &server.request_set_shape);

	server.cursor_mode = TINY_CURSOR_PASSTHROUGH;
	server.cursor_motion.notify = server_cursor_motion;
	wl_signal_add(&server.cursor->events.motion, &server.cursor_motion);
	server.cursor_motion_absolute.notify = server_cursor_motion_absolute;
	wl_signal_add(&server.cursor->events.motion_absolute, &server.cursor_motion_absolute);
	server.cursor_button.notify = server_cursor_button;
	wl_signal_add(&server.cursor->events.button, &server.cursor_button);
	server.cursor_axis.notify = server_cursor_axis;
	wl_signal_add(&server.cursor->events.axis, &server.cursor_axis);
	server.cursor_frame.notify = server_cursor_frame;
	wl_signal_add(&server.cursor->events.frame, &server.cursor_frame);

	wl_list_init(&server.keyboards);
	server.new_input.notify = server_new_input;
	wl_signal_add(&server.backend->events.new_input, &server.new_input);

	server.seat = wlr_seat_create(server.wl_display, "seat0");
	server.request_cursor.notify = seat_request_cursor;
	wl_signal_add(&server.seat->events.request_set_cursor, &server.request_cursor);
	server.request_set_selection.notify = seat_request_set_selection;
	wl_signal_add(&server.seat->events.request_set_selection, &server.request_set_selection);
	server.request_set_primary_selection.notify = seat_request_set_primary_selection;
	wl_signal_add(&server.seat->events.request_set_primary_selection,
		&server.request_set_primary_selection);
	wl_list_init(&server.drag_icon_destroy.link);
	server.request_start_drag.notify = seat_request_start_drag;
	wl_signal_add(&server.seat->events.request_start_drag, &server.request_start_drag);
	server.start_drag.notify = seat_start_drag;
	wl_signal_add(&server.seat->events.start_drag, &server.start_drag);
	server.seat_kb_focus_change.notify = seat_handle_kb_focus_change;
	wl_signal_add(&server.seat->keyboard_state.events.focus_change,
		&server.seat_kb_focus_change);

	wl_list_init(&server.text_inputs);
	wl_list_init(&server.input_popups);
	server.text_input_mgr = wlr_text_input_manager_v3_create(server.wl_display);
	server.new_text_input.notify = server_new_text_input;
	wl_signal_add(&server.text_input_mgr->events.new_text_input, &server.new_text_input);

	server.input_method_mgr = wlr_input_method_manager_v2_create(server.wl_display);
	server.new_input_method.notify = server_new_input_method;
	wl_signal_add(&server.input_method_mgr->events.new_input_method, &server.new_input_method);

	server.virtual_kb_mgr = wlr_virtual_keyboard_manager_v1_create(server.wl_display);
	server.new_virtual_keyboard.notify = server_new_virtual_keyboard;
	wl_signal_add(&server.virtual_kb_mgr->events.new_virtual_keyboard,
		&server.new_virtual_keyboard);

	server.xwayland = wlr_xwayland_create(server.wl_display, server.compositor, true);
	if (server.xwayland) {
		server.xwayland_ready.notify = server_xwayland_ready;
		wl_signal_add(&server.xwayland->events.ready, &server.xwayland_ready);
		server.new_xwayland_surface.notify = server_new_xwayland_surface;
		wl_signal_add(&server.xwayland->events.new_surface, &server.new_xwayland_surface);
	}

	int ret = 0;
	const char *socket = wl_display_add_socket_auto(server.wl_display);
	if (!socket) {
		wlr_log(WLR_ERROR, "Failed to add Wayland display socket");
		ret = 1;
		goto cleanup;
	}

	if (!wlr_backend_start(server.backend)) {
		wlr_log(WLR_ERROR, "Failed to start wlr_backend");
		ret = 1;
		goto cleanup;
	}

	setenv("WAYLAND_DISPLAY", socket, true);
	setenv("XDG_CURRENT_DESKTOP", "niri", 0);
	setenv("GDK_BACKEND", "wayland,x11", 0);
	setenv("QT_QPA_PLATFORM", "wayland;xcb", 0);
	setenv("GTK_IM_MODULE", "fcitx", 0);
	setenv("QT_IM_MODULE", "fcitx", 0);
	setenv("XMODIFIERS", "@im=fcitx", 0);
	setenv("SDL_IM_MODULE", "fcitx", 0);
	if (server.xwayland && server.xwayland->display_name) {
		setenv("DISPLAY", server.xwayland->display_name, true);
	} else {
		unsetenv("DISPLAY");
	}
	if (!nested && getenv("DBUS_SESSION_BUS_ADDRESS")) {
		spawn_cmd("dbus-update-activation-environment --systemd "
			"WAYLAND_DISPLAY DISPLAY XDG_CURRENT_DESKTOP GDK_BACKEND "
			"QT_QPA_PLATFORM GTK_IM_MODULE QT_IM_MODULE XMODIFIERS SDL_IM_MODULE >/dev/null 2>&1");
	}
	ipc_setup(&server, socket);
	wlr_log(WLR_INFO, "tiny-niri running on WAYLAND_DISPLAY=%s DISPLAY=%s (Mod = %s)",
		socket,
		(server.xwayland && server.xwayland->display_name) ? server.xwayland->display_name : "none",
		server.mod_name);

	spawn_bar();
	if (startup_cmd) {
		spawn_cmd(startup_cmd);
	}

	wl_display_run(server.wl_display);

cleanup:
	server.shutting_down = true;
	if (sigint_src) {
		wl_event_source_remove(sigint_src);
	}
	if (sigterm_src) {
		wl_event_source_remove(sigterm_src);
	}
	if (sigchld_src) {
		wl_event_source_remove(sigchld_src);
	}
	ipc_cleanup(&server);
	wl_display_destroy_clients(server.wl_display);
	if (server.xwayland) {
		wlr_xwayland_destroy(server.xwayland);
	}
	cleanup_server_listeners(&server);
	stop_video_wallpaper(&server);
	lock_cava_stop(&server);
	destroy_overview_textures(&server);
	wlr_scene_node_destroy(&server.scene->tree.node);
	wlr_xcursor_manager_destroy(server.cursor_mgr);
	wlr_cursor_destroy(server.cursor);
	wlr_allocator_destroy(server.allocator);
	wlr_renderer_destroy(server.renderer);
	wlr_backend_destroy(server.backend);
	wl_display_destroy(server.wl_display);
	return ret;
}
