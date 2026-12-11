#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <cairo.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <gio/gunixinputstream.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <libgen.h>
#include <librsvg/rsvg.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define MAX_WORKSPACES 9
#define PILL_H 38
#define WS_PILL_H 38.0
#define WS_PAD_X 3.5
#define WS_SEG_W 35.0
#define WS_GLOW_PAD_X 4.0
#define WS_GLOW_PAD_Y 4.0
#define WS_AREA_H ((int)(WS_PILL_H + WS_GLOW_PAD_Y * 2.0))
#define WS_GLIDE_US 500000
#define WS_HOVER_US 320000

#define MAX_OUT_MODES 64
#define DISP_MIN_W 800
#define DISP_MAX_W 3840
#define DISP_MIN_H 600
#define DISP_MAX_H 2160
#define DISP_MIN_HZ 30
#define DISP_MAX_HZ 240

enum island_page {
	ISLAND_NONE = 0,
	ISLAND_LAUNCHER,
	ISLAND_NETWORK,
	ISLAND_BLUETOOTH,
	ISLAND_AUDIO,
	ISLAND_MEDIA,
	ISLAND_CLOCK,
	ISLAND_POWER,
	ISLAND_HOME,
	ISLAND_WALLPAPER,
};

enum anim_phase {
	ANIM_HIDDEN = 0,
	ANIM_OPENING,
	ANIM_OPEN,
	ANIM_CLOSING,
};

struct out_mode_entry {
	int w, h, mhz;
};

struct m3_palette {
	double surface[3];
	double surface_container[3];
	double surface_container_high[3];
	double surface_container_highest[3];
	double primary[3];
	double on_primary[3];
	double primary_container[3];
	double on_primary_container[3];
	double secondary_container[3];
	double tertiary[3];
	double on_surface[3];
	double on_surface_variant[3];
};

enum icon_color_role {
	ICON_ON_SURFACE = 0,
	ICON_ON_SURFACE_VAR,
	ICON_ON_PRIMARY,
	ICON_ON_PRIMARY_CONT,
	ICON_PRIMARY,
	ICON_ERR,
	ICON_ARCH,
	ICON_MEDIA_BAR,
	ICON_MEDIA_PLAY,
	ICON_VOL_BAR,
	ICON_VOL_MUTE,
	ICON_MOON,
	ICON_SUN,
};

struct bar_app {
	GtkApplication *gtk_app;
	GtkWidget *bar_win;
	GtkWidget *bar_root;
	GtkCssProvider *css_provider;
	bool is_light_theme;
	bool theme_scheme_initialized;
	bool last_applied_light_theme;
	double theme_light_blend;
	double theme_light_blend_from;
	double seed_r, seed_g, seed_b;
	struct m3_palette m3;
	struct m3_palette m3_from;
	struct m3_palette m3_to;
	gint64 theme_anim_start_us;
	guint theme_tick_id;
	int theme_icon_step;
	GtkWidget *vec_icons[64];
	int num_vec_icons;

	/* Left group */
	GtkWidget *arch_btn;
	GtkWidget *arch_img;
	bool arch_hovered;
	GtkWidget *bt_btn;
	GtkWidget *bt_img;
	GtkWidget *media_btn;
	GtkWidget *media_img;
	GtkWidget *media_lbl;

	/* Center group */
	GtkWidget *clock_btn;
	GtkWidget *ws_area;

	/* Right group */
	GtkWidget *wifi_btn;
	GtkWidget *wifi_img;
	GtkWidget *wifi_lbl;
	GtkWidget *vol_btn;
	GtkWidget *vol_lbl;
	GtkWidget *vol_img;
	GtkWidget *bat_btn;
	GtkWidget *bat_img;
	GtkWidget *bat_lbl;
	GtkWidget *power_btn;
	GtkWidget *pwr_img;

	/* Unified Dynamic Island overlay */
	GtkWidget *island_win;
	GtkWidget *island_fixed;
	GtkWidget *island_bg_area;
	GtkWidget *island_card;
	GtkWidget *island_stack;
	enum island_page island_page;
	enum anim_phase island_phase;
	double isl_x, isl_y, isl_w, isl_h, isl_r, isl_alpha;
	double isl_tx, isl_ty, isl_tw, isl_th, isl_tr;
	double isl_cw, isl_ch;
	double isl_vx, isl_vy, isl_vw, isl_vh;
	double isl_anchor_cx;
	gint64 isl_last_us;
	guint isl_tick_id;

	/* Launcher */
	GtkWidget *search_entry;
	GtkWidget *running_scroll;
	GtkWidget *running_box;
	GtkWidget *flow_box;
	const char *cat_filter;
	/* Wallpaper Picker */
	GtkWidget *wp_search_entry;
	GtkWidget *wp_flow_box;
	GtkWidget *wp_up_btn;
	char *wp_active_path;
	char *wp_dir;
	guint wp_load_gen;
	bool wp_loaded;
	GtkWidget *cat_btns[4];
	int prewarm_idx;
	guint prewarm_id;

	/* Network & Bluetooth */
	GtkWidget *conn_seg_wifi;
	GtkWidget *conn_seg_bt;
	GtkWidget *conn_sub_stack;
	GtkWidget *net_status_lbl;
	GtkWidget *net_detail_lbl;
	GtkWidget *net_wifi_detail_lbl;
	GtkWidget *net_wifi_sw;
	GtkWidget *net_wifi_list;
	GtkWidget *net_wifi_status_lbl;
	GtkWidget *net_wifi_pw_box;
	GtkWidget *net_wifi_pw_title;
	GtkWidget *net_wifi_pw_entry;
	GtkWidget *net_wifi_pw_btn;
	char wifi_pending_ssid[128];
	bool wifi_conn_busy;
	bool net_sw_updating;
	GtkWidget *bt_detail_lbl;
	GtkWidget *bt_status_lbl;
	GtkWidget *bt_sw;
	GtkWidget *bt_list;
	bool bt_sw_updating;
	bool bt_action_busy;

	/* Audio */
	GtkWidget *audio_pct_lbl;
	GtkWidget *audio_mute_btn;
	GtkWidget *audio_mute_img;
	GtkWidget *audio_mic_btn;
	GtkWidget *audio_scale;
	GtkWidget *audio_sinks_box;
	bool audio_scale_updating;
	int cur_vol_pct;
	bool cur_vol_muted;

#define EQ_BANDS 15
#define EQ_BARS 29

	/* Media */
	GtkWidget *media_title_lbl;
	GtkWidget *media_sub_lbl;
	GtkWidget *media_cover_bar;
	GtkWidget *media_cover_isl;
	GtkWidget *media_disc_isl;
	GdkTexture *media_art_tex;
	char media_art_url[512];
	char media_artist_str[128];

	/* Control Center Home & Telemetry History */
	GtkWidget *home_user_lbl;
	GtkWidget *home_uptime_lbl;
	GtkWidget *home_cpu_lbl;
	GtkWidget *home_ram_lbl;
	GtkWidget *home_chart_area;
	double cpu_hist[36];
	double ram_hist[36];
	int hist_count;

	/* Left-edge Slide-out Drawing Pad */
	GtkWidget *draw_win;
	GtkWidget *draw_fixed;
	GtkWidget *draw_card;
	GtkWidget *draw_stack;
	GtkWidget *draw_apps_flow;
	GtkWidget *hotkeys_win;
	GtkWidget *hotkeys_fixed;
	GtkWidget *hotkeys_card;
	bool hotkeys_open;
	GtkWidget *draw_canvas;
	GtkWidget *draw_size_lbl;
	GtkWidget *draw_size_pop;
	GtkWidget *draw_color_pop;
	GtkWidget *draw_sv_area;
	GtkWidget *draw_hue_area;
	GtkWidget *draw_color_dot;
	double draw_hue, draw_sat, draw_val;
	bool draw_open;
	double draw_x, draw_y, draw_w, draw_h;
	double draw_tx, draw_ty, draw_tw, draw_th;
	double draw_vx, draw_vy, draw_vw, draw_vh;
	double draw_anchor_y;
	double draw_tab_drag_y0;
	bool draw_tab_dragged;
	bool draw_tab_dragging;
	guint draw_tick_id;
	gint64 draw_last_us;
	GArray *draw_strokes;
	int draw_cur_stroke;
	double draw_color[3];
	double draw_brush_w;
	bool draw_eraser;
	GtkWidget *media_play_img;
	GtkWidget *media_eq_area;
	double eq_phase;
	guint eq_tick_id;
	GSubprocess *eq_proc;
	int eq_fd;
	guint eq_fd_src;
	char eq_line_buf[512];
	int eq_line_len;
	double eq_bars[EQ_BARS];
	double eq_target[EQ_BARS];
	bool eq_has_audio;
	gint64 eq_last_us;

	/* Clock & System Telemetry */
	GtkWidget *clock_hero_lbl;
	GtkWidget *clock_date_lbl;
	GtkWidget *clock_sub_stack;
	GtkWidget *clock_tank_area;
	bool clock_cal_view;
	double tank_phase;
	guint tank_tick_id;
	gint64 tank_last_us;
	double cpu_pct;
	double ram_gb;
	double ram_pct;
	double temp_c;
	bool has_temp;
	uint64_t prev_cpu_total;
	uint64_t prev_cpu_idle;

	/* Win11-style Clean Desktop Right-Click Menu */
	GtkWidget *menu_win;
	GtkWidget *menu_fixed;
	GtkWidget *menu_bg_area;
	GtkWidget *menu_card;
	GtkWidget *menu_stack;
	enum anim_phase menu_phase;
	double menu_x, menu_y, menu_w, menu_h, menu_alpha, menu_scale;
	double menu_tx, menu_ty, menu_tw, menu_th;
	double menu_vw, menu_vh, menu_vscale;
	gint64 menu_last_us;
	guint menu_tick_id;

	GtkWidget *menu_out_badge;
	GtkWidget *menu_w_spin;
	GtkWidget *menu_h_spin;
	GtkWidget *menu_hz_spin;
	GtkWidget *menu_moon_btn;
	GtkWidget *menu_sun_btn;
	GtkWidget *menu_moon_img;
	GtkWidget *menu_sun_img;

	/* Output state */
	char out_name[64];
	int out_w, out_h, out_mhz;
	struct out_mode_entry out_modes[MAX_OUT_MODES];
	int num_out_modes;
	struct out_mode_entry pending_modes[MAX_OUT_MODES];
	int num_pending_modes;

	/* Cached Rsvg handles & workspace Cairo surfaces */
	RsvgHandle *h_arch;
	RsvgHandle *h_bt;
	RsvgHandle *h_wifi;
	RsvgHandle *h_bat;
	RsvgHandle *h_search;
	RsvgHandle *h_hp;
	RsvgHandle *h_power;
	RsvgHandle *h_play;
	RsvgHandle *h_pause;
	RsvgHandle *h_vol;
	RsvgHandle *h_mute;
	RsvgHandle *h_moon;
	RsvgHandle *h_sun;
	cairo_surface_t *surf_ws_inactive[MAX_WORKSPACES];
	cairo_surface_t *surf_ws_active[MAX_WORKSPACES];
	int surf_ws_w[MAX_WORKSPACES];
	int surf_ws_h[MAX_WORKSPACES];

	/* Glass-glider workspace animation (cc.html timing) */
	int num_workspaces;
	int active_ws;
	int occupied_mask;
	int hover_ws;
	bool ws_pill_hovered;
	double ws_hover_t;
	double glider_x;
	double glider_from_x;
	double glider_prog;
	gint64 glider_start_us;
	gint64 ws_last_tick_us;
	guint ws_tick_id;

	bool bt_connected;
	bool media_playing;
	bool clock_detailed;
	bool async_busy;
	bool detail_busy;

	char assets_dir[1024];
	char media_track_str[256];

	/* IPC */
	int ipc_fd;
	GIOChannel *ipc_chan;
	GString *ipc_buf;
	bool collecting_wins;
	GPtrArray *pending_wins;
	char *last_wins_sig;
};

struct win_entry {
	char *id;
	bool focused;
	int ws;
	char *app_id;
	char *title;
};

struct launcher_item {
	GAppInfo *app;
	char *search_haystack;
	char *cats_lower;
};

/* --- Crisp Rounded Vector Symbols --- */

static const char *SVG_PLAY =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
	"<path fill='#000' d='M8 5.5v13l10-6.5L8 5.5z'/></svg>";

static const char *SVG_PAUSE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
	"<rect fill='#000' x='6' y='5' width='4.2' height='14' rx='1.5'/>"
	"<rect fill='#000' x='13.8' y='5' width='4.2' height='14' rx='1.5'/></svg>";

static const char *SVG_PREV =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
	"<rect fill='#000' x='5.5' y='6' width='2.4' height='12' rx='1.2'/>"
	"<path fill='#000' d='M18.5 6.5v11L9.5 12l9-5.5z'/></svg>";

static const char *SVG_NEXT =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
	"<rect fill='#000' x='16.1' y='6' width='2.4' height='12' rx='1.2'/>"
	"<path fill='#000' d='M5.5 6.5v11l9-5.5-9-5.5z'/></svg>";

static const char *SVG_HEADPHONES =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M3 14h3a2 2 0 0 1 2 2v3a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-7a9 9 0 0 1 18 0v7"
	"a2 2 0 0 1-2 2h-1a2 2 0 0 1-2-2v-3a2 2 0 0 1 2-2h3'/></svg>";

static const char *SVG_POWER =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.1' stroke-linecap='round'>"
	"<path d='M12 3v9'/><path d='M18.36 6.64a9 9 0 1 1-12.73 0'/></svg>";

static const char *SVG_REFRESH =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M21 12a9 9 0 1 1-2.64-6.36'/><polyline points='21 3 21 9 15 9'/></svg>";

static const char *SVG_DISPLAY =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='1.9' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='3' y='4' width='18' height='12' rx='2.2'/>"
	"<path d='M8 20h8M12 16v4'/></svg>";

static const char *SVG_WALLPAPER =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='1.9' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='3' y='4' width='18' height='16' rx='2.5'/>"
	"<circle cx='8.5' cy='9.5' r='1.5'/>"
	"<path d='M21 15l-4.5-4.5L7 20'/></svg>";

static const char *SVG_TERMINAL =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='3' y='4' width='18' height='16' rx='2.5'/>"
	"<polyline points='8 10 11 12.5 8 15'/><line x1='13' y1='15' x2='16.5' y2='15'/></svg>";

static const char *SVG_APPS =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
	"<rect fill='#000' x='4' y='4' width='6.5' height='6.5' rx='2'/>"
	"<rect fill='#000' x='13.5' y='4' width='6.5' height='6.5' rx='2'/>"
	"<rect fill='#000' x='4' y='13.5' width='6.5' height='6.5' rx='2'/>"
	"<rect fill='#000' x='13.5' y='13.5' width='6.5' height='6.5' rx='2'/></svg>";

static const char *SVG_CHEVRON_R =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.1' stroke-linecap='round' stroke-linejoin='round'>"
	"<polyline points='9 6 15 12 9 18'/></svg>";

static const char *SVG_CHEVRON_L =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.1' stroke-linecap='round' stroke-linejoin='round'>"
	"<polyline points='15 6 9 12 15 18'/></svg>";

static const char *SVG_VOL =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5' fill='#000'/>"
	"<path d='M15.5 8.5a5 5 0 0 1 0 7'/><path d='M18.5 6a8.5 8.5 0 0 1 0 12'/></svg>";

static const char *SVG_MUTE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<polygon points='11 5 6 9 2 9 2 15 6 15 11 19 11 5' fill='#000'/>"
	"<line x1='22' y1='9' x2='16' y2='15'/><line x1='16' y1='9' x2='22' y2='15'/></svg>";

static const char *SVG_MIC =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='9' y='3' width='6' height='11' rx='3'/>"
	"<path d='M5 11a7 7 0 0 0 14 0'/><line x1='12' y1='18' x2='12' y2='21'/></svg>";

static const char *SVG_CAL =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='3' y='5' width='18' height='16' rx='2.5'/>"
	"<line x1='3' y1='10' x2='21' y2='10'/>"
	"<line x1='8' y1='3' x2='8' y2='6'/><line x1='16' y1='3' x2='16' y2='6'/></svg>";

static const char *SVG_MUSIC =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M9 18V6l11-2v12'/><circle cx='6' cy='18' r='3'/><circle cx='17' cy='16' r='3'/></svg>";

static const char *SVG_MOON =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
	"<path fill='#000' d='M20.8 13.6A8.6 8.6 0 0 1 10.4 3.2a8.8 8.8 0 1 0 10.4 10.4z'/></svg>";

static const char *SVG_SUN =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'>"
	"<circle cx='12' cy='12' r='4' fill='#000'/>"
	"<path d='M12 2.4v2.3M12 19.3v2.3M5.1 5.1l1.7 1.7M17.2 17.2l1.7 1.7"
	"M2.4 12h2.3M19.3 12h2.3M5.1 18.9l1.7-1.7M17.2 6.8l1.7-1.7'/></svg>";

static const char *SVG_CHECK =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.4' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M5 12.5l4.5 4.5L19 7.5'/></svg>";

static const char *SVG_FOLDER =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='#000'>"
	"<path d='M3 6a2 2 0 0 1 2-2h4.6a2 2 0 0 1 1.6.8l1.2 1.6H19a2 2 0 0 1 2 2v9.6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6z'/></svg>";

static double clamp_d(double v, double lo, double hi) {
	return v < lo ? lo : (v > hi ? hi : v);
}

static double lerp_d(double a, double b, double t) {
	return a + (b - a) * t;
}

static void hsl_to_rgb(double h_deg, double s, double l, double out[3]) {
	double h = fmod(h_deg, 360.0);
	if (h < 0.0) h += 360.0;
	double c = (1.0 - fabs(2.0 * l - 1.0)) * s;
	double x = c * (1.0 - fabs(fmod(h / 60.0, 2.0) - 1.0));
	double m = l - c * 0.5;
	double r = 0, g = 0, b = 0;
	if (h < 60.0) { r = c; g = x; }
	else if (h < 120.0) { r = x; g = c; }
	else if (h < 180.0) { g = c; b = x; }
	else if (h < 240.0) { g = x; b = c; }
	else if (h < 300.0) { r = x; b = c; }
	else { r = c; b = x; }
	out[0] = clamp_d(r + m, 0.0, 1.0);
	out[1] = clamp_d(g + m, 0.0, 1.0);
	out[2] = clamp_d(b + m, 0.0, 1.0);
}

static double rgb_to_hue(double r, double g, double b) {
	double mx = fmax(r, fmax(g, b));
	double mn = fmin(r, fmin(g, b));
	double d = mx - mn;
	if (d < 1e-5) return 262.0; /* Default M3 lavender-slate hue */
	double h = 0.0;
	if (mx == r) h = fmod((g - b) / d + 6.0, 6.0);
	else if (mx == g) h = (b - r) / d + 2.0;
	else h = (r - g) / d + 4.0;
	return h * 60.0;
}

static void compute_m3_palette(struct m3_palette *p, double sr, double sg, double sb,
		bool is_light) {
	double hue = rgb_to_hue(sr, sg, sb);
	if (is_light) {
		hsl_to_rgb(hue, 0.22, 0.97, p->surface);
		hsl_to_rgb(hue, 0.24, 0.94, p->surface_container);
		hsl_to_rgb(hue, 0.24, 0.90, p->surface_container_high);
		hsl_to_rgb(hue, 0.22, 0.85, p->surface_container_highest);
		hsl_to_rgb(hue, 0.58, 0.43, p->primary);
		p->on_primary[0] = 1.0; p->on_primary[1] = 1.0; p->on_primary[2] = 1.0;
		hsl_to_rgb(hue, 0.68, 0.88, p->primary_container);
		hsl_to_rgb(hue, 0.55, 0.16, p->on_primary_container);
		hsl_to_rgb(hue, 0.30, 0.87, p->secondary_container);
		hsl_to_rgb(fmod(hue + 48.0, 360.0), 0.52, 0.44, p->tertiary);
		hsl_to_rgb(hue, 0.14, 0.13, p->on_surface);
		hsl_to_rgb(hue, 0.12, 0.36, p->on_surface_variant);
	} else {
		hsl_to_rgb(hue, 0.14, 0.09, p->surface);
		hsl_to_rgb(hue, 0.16, 0.13, p->surface_container);
		hsl_to_rgb(hue, 0.17, 0.18, p->surface_container_high);
		hsl_to_rgb(hue, 0.15, 0.24, p->surface_container_highest);
		hsl_to_rgb(hue, 0.72, 0.79, p->primary);
		hsl_to_rgb(hue, 0.52, 0.16, p->on_primary);
		hsl_to_rgb(hue, 0.42, 0.27, p->primary_container);
		hsl_to_rgb(hue, 0.76, 0.89, p->on_primary_container);
		hsl_to_rgb(hue, 0.24, 0.25, p->secondary_container);
		hsl_to_rgb(fmod(hue + 48.0, 360.0), 0.58, 0.78, p->tertiary);
		hsl_to_rgb(hue, 0.12, 0.91, p->on_surface);
		hsl_to_rgb(hue, 0.13, 0.68, p->on_surface_variant);
	}
}

static void rgb_css(char *buf, size_t cap, const double c[3], double alpha) {
	int r = (int)lround(c[0] * 255.0);
	int g = (int)lround(c[1] * 255.0);
	int b = (int)lround(c[2] * 255.0);
	if (alpha >= 0.999) {
		snprintf(buf, cap, "#%02x%02x%02x", r, g, b);
	} else {
		snprintf(buf, cap, "rgba(%d, %d, %d, %.3f)", r, g, b, alpha);
	}
}

static cairo_surface_t *render_text_to_surface(const char *txt,
		int logical_w, int logical_h, double r, double g, double b);

static void rebuild_ws_surfaces(struct bar_app *app) {
	const double *inact = app->m3.on_surface_variant;
	const double *act = app->m3.on_primary;

	for (int i = 0; i < MAX_WORKSPACES; i++) {
		if (app->surf_ws_inactive[i]) cairo_surface_destroy(app->surf_ws_inactive[i]);
		if (app->surf_ws_active[i]) cairo_surface_destroy(app->surf_ws_active[i]);
		app->surf_ws_inactive[i] = NULL;
		app->surf_ws_active[i] = NULL;

		char lbl[4];
		snprintf(lbl, sizeof(lbl), "%d", i + 1);
		app->surf_ws_inactive[i] = render_text_to_surface(lbl, 22, 20, inact[0], inact[1], inact[2]);
		app->surf_ws_active[i] = render_text_to_surface(lbl, 22, 20, act[0], act[1], act[2]);
		app->surf_ws_w[i] = 22;
		app->surf_ws_h[i] = 20;
	}

	if (app->ws_area) {
		gtk_widget_queue_draw(app->ws_area);
	}
}

static void apply_m3_theme_css_pal(struct bar_app *app, const struct m3_palette *m) {
	if (!app->css_provider) return;
	char sc[40], sch[40], schi[40], pri[40], onpri[40], pric[40], onpric[40];
	char ons[40], onsv[40], sc_hi[40];
	const char *sep_rgba = app->is_light_theme
		? "rgba(0, 0, 0, 0.08)" : "rgba(255, 255, 255, 0.07)";
	rgb_css(sc, sizeof(sc), m->surface_container, 0.94);
	rgb_css(sch, sizeof(sch), m->surface_container_high, 0.98);
	rgb_css(sc_hi, sizeof(sc_hi), m->surface_container_high, 0.85);
	rgb_css(schi, sizeof(schi), m->surface_container_highest, 1.0);
	rgb_css(pri, sizeof(pri), m->primary, 1.0);
	rgb_css(onpri, sizeof(onpri), m->on_primary, 1.0);
	rgb_css(pric, sizeof(pric), m->primary_container, 1.0);
	rgb_css(onpric, sizeof(onpric), m->on_primary_container, 1.0);
	rgb_css(ons, sizeof(ons), m->on_surface, 1.0);
	rgb_css(onsv, sizeof(onsv), m->on_surface_variant, 1.0);

	GString *css = g_string_new("");
	g_string_append_printf(css,
		"button { min-height: 0; min-width: 0; margin: 0; padding: 0; border: none; outline: none; background-image: none; background-color: transparent; box-shadow: none; }\n"
		"window.sb-window, window.di-overlay-win { background-color: transparent; background-image: none; border: none; box-shadow: none; }\n"
		".sb-root { padding: 2px 4px; background: transparent; font-family: 'JetBrainsMono Nerd Font', 'Source Han Sans CN', 'Adwaita Sans', monospace; font-size: 13.5px; color: %s; transition: color 340ms ease; }\n"
		/* Top bar pills: ZERO border, ZERO blur, ZERO shadow; calm hover zoom + tactile press */
		"button.sb-pill {"
		"  min-height: %dpx; min-width: 0; padding: 0 14px;"
		"  border: none; border-radius: 9999px;"
		"  background-image: none; background-color: %s;"
		"  box-shadow: none;"
		"  color: %s;"
		"  transition: transform 360ms cubic-bezier(0.22, 1.0, 0.36, 1), background-color 340ms ease, color 340ms ease, opacity 180ms ease;"
		"}\n"
		"button.sb-pill:hover {"
		"  background-image: none; background-color: %s;"
		"  border: none; box-shadow: none;"
		"  transform: scale(1.06);"
		"}\n"
		"button.sb-pill:active { transform: scale(0.95); transition-duration: 140ms; }\n"
		"button.sb-pill-round { min-width: %dpx; min-height: %dpx; padding: 0; }\n"
		"button.sb-pill-dim { opacity: 0.52; }\n"
		".sb-lbl { font-weight: 600; font-size: 13.5px; color: %s; transition: color 340ms ease; }\n"
		".sb-lbl-muted { font-weight: 500; font-size: 12.5px; color: %s; transition: color 340ms ease; }\n"
		"button.sb-clock { padding: 0 16px; font-weight: 700; font-size: 13.5px; color: %s; }\n"
		"button.sb-clock label { color: %s; transition: color 340ms ease; }\n"
		".sb-num { font-weight: 700; font-size: 13.5px; color: %s; transition: color 340ms ease; }\n"
		/* Material You Islands & Win11 Menu: borderless tonal containers */
		".di-card-shell { background: transparent; font-family: 'Source Han Sans CN', 'Adwaita Sans', sans-serif; color: %s; transition: color 340ms ease; }\n"
		".di-page { padding: 14px 16px; }\n"
		".di-title { font-size: 14.5px; font-weight: 700; color: %s; transition: color 340ms ease; }\n"
		".di-subtitle { font-size: 11.5px; color: %s; transition: color 340ms ease; }\n"
		".di-hero-num { font-family: 'JetBrainsMono Nerd Font', monospace; font-size: 26px; font-weight: 800; color: %s; transition: color 340ms ease; }\n"
		".di-tonal-card { background-color: %s; border: none; border-radius: 18px; padding: 10px 12px; transition: background-color 340ms ease; }\n"
		".di-badge-circle { background-color: %s; color: %s; border-radius: 9999px; min-width: 42px; min-height: 42px; transition: background-color 340ms ease, color 340ms ease; }\n"
		".di-search-wrap { background-color: %s; border: none; border-radius: 9999px; padding: 5px 14px; transition: background-color 340ms ease; }\n"
		"entry.di-search { background-image: none; background-color: transparent; border: none; box-shadow: none; outline: none; color: %s; font-size: 13px; transition: color 340ms ease; }\n"
		"button.di-chip {"
		"  background-image: none; background-color: %s; border: none; border-radius: 9999px;"
		"  padding: 5px 12px; font-size: 11.5px; font-weight: 600; color: %s;"
		"  transition: transform 180ms cubic-bezier(0.34, 1.56, 0.64, 1), background-color 340ms ease, color 340ms ease;"
		"}\n"
		"button.di-chip:hover { background-color: %s; transform: scale(1.04); }\n"
		"button.di-chip-active { background-color: %s; color: %s; }\n"
		"button.di-chip-active:hover { background-color: %s; color: %s; }\n"
		"button.di-theme-btn { min-width: 34px; min-height: 28px; padding: 0; }\n"
		"button.di-theme-btn:not(.di-chip-active) { background-color: transparent; }\n"
		".di-seg-wrap { background-color: %s; border: none; border-radius: 9999px; padding: 3px; transition: background-color 340ms ease; }\n"
		"button.di-fab {"
		"  background-image: none; background-color: %s; color: %s; border: none; border-radius: 14px;"
		"  min-width: 48px; min-height: 38px;"
		"  transition: transform 180ms cubic-bezier(0.34, 1.56, 0.64, 1), background-color 340ms ease, color 340ms ease;"
		"}\n"
		"button.di-fab:hover { transform: scale(1.06); }\n"
		"button.di-icon-btn {"
		"  background-image: none; background-color: %s; color: %s; border: none; border-radius: 9999px;"
		"  min-width: 34px; min-height: 34px;"
		"  transition: transform 180ms cubic-bezier(0.34, 1.56, 0.64, 1), background-color 340ms ease, color 340ms ease;"
		"}\n"
		"button.di-icon-btn:hover { background-color: %s; transform: scale(1.07); }\n"
		"button.win-pill { background-image: none; background-color: %s; color: %s; border: none; border-radius: 9999px; padding: 3px 10px; font-size: 11px; transition: background-color 340ms ease, color 340ms ease; }\n"
		"button.win-pill:hover { background-color: %s; }\n"
		"button.win-pill-active { background-color: %s; color: %s; font-weight: 700; }\n"
		".app-tile { border: none; border-radius: 16px; padding: 8px 4px; transition: transform 180ms cubic-bezier(0.34, 1.56, 0.64, 1), background-color 220ms ease; }\n"
		"button.di-app-tile { background-image: none; background-color: rgba(255,255,255,0.06); border: 1px solid rgba(255,255,255,0.08); border-radius: 16px; padding: 10px; min-width: 58px; min-height: 58px; box-shadow: none; transition: transform 160ms cubic-bezier(0.34, 1.56, 0.64, 1), background-color 180ms ease, border-color 180ms ease; }\n"
		"button.di-app-tile:hover { background-color: rgba(255,255,255,0.13); transform: scale(1.06); }\n"
		"button.di-app-tile-active { background-color: rgba(137,180,250,0.22); border-color: rgba(137,180,250,0.65); }\n"
		"button.di-app-close { background-image: none; background-color: rgba(30,34,42,0.85); color: rgba(255,255,255,0.85); border: none; border-radius: 9999px; min-width: 18px; min-height: 18px; padding: 0; margin: 2px; font-size: 11px; font-weight: 700; box-shadow: none; transition: background-color 140ms ease, transform 140ms ease; }\n"
		"button.di-app-close:hover { background-color: #e05252; color: #ffffff; transform: scale(1.12); }\n"
		".media-cover-bar { min-width: 22px; min-height: 22px; border-radius: 9999px; }\n"
		".media-cover-isl { min-width: 54px; min-height: 54px; border-radius: 12px; }\n"
		".pwr-card { background-image: none; background-color: rgba(255,255,255,0.06); color: #e6edf3; border: none; border-radius: 14px; padding: 10px 6px; box-shadow: none; transition: background-color 150ms ease, transform 150ms ease; }\n"
		".pwr-card:hover { background-color: rgba(255,255,255,0.12); transform: scale(1.03); }\n"
		".pwr-danger { background-image: none; background-color: #c93b3b; color: #ffffff; border: none; border-radius: 14px; padding: 10px 6px; box-shadow: none; transition: background-color 150ms ease, transform 150ms ease; }\n"
		".pwr-danger:hover { background-color: #db4848; transform: scale(1.03); }\n"
		".pwr-badge { background-color: rgba(0,0,0,0.35); color: rgba(255,255,255,0.85); border-radius: 5px; padding: 1px 5px; font-size: 10px; font-weight: 700; }\n"
		".pwr-ico { font-size: 20px; }\n"
		".pwr-lbl { font-size: 12px; font-weight: 600; }\n"
		".hk-card { background-color: rgba(20, 23, 29, 0.88); border: 2px solid #7dc4e4; border-radius: 10px; padding: 14px 22px; box-shadow: 0 18px 48px rgba(0, 0, 0, 0.45); }\n"
		".hk-title { font-size: 14px; font-weight: 700; color: #f0f4fa; margin-bottom: 6px; }\n"
		".hk-key { font-family: 'JetBrainsMono Nerd Font', 'JetBrains Mono', monospace; font-size: 12.5px; color: #e2e8f0; min-width: 195px; }\n"
		".hk-desc { font-size: 12.5px; color: #dce3ed; }\n"
		"flowboxchild:selected { background-color: transparent; }\n"
		".app-tile:hover { background-color: %s; transform: scale(1.04); }\n"
		".app-tile:selected { background-color: %s; }\n"
		".app-tile-label { font-size: 11px; color: %s; transition: color 340ms ease; }\n"
		"button.di-row-btn { background-image: none; background-color: %s; border: none; border-radius: 12px; padding: 7px 12px; color: %s; font-size: 12px; transition: transform 160ms ease, background-color 340ms ease, color 340ms ease; }\n"
		"button.di-row-btn:hover { background-color: %s; }\n"
		"button.di-row-active { background-color: %s; color: %s; font-weight: 600; }\n"
		/* Thick Material You Slider */
		"scale { min-height: 22px; padding: 4px 0; }\n"
		"scale trough { min-height: 12px; min-width: 80px; border: none; border-radius: 9999px; background-color: %s; transition: background-color 340ms ease; }\n"
		"scale highlight { border-radius: 9999px; background-color: %s; transition: background-color 340ms ease; }\n"
		"scale slider, scale:hover slider { min-width: 16px; min-height: 16px; margin: -2px; border: 0 none transparent; border-width: 0; border-image: none; outline: none; background-image: none; border-radius: 9999px; background-color: %s; box-shadow: none; transition: background-color 340ms ease; }\n"
		/* M3 Switch */
		"switch { min-width: 44px; min-height: 24px; padding: 3px; border: 0 none transparent; box-shadow: none; outline: none; background-image: none; border-radius: 9999px; background-color: %s; transition: background-color 340ms ease; }\n"
		"switch:checked { background-color: %s; }\n"
		"switch slider, switch:hover slider { min-width: 18px; min-height: 18px; border: 0 none transparent; border-width: 0; border-image: none; box-shadow: none; outline: none; background-image: none; border-radius: 9999px; background-color: %s; transition: background-color 340ms ease; }\n"
		"switch:checked slider { background-color: %s; }\n"
		"calendar { background: transparent; color: %s; border: none; transition: color 340ms ease; }\n"
		/* Win11-style Context Menu Rows */
		".w11-menu-box { padding: 6px; }\n"
		"button.w11-item { background-image: none; background-color: transparent; border: none; border-radius: 10px; padding: 7px 10px; color: %s; font-size: 12.5px; font-weight: 500; transition: background-color 220ms ease, color 340ms ease; }\n"
		"button.w11-item:hover { background-color: %s; }\n"
		".w11-sep { background-color: %s; min-height: 1px; margin: 4px 8px; transition: background-color 340ms ease; }\n"
		"spinbutton.di-spin { background-image: none; background-color: %s; border: none; border-radius: 12px; box-shadow: none; padding: 2px 4px; color: %s; transition: background-color 340ms ease, color 340ms ease; }\n"
		"spinbutton.di-spin text { background-image: none; background-color: transparent; border: none; box-shadow: none; outline: none; color: %s; font-family: 'JetBrainsMono Nerd Font', monospace; font-size: 12.5px; font-weight: 700; min-width: 40px; transition: color 340ms ease; }\n"
		"spinbutton.di-spin button { min-width: 22px; min-height: 24px; border: none; border-radius: 8px; background-image: none; background-color: transparent; color: %s; transition: background-color 180ms ease, color 340ms ease; }\n"
		"spinbutton.di-spin button:hover { background-color: %s; }\n",
		ons,
		PILL_H, sc, ons, sch,
		PILL_H, PILL_H,
		ons, onsv, ons, ons, ons,
		ons, ons, onsv, ons,
		sc_hi, pric, onpric, sch, ons,
		sch, onsv, schi, pri, onpri, pri, onpri,
		sc_hi,
		pri, onpri,
		sch, ons, schi,
		sch, onsv, schi, pric, onpric,
		sch, pric, ons,
		sc_hi, ons, sch, pric, onpric,
		schi, pri, ons,
		schi, pri, onsv, onpri,
		ons,
		ons, sch, sep_rgba,
		sch, ons, ons, onsv, schi);

	g_string_append(css,
		".wp-page { padding: 14px 18px 16px 18px; }\n"
		".wp-search-bar { background-color: rgba(255,255,255,0.08); border: 1px solid rgba(255,255,255,0.10); border-radius: 10px; padding: 6px 12px; }\n"
		".wp-search-title { color: rgba(242,245,248,0.96); font-size: 15px; font-weight: 700; margin-right: 10px; }\n"
		"entry.wp-search-entry { background-image: none; background-color: transparent; border: none; box-shadow: none; outline: none; color: rgba(235,240,245,0.94); font-size: 13.5px; caret-color: rgba(242,245,248,0.95); }\n"
		"entry.wp-search-entry placeholder { color: rgba(205,214,224,0.48); }\n"
		"button.wp-browse-btn { min-width: 28px; min-height: 28px; padding: 0 8px; border-radius: 8px; border: none; background-image: none; background-color: rgba(255,255,255,0.08); color: rgba(235,240,245,0.88); font-size: 13px; font-weight: 600; transition: background-color 140ms ease; }\n"
		"button.wp-browse-btn:hover { background-color: rgba(255,255,255,0.18); }\n"
		"flowbox.wp-grid { background: transparent; padding: 4px 2px; }\n"
		"flowbox.wp-grid flowboxchild { padding: 0; margin: 0; background: transparent; border: none; outline: none; box-shadow: none; }\n"
		"flowbox.wp-grid flowboxchild:selected { background: transparent; outline: none; }\n"
		".wp-card { padding: 10px 10px 8px 10px; border-radius: 12px; border: 1.5px solid transparent; background-color: transparent; transition: background-color 150ms ease, border-color 150ms ease; }\n"
		".wp-card:hover { background-color: rgba(255,255,255,0.08); border-color: rgba(255,255,255,0.34); }\n"
		".wp-card-active { background-color: rgba(255,255,255,0.11); border-color: rgba(255,255,255,0.82); }\n"
		".wp-card-active:hover { background-color: rgba(255,255,255,0.14); border-color: rgba(255,255,255,0.92); }\n"
		".wp-thumb-frame { border-radius: 6px; background-color: rgba(0,0,0,0.28); }\n"
		".wp-folder-frame { border-radius: 8px; background-color: rgba(255,255,255,0.09); border: 1px solid rgba(255,255,255,0.10); }\n"
		".wp-mp4-badge { background-color: rgba(16,20,28,0.78); color: rgba(245,248,252,0.95); border: 1px solid rgba(255,255,255,0.24); border-radius: 6px; padding: 2px 6px; font-size: 9.5px; font-weight: 800; letter-spacing: 0.4px; margin: 6px; }\n"
		".wp-name { color: rgba(226,232,240,0.88); font-size: 11.5px; font-weight: 500; margin-top: 6px; }\n"
		".wp-card-active .wp-name { color: #ffffff; font-weight: 600; }\n"
		".wp-empty { color: rgba(210,218,228,0.68); font-size: 13px; margin: 40px 0; }\n");

	gtk_css_provider_load_from_string(app->css_provider, css->str);
	g_string_free(css, TRUE);
}

static void cairo_rounded_rect(cairo_t *cr, double x, double y,
		double w, double h, double r) {
	if (r > w * 0.5) r = w * 0.5;
	if (r > h * 0.5) r = h * 0.5;
	if (r < 0.0) r = 0.0;
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + w - r, y + r, r, -G_PI_2, 0);
	cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI_2);
	cairo_arc(cr, x + r, y + h - r, r, G_PI_2, G_PI);
	cairo_arc(cr, x + r, y + r, r, G_PI, 3.0 * G_PI_2);
	cairo_close_path(cr);
}

static void free_win_entry(gpointer data) {
	struct win_entry *w = data;
	g_free(w->id);
	g_free(w->app_id);
	g_free(w->title);
	g_free(w);
}

static void free_launcher_item(gpointer data) {
	struct launcher_item *item = data;
	if (item->app) g_object_unref(item->app);
	g_free(item->search_haystack);
	g_free(item->cats_lower);
	g_free(item);
}

static void resolve_assets_dir(struct bar_app *app) {
	static const char *const probes[] = {
		"archlinux_logo.svg", "linux_icon.svg", "bluetooth.svg"
	};
	char exe_path[1024] = {0};
	ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
	if (len > 0) {
		exe_path[len] = '\0';
		char *dir = dirname(exe_path);
		char probe[1280];
		for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); i++) {
			snprintf(probe, sizeof(probe), "%s/assets/%s", dir, probes[i]);
			if (access(probe, R_OK) == 0) {
				snprintf(app->assets_dir, sizeof(app->assets_dir), "%s/assets", dir);
				return;
			}
			snprintf(probe, sizeof(probe), "%s/%s", dir, probes[i]);
			if (access(probe, R_OK) == 0) {
				snprintf(app->assets_dir, sizeof(app->assets_dir), "%s", dir);
				return;
			}
			snprintf(probe, sizeof(probe), "%s/../share/tiny-niri/assets/%s", dir, probes[i]);
			if (access(probe, R_OK) == 0) {
				snprintf(app->assets_dir, sizeof(app->assets_dir), "%s/../share/tiny-niri/assets", dir);
				return;
			}
		}
	}
	static const char *const sys_dirs[] = {
		"/usr/local/share/tiny-niri/assets",
		"/usr/share/tiny-niri/assets",
		"./assets"
	};
	for (size_t d = 0; d < sizeof(sys_dirs) / sizeof(sys_dirs[0]); d++) {
		char probe[1280];
		for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); i++) {
			snprintf(probe, sizeof(probe), "%s/%s", sys_dirs[d], probes[i]);
			if (access(probe, R_OK) == 0) {
				snprintf(app->assets_dir, sizeof(app->assets_dir), "%s", sys_dirs[d]);
				return;
			}
		}
	}
	snprintf(app->assets_dir, sizeof(app->assets_dir), ".");
}

static bool str_has_word(const char *haystack, const char *word) {
	if (!haystack || !word) return false;
	size_t wlen = strlen(word);
	const char *p = haystack;
	while (*p) {
		while (*p && !isalnum((unsigned char)*p) && *p != '-' && *p != '_') p++;
		if (!*p) break;
		const char *start = p;
		while (*p && (isalnum((unsigned char)*p) || *p == '-' || *p == '_')) p++;
		if ((size_t)(p - start) == wlen && g_ascii_strncasecmp(start, word, wlen) == 0) {
			return true;
		}
	}
	return false;
}

static void parse_os_release_val(const char *src, char *dst, size_t dst_sz) {
	while (*src == ' ' || *src == '\t') src++;
	size_t len = strlen(src);
	while (len > 0 && (src[len - 1] == '\n' || src[len - 1] == '\r' ||
			src[len - 1] == ' ' || src[len - 1] == '\t')) {
		len--;
	}
	if (len >= 2 && ((src[0] == '"' && src[len - 1] == '"') ||
			(src[0] == '\'' && src[len - 1] == '\''))) {
		src++;
		len -= 2;
	}
	if (len >= dst_sz) len = dst_sz - 1;
	memcpy(dst, src, len);
	dst[len] = '\0';
}

static const char *distro_svg_for_ids(const char *id, const char *id_like) {
	if (id && id[0]) {
		if (g_ascii_strcasecmp(id, "arch") == 0 ||
				g_ascii_strcasecmp(id, "archarm") == 0 ||
				g_ascii_strcasecmp(id, "arch32") == 0) {
			return "archlinux_logo.svg";
		}
		if (g_ascii_strcasecmp(id, "ubuntu") == 0 ||
				g_ascii_strcasecmp(id, "kubuntu") == 0 ||
				g_ascii_strcasecmp(id, "xubuntu") == 0 ||
				g_ascii_strcasecmp(id, "lubuntu") == 0 ||
				g_ascii_strcasecmp(id, "ubuntustudio") == 0) {
			return "linux_ubuntu.svg";
		}
		if (g_ascii_strcasecmp(id, "debian") == 0) return "linux_debian.svg";
		if (g_ascii_strcasecmp(id, "fedora") == 0) return "linux_fedora.svg";
		if (g_ascii_strcasecmp(id, "linuxmint") == 0 ||
				g_ascii_strcasecmp(id, "mint") == 0) {
			return "linux_mint.svg";
		}
		if (g_ascii_strcasecmp(id, "rhel") == 0 ||
				g_ascii_strcasecmp(id, "redhat") == 0) {
			return "linux_redhat.svg";
		}
		if (g_ascii_strcasecmp(id, "centos") == 0) return "centos_icon.svg";
		if (g_ascii_strcasecmp(id, "rocky") == 0) return "rocky_linux.svg";
		if (g_ascii_strcasecmp(id, "kali") == 0) return "kalilinux_logo.svg";
		if (g_ascii_strncasecmp(id, "opensuse", 8) == 0 ||
				g_ascii_strcasecmp(id, "sles") == 0 ||
				g_ascii_strcasecmp(id, "suse") == 0) {
			return "opensuse_logo.svg";
		}
		if (g_ascii_strcasecmp(id, "zorin") == 0) return "zorin_logo.svg";
		if (g_ascii_strcasecmp(id, "android") == 0) return "android-os.svg";
	}
	if (id_like && id_like[0]) {
		if (str_has_word(id_like, "arch") || str_has_word(id_like, "archlinux")) {
			return "archlinux_logo.svg";
		}
		if (str_has_word(id_like, "ubuntu")) return "linux_ubuntu.svg";
		if (str_has_word(id_like, "debian")) return "linux_debian.svg";
		if (str_has_word(id_like, "rhel")) return "linux_redhat.svg";
		if (str_has_word(id_like, "centos")) return "centos_icon.svg";
		if (str_has_word(id_like, "fedora")) return "linux_fedora.svg";
		if (str_has_word(id_like, "opensuse") || str_has_word(id_like, "suse")) {
			return "opensuse_logo.svg";
		}
	}
	return "linux_icon.svg";
}

static const char *detect_distro_logo_filename(void) {
	const char *env_id = getenv("TINY_BAR_OS_ID");
	if (env_id && env_id[0]) {
		return distro_svg_for_ids(env_id, getenv("TINY_BAR_OS_ID_LIKE"));
	}
	const char *paths[] = {"/etc/os-release", "/usr/lib/os-release"};
	char id[128] = {0};
	char id_like[256] = {0};
	for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
		FILE *fp = fopen(paths[i], "r");
		if (!fp) continue;
		char line[512];
		while (fgets(line, sizeof(line), fp)) {
			if (strncmp(line, "ID=", 3) == 0 && !id[0]) {
				parse_os_release_val(line + 3, id, sizeof(id));
			} else if (strncmp(line, "ID_LIKE=", 8) == 0 && !id_like[0]) {
				parse_os_release_val(line + 8, id_like, sizeof(id_like));
			}
		}
		fclose(fp);
		if (id[0] || id_like[0]) break;
	}
	if (!id[0] && access("/system/build.prop", F_OK) == 0) {
		return "android-os.svg";
	}
	return distro_svg_for_ids(id, id_like);
}

static cairo_surface_t *render_text_to_surface(const char *txt,
		int logical_w, int logical_h, double r, double g, double b) {
	const int scale = 2;
	cairo_surface_t *surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, logical_w * scale, logical_h * scale);
	cairo_t *cr = cairo_create(surface);
	cairo_scale(cr, (double)scale, (double)scale);

	PangoLayout *layout = pango_cairo_create_layout(cr);
	PangoFontDescription *desc = pango_font_description_from_string(
		"JetBrainsMono Nerd Font, JetBrains Mono, monospace Bold 11");
	pango_layout_set_font_description(layout, desc);
	pango_layout_set_text(layout, txt, -1);

	int pw = 0, ph = 0;
	pango_layout_get_pixel_size(layout, &pw, &ph);
	cairo_set_source_rgba(cr, r, g, b, 1.0);
	cairo_move_to(cr, ((double)logical_w - (double)pw) * 0.5,
		((double)logical_h - (double)ph) * 0.5);
	pango_cairo_show_layout(cr, layout);

	pango_font_description_free(desc);
	g_object_unref(layout);
	cairo_surface_flush(surface);
	cairo_destroy(cr);
	return surface;
}

static RsvgHandle *load_svg_file_handle(struct bar_app *app, const char *filename) {
	char path[1280];
	snprintf(path, sizeof(path), "%s/%s", app->assets_dir, filename);
	GError *err = NULL;
	RsvgHandle *h = rsvg_handle_new_from_file(path, &err);
	if (!h && err) g_error_free(err);
	return h;
}

static RsvgHandle *load_svg_mem_handle(const char *svg_data) {
	GError *err = NULL;
	RsvgHandle *h = rsvg_handle_new_from_data(
		(const guint8 *)svg_data, strlen(svg_data), &err);
	if (!h && err) g_error_free(err);
	return h;
}

static void draw_rsvg_tinted(cairo_t *cr, RsvgHandle *handle, int w, int h,
		bool tint, const double rgb[3]) {
	if (!handle || w <= 0 || h <= 0) return;
	RsvgRectangle vp = {0.0, 0.0, (double)w, (double)h};
	GError *err = NULL;
	if (!tint) {
		if (!rsvg_handle_render_document(handle, cr, &vp, &err) && err) {
			g_error_free(err);
		}
		return;
	}
	cairo_push_group(cr);
	if (rsvg_handle_render_document(handle, cr, &vp, &err)) {
		cairo_set_operator(cr, CAIRO_OPERATOR_IN);
		cairo_set_source_rgba(cr, rgb[0], rgb[1], rgb[2], 1.0);
		cairo_paint(cr);
	} else if (err) {
		g_error_free(err);
	}
	cairo_pop_group_to_source(cr);
	cairo_paint(cr);
}

static void on_vector_icon_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	struct bar_app *app = user_data;
	enum icon_color_role role = (enum icon_color_role)GPOINTER_TO_INT(
		g_object_get_data(G_OBJECT(area), "vec-role"));
	RsvgHandle *handle = g_object_get_data(G_OBJECT(area), "vec-handle");
	const struct m3_palette *m = &app->m3;
	double err_rgb[3] = {
		lerp_d(0.95, 0.70, app->theme_light_blend),
		lerp_d(0.72, 0.15, app->theme_light_blend),
		lerp_d(0.71, 0.12, app->theme_light_blend),
	};

	bool tint = true;
	const double *rgb = m->on_surface;

	switch (role) {
	case ICON_ON_SURFACE:      rgb = m->on_surface; break;
	case ICON_ON_SURFACE_VAR:  rgb = m->on_surface_variant; break;
	case ICON_ON_PRIMARY:      rgb = m->on_primary; break;
	case ICON_ON_PRIMARY_CONT: rgb = m->on_primary_container; break;
	case ICON_PRIMARY:         rgb = m->primary; break;
	case ICON_ERR:             rgb = err_rgb; break;
	case ICON_ARCH:
		handle = app->h_arch;
		rgb = app->arch_hovered ? m->primary : m->on_surface;
		break;
	case ICON_MEDIA_BAR:
		handle = app->media_playing ? app->h_pause : app->h_play;
		rgb = m->on_surface_variant;
		break;
	case ICON_MEDIA_PLAY:
		handle = app->media_playing ? app->h_pause : app->h_play;
		rgb = m->on_primary;
		break;
	case ICON_VOL_BAR:
		handle = app->h_hp;
		rgb = app->cur_vol_muted ? err_rgb : m->on_surface;
		break;
	case ICON_VOL_MUTE:
		handle = app->cur_vol_muted ? app->h_mute : app->h_vol;
		rgb = m->on_surface;
		break;
	case ICON_MOON:
		handle = app->h_moon;
		rgb = app->is_light_theme ? m->on_surface : m->on_primary;
		break;
	case ICON_SUN:
		handle = app->h_sun;
		rgb = app->is_light_theme ? m->on_primary : m->on_surface;
		break;
	}

	draw_rsvg_tinted(cr, handle, width, height, tint, rgb);
}

static GtkWidget *make_vector_icon_ex(struct bar_app *app, RsvgHandle *shared_handle,
		const char *svg_mem, int size, enum icon_color_role role, bool register_slot) {
	GtkWidget *da = gtk_drawing_area_new();
	gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(da), size);
	gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(da), size);
	gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
	gtk_widget_set_halign(da, GTK_ALIGN_CENTER);

	if (shared_handle) {
		g_object_set_data(G_OBJECT(da), "vec-handle", shared_handle);
	} else if (svg_mem) {
		RsvgHandle *h = load_svg_mem_handle(svg_mem);
		if (h) g_object_set_data_full(G_OBJECT(da), "vec-handle", h, g_object_unref);
	}
	g_object_set_data(G_OBJECT(da), "vec-role", GINT_TO_POINTER((int)role));
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), on_vector_icon_draw, app, NULL);

	if (register_slot) {
		int max_slots = (int)(sizeof(app->vec_icons) / sizeof(app->vec_icons[0]));
		int slot = -1;
		for (int i = 0; i < app->num_vec_icons; i++) {
			if (app->vec_icons[i] == NULL) {
				slot = i;
				break;
			}
		}
		if (slot < 0 && app->num_vec_icons < max_slots) {
			slot = app->num_vec_icons++;
		}
		if (slot >= 0) {
			app->vec_icons[slot] = da;
			g_object_add_weak_pointer(G_OBJECT(da), (gpointer *)&app->vec_icons[slot]);
		}
	}
	return da;
}

static GtkWidget *make_vector_icon(struct bar_app *app, RsvgHandle *shared_handle,
		const char *svg_mem, int size, enum icon_color_role role) {
	return make_vector_icon_ex(app, shared_handle, svg_mem, size, role, true);
}

static void lerp_rgb3(double out[3], const double a[3], const double b[3], double t) {
	out[0] = lerp_d(a[0], b[0], t);
	out[1] = lerp_d(a[1], b[1], t);
	out[2] = lerp_d(a[2], b[2], t);
}

static void lerp_m3_palette(struct m3_palette *dst, const struct m3_palette *a,
		const struct m3_palette *b, double t) {
	lerp_rgb3(dst->surface, a->surface, b->surface, t);
	lerp_rgb3(dst->surface_container, a->surface_container, b->surface_container, t);
	lerp_rgb3(dst->surface_container_high, a->surface_container_high, b->surface_container_high, t);
	lerp_rgb3(dst->surface_container_highest, a->surface_container_highest, b->surface_container_highest, t);
	lerp_rgb3(dst->primary, a->primary, b->primary, t);
	lerp_rgb3(dst->on_primary, a->on_primary, b->on_primary, t);
	lerp_rgb3(dst->primary_container, a->primary_container, b->primary_container, t);
	lerp_rgb3(dst->on_primary_container, a->on_primary_container, b->on_primary_container, t);
	lerp_rgb3(dst->secondary_container, a->secondary_container, b->secondary_container, t);
	lerp_rgb3(dst->tertiary, a->tertiary, b->tertiary, t);
	lerp_rgb3(dst->on_surface, a->on_surface, b->on_surface, t);
	lerp_rgb3(dst->on_surface_variant, a->on_surface_variant, b->on_surface_variant, t);
}

static void tiny_morph_bin_set_bg(GtkWidget *w, const double *rgb, double alpha);
static void tiny_morph_bin_set_node_cache(GtkWidget *w, bool allow_cache);
static void tiny_morph_bin_invalidate_cache(GtkWidget *w, bool allow_cache);

static void queue_theme_redraws(struct bar_app *app) {
	if (app->ws_area) gtk_widget_queue_draw(app->ws_area);
	if (app->island_card) {
		tiny_morph_bin_set_bg(app->island_card, app->m3.surface,
			((app->island_page == ISLAND_LAUNCHER || app->island_page == ISLAND_WALLPAPER) ? 0.84 : 0.97) * app->isl_alpha);
		tiny_morph_bin_invalidate_cache(app->island_card, false);
		if (app->island_phase != ANIM_HIDDEN) {
			gtk_widget_queue_draw(app->island_card);
			if (app->island_win) gtk_widget_queue_draw(app->island_win);
		}
	}
	if (app->menu_card) {
		tiny_morph_bin_set_bg(app->menu_card, app->m3.surface_container, 0.97 * app->menu_alpha);
		tiny_morph_bin_invalidate_cache(app->menu_card, false);
		if (app->menu_phase != ANIM_HIDDEN) {
			gtk_widget_queue_draw(app->menu_card);
			if (app->menu_win) gtk_widget_queue_draw(app->menu_win);
		}
	}
	if (app->draw_card) {
		tiny_morph_bin_set_bg(app->draw_card, app->m3.surface, 0.96);
		tiny_morph_bin_invalidate_cache(app->draw_card, false);
		gtk_widget_queue_draw(app->draw_card);
	}
	if (app->draw_win) gtk_widget_queue_draw(app->draw_win);
	if (app->clock_tank_area) gtk_widget_queue_draw(app->clock_tank_area);
	if (app->media_eq_area) gtk_widget_queue_draw(app->media_eq_area);
	for (int i = 0; i < app->num_vec_icons; i++) {
		if (app->vec_icons[i] && GTK_IS_WIDGET(app->vec_icons[i])) {
			gtk_widget_queue_draw(app->vec_icons[i]);
		}
	}
	if (app->wp_flow_box && GTK_IS_WIDGET(app->wp_flow_box)) {
		gtk_widget_queue_draw(app->wp_flow_box);
	}
	if (app->audio_sinks_box) {
		for (GtkWidget *c = gtk_widget_get_first_child(app->audio_sinks_box);
				c != NULL; c = gtk_widget_get_next_sibling(c)) {
			if (GTK_IS_BUTTON(c)) {
				GtkWidget *ico = gtk_button_get_child(GTK_BUTTON(c));
				if (ico) gtk_widget_queue_draw(ico);
			}
		}
	}
	if (app->bar_root) gtk_widget_queue_draw(app->bar_root);
	if (app->bar_win) gtk_widget_queue_draw(app->bar_win);
}

static gboolean on_theme_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
	(void)widget;
	struct bar_app *app = user_data;
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	if (app->theme_anim_start_us == 0) app->theme_anim_start_us = now_us;
	double raw_t = (double)(now_us - app->theme_anim_start_us) / 360000.0;
	if (raw_t < 0.0) raw_t = 0.0;
	if (raw_t > 1.0) raw_t = 1.0;

	/* Gentle ease-in-out fade */
	double e = raw_t * raw_t * (3.0 - 2.0 * raw_t);
	lerp_m3_palette(&app->m3, &app->m3_from, &app->m3_to, e);
	double tgt_blend = app->is_light_theme ? 1.0 : 0.0;
	app->theme_light_blend = app->theme_light_blend_from + (tgt_blend - app->theme_light_blend_from) * e;

	int target_step = (int)(raw_t * 5.0);
	if (target_step > app->theme_icon_step || raw_t >= 1.0) {
		app->theme_icon_step = target_step;
		rebuild_ws_surfaces(app);
	}
	queue_theme_redraws(app);

	if (raw_t >= 1.0) {
		app->m3 = app->m3_to;
		app->theme_light_blend = app->is_light_theme ? 1.0 : 0.0;
		app->theme_tick_id = 0;
		rebuild_ws_surfaces(app);
		queue_theme_redraws(app);
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void sync_theme_buttons_ui(struct bar_app *app) {
	if (app->menu_moon_btn && app->menu_sun_btn) {
		if (app->is_light_theme) {
			gtk_widget_remove_css_class(app->menu_moon_btn, "di-chip-active");
			gtk_widget_add_css_class(app->menu_sun_btn, "di-chip-active");
		} else {
			gtk_widget_add_css_class(app->menu_moon_btn, "di-chip-active");
			gtk_widget_remove_css_class(app->menu_sun_btn, "di-chip-active");
		}
	}
}

static void start_theme_transition(struct bar_app *app, bool immediate) {
	compute_m3_palette(&app->m3_to, app->seed_r, app->seed_g, app->seed_b, app->is_light_theme);
	if (!app->theme_scheme_initialized || app->last_applied_light_theme != app->is_light_theme) {
		app->theme_scheme_initialized = true;
		app->last_applied_light_theme = app->is_light_theme;
		GtkSettings *settings = gtk_settings_get_default();
		if (settings) {
			g_object_set(settings, "gtk-interface-color-scheme",
				app->is_light_theme ? GTK_INTERFACE_COLOR_SCHEME_LIGHT : GTK_INTERFACE_COLOR_SCHEME_DARK,
				NULL);
		}
		const char *scheme = app->is_light_theme ? "prefer-light" : "prefer-dark";
		const char *const argv[] = {"gsettings", "set", "org.gnome.desktop.interface",
			"color-scheme", scheme, NULL};
		GSubprocess *proc = g_subprocess_newv(argv,
			G_SUBPROCESS_FLAGS_STDERR_SILENCE | G_SUBPROCESS_FLAGS_STDOUT_SILENCE, NULL);
		if (proc) g_object_unref(proc);
	}
	sync_theme_buttons_ui(app);

	if (immediate || !app->bar_win) {
		app->m3 = app->m3_to;
		app->theme_light_blend = app->is_light_theme ? 1.0 : 0.0;
		app->theme_light_blend_from = app->theme_light_blend;
		apply_m3_theme_css_pal(app, &app->m3_to);
		rebuild_ws_surfaces(app);
		queue_theme_redraws(app);
		return;
	}

	app->m3_from = app->m3;
	app->theme_light_blend_from = app->theme_light_blend;
	apply_m3_theme_css_pal(app, &app->m3_to);
	queue_theme_redraws(app);
	app->theme_anim_start_us = 0;
	app->theme_icon_step = 0;
	if (app->theme_tick_id == 0) {
		app->theme_tick_id = gtk_widget_add_tick_callback(
			app->bar_win, on_theme_tick, app, NULL);
	}
}

static void ipc_send(struct bar_app *app, const char *msg) {
	if (app->ipc_fd < 0 || !msg) return;
	size_t len = strlen(msg);
	size_t sent = 0;
	while (sent < len) {
		ssize_t n = write(app->ipc_fd, msg + sent, len - sent);
		if (n > 0) {
			sent += (size_t)n;
		} else if (n < 0 && errno == EINTR) {
			continue;
		} else {
			break;
		}
	}
}

static void run_fire_and_forget(const char *const argv[]) {
	GSubprocess *proc = g_subprocess_newv(argv,
		G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (proc) g_object_unref(proc);
}

/*
 * Material You Elastic Workspace Switcher
 * Glide timing & overshoot curve from Uiverse.io by chase2k25:
 * https://uiverse.io/chase2k25/slimy-chipmunk-97 (MIT License)
 */

static double cubic_bezier_eval(double x1, double y1, double x2, double y2, double x) {
	if (x <= 0.0) return 0.0;
	if (x >= 1.0) return 1.0;
	double t = x;
	for (int i = 0; i < 8; i++) {
		double u = 1.0 - t;
		double bx = 3.0 * u * u * t * x1 + 3.0 * u * t * t * x2 + t * t * t;
		double dbx = 3.0 * u * u * x1 + 6.0 * u * t * (x2 - x1) + 3.0 * t * t * (1.0 - x2);
		if (fabs(dbx) < 1e-6) break;
		t -= (bx - x) / dbx;
		t = clamp_d(t, 0.0, 1.0);
	}
	double u = 1.0 - t;
	return 3.0 * u * u * t * y1 + 3.0 * u * t * t * y2 + t * t * t;
}

static double ws_total_w(int count) {
	if (count < 1) count = 1;
	return WS_PAD_X * 2.0 + (double)count * WS_SEG_W;
}

static int ws_area_w(int count) {
	return (int)(ws_total_w(count) + WS_GLOW_PAD_X * 2.0);
}

static double ws_slot_x(int idx) {
	return WS_GLOW_PAD_X + WS_PAD_X + (double)idx * WS_SEG_W;
}

static void init_ws_layout_state(struct bar_app *app) {
	app->glider_x = ws_slot_x(app->active_ws);
	app->glider_from_x = app->glider_x;
	app->glider_prog = 1.0;
}

static void draw_ws_glyph_pair(cairo_t *cr, struct bar_app *app, int ws_idx,
		double cx, double cy, double inact_alpha, double act_alpha) {
	if (ws_idx < 0 || ws_idx >= MAX_WORKSPACES) return;
	double lw = (double)app->surf_ws_w[ws_idx];
	double lh = (double)app->surf_ws_h[ws_idx];
	if (inact_alpha > 0.01 && app->surf_ws_inactive[ws_idx]) {
		cairo_save(cr);
		cairo_translate(cr, cx - lw * 0.5, cy - lh * 0.5);
		cairo_scale(cr, 0.5, 0.5);
		cairo_set_source_surface(cr, app->surf_ws_inactive[ws_idx], 0, 0);
		cairo_paint_with_alpha(cr, inact_alpha);
		cairo_restore(cr);
	}
	if (act_alpha > 0.01 && app->surf_ws_active[ws_idx]) {
		cairo_save(cr);
		cairo_translate(cr, cx - lw * 0.5, cy - lh * 0.5);
		cairo_scale(cr, 0.5, 0.5);
		cairo_set_source_surface(cr, app->surf_ws_active[ws_idx], 0, 0);
		cairo_paint_with_alpha(cr, act_alpha);
		cairo_restore(cr);
	}
}

static void on_ws_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	const struct m3_palette *m = &app->m3;

	/* Gentle hover scale-up around center (no border, no neon glow) */
	double sc = lerp_d(1.0, 1.045, app->ws_hover_t);
	double cx_w = (double)width * 0.5;
	double cy_h = (double)height * 0.5;

	cairo_save(cr);
	cairo_translate(cr, cx_w, cy_h);
	cairo_scale(cr, sc, sc);
	cairo_translate(cr, -cx_w, -cy_h);

	double px = WS_GLOW_PAD_X;
	double py = WS_GLOW_PAD_Y;
	int n_ws = (app->num_workspaces >= 1) ? app->num_workspaces : 1;
	double pw = ws_total_w(n_ws);
	double ph = WS_PILL_H;
	double pr = ph * 0.5;

	/* Borderless Material You tonal track */
	cairo_rounded_rect(cr, px, py, pw, ph, pr);
	const double *bg = app->ws_pill_hovered ? m->surface_container_high : m->surface_container;
	cairo_set_source_rgba(cr, bg[0], bg[1], bg[2], 0.94);
	cairo_fill(cr);

	/* Clip interior so glider overshoot stays inside pill smoothly */
	cairo_save(cr);
	cairo_rounded_rect(cr, px + 2.0, py + 2.0, pw - 4.0, ph - 4.0, (ph - 4.0) * 0.5);
	cairo_clip(cr);

	double cy = py + ph * 0.5;
	double gh = ph - 6.0;
	double gy = cy - gh * 0.5;
	double gw = WS_SEG_W;
	double gx = app->glider_x;

	/* Solid clean Material You primary glider (no flashy rainbow glow) */
	cairo_rounded_rect(cr, gx, gy, gw, gh, gh * 0.5);
	cairo_set_source_rgb(cr, m->primary[0], m->primary[1], m->primary[2]);
	cairo_fill(cr);

	for (int i = 0; i < n_ws; i++) {
		double sx = ws_slot_x(i);
		double scx = sx + WS_SEG_W * 0.5;
		double overlap = clamp_d(1.0 - fabs(gx - sx) / (WS_SEG_W * 0.62), 0.0, 1.0);
		double inact_a = (i == app->hover_ws) ? 1.0 : 0.72;
		draw_ws_glyph_pair(cr, app, i, scx, cy,
			inact_a * (1.0 - overlap), overlap);

		bool occupied = ((app->occupied_mask & (1 << i)) != 0);
		if (occupied && overlap < 0.35) {
			cairo_arc(cr, scx, py + ph - 3.6, 1.5, 0, 2.0 * G_PI);
			cairo_set_source_rgba(cr, m->primary[0], m->primary[1], m->primary[2],
				0.78 * (1.0 - overlap));
			cairo_fill(cr);
		}
	}

	cairo_restore(cr);
	cairo_restore(cr);
}

static gint64 bar_nom_dt_us(const struct bar_app *app) {
	double hz = (app && app->out_mhz > 0) ? ((double)app->out_mhz / 1000.0) : 60.0;
	if (hz < 30.0) hz = 30.0;
	if (hz > 240.0) hz = 240.0;
	return (gint64)llround(1000000.0 / hz);
}

static gboolean on_ws_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
	struct bar_app *app = user_data;
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	if (app->glider_start_us == 0) app->glider_start_us = now_us;
	gint64 nom_us = bar_nom_dt_us(app);
	gint64 dt_us = (app->ws_last_tick_us > 0) ? (now_us - app->ws_last_tick_us) : nom_us;
	if (dt_us <= 0 || dt_us > nom_us * 3) dt_us = nom_us;
	app->ws_last_tick_us = now_us;

	bool need_more = false;
	double target_x = ws_slot_x(app->active_ws);

	if (app->glider_prog < 1.0) {
		double u = clamp_d((double)(now_us - app->glider_start_us) / (double)WS_GLIDE_US, 0.0, 1.0);
		double e = cubic_bezier_eval(0.37, 1.95, 0.66, 0.56, u);
		app->glider_x = lerp_d(app->glider_from_x, target_x, e);
		app->glider_prog = u;
		if (u < 1.0) {
			need_more = true;
		} else {
			app->glider_x = target_x;
		}
	}

	double ht = app->ws_pill_hovered ? 1.0 : 0.0;
	if (fabs(app->ws_hover_t - ht) > 0.005) {
		double step = (double)dt_us / (double)WS_HOVER_US;
		app->ws_hover_t = (app->ws_hover_t < ht)
			? fmin(ht, app->ws_hover_t + step)
			: fmax(ht, app->ws_hover_t - step);
		need_more = true;
	} else {
		app->ws_hover_t = ht;
	}

	gtk_widget_queue_draw(widget);

	if (!need_more) {
		app->ws_last_tick_us = 0;
		app->ws_tick_id = 0;
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void start_ws_glide_to(struct bar_app *app, int idx) {
	int n_ws = (app->num_workspaces >= 1) ? app->num_workspaces : 1;
	if (idx < 0 || idx >= n_ws) return;
	app->active_ws = idx;
	app->glider_from_x = app->glider_x;
	GdkFrameClock *fc = app->ws_area ? gtk_widget_get_frame_clock(app->ws_area) : NULL;
	app->glider_start_us = fc ? gdk_frame_clock_get_frame_time(fc) : 0;
	app->glider_prog = 0.0;
	if (app->ws_tick_id == 0 && app->ws_area) {
		app->ws_last_tick_us = app->glider_start_us;
		app->ws_tick_id = gtk_widget_add_tick_callback(app->ws_area, on_ws_tick, app, NULL);
	}
}

static void ensure_ws_hover_tick(struct bar_app *app) {
	if (app->ws_tick_id == 0 && app->ws_area) {
		GdkFrameClock *fc = gtk_widget_get_frame_clock(app->ws_area);
		app->ws_last_tick_us = fc ? (gdk_frame_clock_get_frame_time(fc) - bar_nom_dt_us(app)) : 0;
		app->ws_tick_id = gtk_widget_add_tick_callback(app->ws_area, on_ws_tick, app, NULL);
	}
}

static int hit_test_ws_slot(struct bar_app *app, double px, double py) {
	int n_ws = (app->num_workspaces >= 1) ? app->num_workspaces : 1;
	if (py < WS_GLOW_PAD_Y - 2.0 || py > WS_GLOW_PAD_Y + WS_PILL_H + 2.0) return -1;
	if (px < WS_GLOW_PAD_X || px > WS_GLOW_PAD_X + ws_total_w(n_ws)) return -1;
	int idx = (int)floor((px - WS_GLOW_PAD_X - WS_PAD_X) / WS_SEG_W);
	if (idx < 0) idx = 0;
	if (idx >= n_ws) idx = n_ws - 1;
	return idx;
}

static void on_ws_pressed(GtkGestureClick *gesture, int n_press, double x, double y,
		gpointer user_data) {
	(void)gesture; (void)n_press;
	struct bar_app *app = user_data;
	int n_ws = (app->num_workspaces >= 1) ? app->num_workspaces : 1;
	int target = hit_test_ws_slot(app, x, y);
	if (target >= 0 && target < n_ws && target != app->active_ws) {
		start_ws_glide_to(app, target);
		char cmd[32];
		snprintf(cmd, sizeof(cmd), "WS %d\n", target + 1);
		ipc_send(app, cmd);
	}
}

static void on_ws_motion(GtkEventControllerMotion *ctrl, double x, double y,
		gpointer user_data) {
	(void)ctrl;
	struct bar_app *app = user_data;
	int idx = hit_test_ws_slot(app, x, y);
	bool over = (idx >= 0);
	if (over != app->ws_pill_hovered) {
		app->ws_pill_hovered = over;
		ensure_ws_hover_tick(app);
	}
	if (idx != app->hover_ws) {
		app->hover_ws = idx;
		gtk_widget_queue_draw(app->ws_area);
	}
}

static void on_ws_leave(GtkEventControllerMotion *ctrl, gpointer user_data) {
	(void)ctrl;
	struct bar_app *app = user_data;
	if (app->ws_pill_hovered) {
		app->ws_pill_hovered = false;
		ensure_ws_hover_tick(app);
	}
	if (app->hover_ws != -1) {
		app->hover_ws = -1;
		gtk_widget_queue_draw(app->ws_area);
	}
}

static GtkWidget *make_pill_button(void) {
	GtkWidget *btn = gtk_button_new();
	gtk_widget_add_css_class(btn, "sb-pill");
	gtk_widget_set_valign(btn, GTK_ALIGN_CENTER);
	gtk_widget_set_focus_on_click(btn, FALSE);
	return btn;
}

/* --- Zero-Shadow Material You Surface & Morphing Scale Container --- */

static void draw_m3_surface_card(cairo_t *cr, const struct m3_palette *m,
		double x, double y, double w, double h, double r, double alpha, bool elevated) {
	if (alpha <= 0.01 || w <= 2.0 || h <= 2.0) return;

	const double *bg = elevated ? m->surface_container : m->surface;
	cairo_rounded_rect(cr, x, y, w, h, r);
	cairo_set_source_rgba(cr, bg[0], bg[1], bg[2], 0.97 * alpha);
	cairo_fill(cr);
}

typedef struct _TinyMorphBin TinyMorphBin;
typedef struct _TinyMorphBinClass TinyMorphBinClass;

struct _TinyMorphBin {
	GtkWidget parent_instance;
	GtkWidget *child;
	int disp_w;
	int disp_h;
	int target_w;
	int target_h;
	int cached_cw;
	int cached_ch;
	int last_meas_tw;
	int last_meas_th;
	float corner_r;
	float content_alpha;
	bool has_gpu_bg;
	GdkRGBA bg_rgba;
	bool node_cache_allowed;
	GskRenderNode *cached_child_node;
};

struct _TinyMorphBinClass {
	GtkWidgetClass parent_class;
};

G_DEFINE_FINAL_TYPE(TinyMorphBin, tiny_morph_bin, GTK_TYPE_WIDGET)

static void tiny_morph_bin_dispose(GObject *obj) {
	TinyMorphBin *self = (TinyMorphBin *)obj;
	g_clear_pointer(&self->cached_child_node, gsk_render_node_unref);
	g_clear_pointer(&self->child, gtk_widget_unparent);
	G_OBJECT_CLASS(tiny_morph_bin_parent_class)->dispose(obj);
}

static void tiny_morph_bin_measure(GtkWidget *widget, GtkOrientation orientation,
		int for_size, int *minimum, int *natural,
		int *minimum_baseline, int *natural_baseline) {
	TinyMorphBin *self = (TinyMorphBin *)widget;
	(void)for_size;
	if (minimum_baseline) *minimum_baseline = -1;
	if (natural_baseline) *natural_baseline = -1;
	int v = (orientation == GTK_ORIENTATION_HORIZONTAL) ? self->disp_w : self->disp_h;
	if (v < 1) v = 1;
	if (minimum) *minimum = v;
	if (natural) *natural = v;
}

static void tiny_morph_bin_size_allocate(GtkWidget *widget, int width, int height, int baseline) {
	TinyMorphBin *self = (TinyMorphBin *)widget;
	(void)width;
	(void)height;
	(void)baseline;
	if (!self->child || !gtk_widget_should_layout(self->child)) return;

	if (self->cached_cw <= 0 || self->last_meas_tw != self->target_w ||
			self->last_meas_th != self->target_h) {
		int min_cw = 0, nat_cw = 0, min_ch = 0, nat_ch = 0;
		gtk_widget_measure(self->child, GTK_ORIENTATION_HORIZONTAL, -1,
			&min_cw, &nat_cw, NULL, NULL);
		int cw = (self->target_w > min_cw) ? self->target_w : min_cw;
		if (cw < 1) cw = 1;
		gtk_widget_measure(self->child, GTK_ORIENTATION_VERTICAL, cw,
			&min_ch, &nat_ch, NULL, NULL);
		int ch = (self->target_h > min_ch) ? self->target_h : min_ch;
		if (ch < 1) ch = 1;
		self->cached_cw = cw;
		self->cached_ch = ch;
		self->last_meas_tw = self->target_w;
		self->last_meas_th = self->target_h;
	}
	gtk_widget_allocate(self->child, self->cached_cw, self->cached_ch, -1, NULL);
}

static void tiny_morph_bin_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
	TinyMorphBin *self = (TinyMorphBin *)widget;
	int w = gtk_widget_get_width(widget);
	int h = gtk_widget_get_height(widget);
	if (w <= 0 || h <= 0) return;

	bool draw_bg = self->has_gpu_bg && self->bg_rgba.alpha > 0.005f;
	bool draw_child = self->child && gtk_widget_should_layout(self->child) &&
		self->content_alpha > 0.01f;
	if (!draw_bg && !draw_child) return;

	GskRoundedRect rr;
	gsk_rounded_rect_init_from_rect(&rr,
		&GRAPHENE_RECT_INIT(0.0f, 0.0f, (float)w, (float)h), self->corner_r);
	gtk_snapshot_push_rounded_clip(snapshot, &rr);

	if (draw_bg) {
		gtk_snapshot_append_color(snapshot, &self->bg_rgba,
			&GRAPHENE_RECT_INIT(0.0f, 0.0f, (float)w, (float)h));
	}

	if (draw_child) {
		int cw = (self->cached_cw > 0) ? self->cached_cw : self->target_w;
		int ch = (self->cached_ch > 0) ? self->cached_ch : self->target_h;
		if (cw < 1) cw = 1;
		if (ch < 1) ch = 1;
		float sx = (float)w / (float)cw;
		float sy = (float)h / (float)ch;
		float sc = (sx < sy) ? sx : sy;
		if (sc < 0.05f) sc = 0.05f;
		bool is_unit = (fabsf(sc - 1.0f) < 0.004f &&
			abs(w - cw) <= 1 && abs(h - ch) <= 1);
		bool is_opaque = (self->content_alpha >= 0.995f);

		if (is_unit && is_opaque) {
			g_clear_pointer(&self->cached_child_node, gsk_render_node_unref);
			gtk_widget_snapshot_child(widget, self->child, snapshot);
		} else {
			gtk_snapshot_save(snapshot);
			if (!is_unit) {
				float dx = ((float)w - (float)cw * sc) * 0.5f;
				float dy = ((float)h - (float)ch * sc) * 0.5f;
				gtk_snapshot_translate(snapshot, &GRAPHENE_POINT_INIT(dx, dy));
				gtk_snapshot_scale(snapshot, sc, sc);
			}
			if (!is_opaque) {
				gtk_snapshot_push_opacity(snapshot, self->content_alpha);
			}
			if (self->node_cache_allowed) {
				if (!self->cached_child_node) {
					GtkSnapshot *csnap = gtk_snapshot_new();
					gtk_widget_snapshot_child(widget, self->child, csnap);
					self->cached_child_node = gtk_snapshot_free_to_node(csnap);
				}
				if (self->cached_child_node) {
					gtk_snapshot_append_node(snapshot, self->cached_child_node);
				}
			} else {
				gtk_widget_snapshot_child(widget, self->child, snapshot);
			}
			if (!is_opaque) {
				gtk_snapshot_pop(snapshot);
			}
			gtk_snapshot_restore(snapshot);
		}
	}
	gtk_snapshot_pop(snapshot);
}

static void tiny_morph_bin_class_init(TinyMorphBinClass *klass) {
	GObjectClass *oc = G_OBJECT_CLASS(klass);
	GtkWidgetClass *wc = GTK_WIDGET_CLASS(klass);
	oc->dispose = tiny_morph_bin_dispose;
	wc->measure = tiny_morph_bin_measure;
	wc->size_allocate = tiny_morph_bin_size_allocate;
	wc->snapshot = tiny_morph_bin_snapshot;
}

static void tiny_morph_bin_init(TinyMorphBin *self) {
	self->disp_w = 120;
	self->disp_h = 40;
	self->target_w = 120;
	self->target_h = 40;
	self->last_meas_tw = -1;
	self->last_meas_th = -1;
	self->corner_r = 20.0f;
	self->content_alpha = 1.0f;
	self->node_cache_allowed = true;
}

static GtkWidget *tiny_morph_bin_new(GtkWidget *child) {
	TinyMorphBin *self = g_object_new(tiny_morph_bin_get_type(), NULL);
	self->child = child;
	if (child) gtk_widget_set_parent(child, GTK_WIDGET(self));
	return GTK_WIDGET(self);
}

static void tiny_morph_bin_set_bg(GtkWidget *w, const double *rgb, double alpha) {
	TinyMorphBin *self = (TinyMorphBin *)w;
	self->has_gpu_bg = true;
	self->bg_rgba.red = (float)rgb[0];
	self->bg_rgba.green = (float)rgb[1];
	self->bg_rgba.blue = (float)rgb[2];
	self->bg_rgba.alpha = (float)clamp_d(alpha, 0.0, 1.0);
}

static void tiny_morph_bin_invalidate_cache(GtkWidget *w, bool allow_cache) {
	TinyMorphBin *self = (TinyMorphBin *)w;
	g_clear_pointer(&self->cached_child_node, gsk_render_node_unref);
	self->last_meas_tw = -1;
	self->last_meas_th = -1;
	self->node_cache_allowed = allow_cache;
}

static void tiny_morph_bin_set_node_cache(GtkWidget *w, bool allow_cache) {
	TinyMorphBin *self = (TinyMorphBin *)w;
	if (!allow_cache && self->cached_child_node) {
		g_clear_pointer(&self->cached_child_node, gsk_render_node_unref);
	}
	self->node_cache_allowed = allow_cache;
}

static void tiny_morph_bin_update(GtkWidget *w, int dw, int dh, int tw, int th,
		double r, double content_alpha) {
	TinyMorphBin *self = (TinyMorphBin *)w;
	if (dw < 1) dw = 1;
	if (dh < 1) dh = 1;
	if (tw < 1) tw = 1;
	if (th < 1) th = 1;
	bool sz_changed = (self->disp_w != dw || self->disp_h != dh ||
		self->target_w != tw || self->target_h != th);
	if (self->target_w != tw || self->target_h != th) {
		g_clear_pointer(&self->cached_child_node, gsk_render_node_unref);
	}
	self->disp_w = dw;
	self->disp_h = dh;
	self->target_w = tw;
	self->target_h = th;
	self->corner_r = (float)r;
	self->content_alpha = (float)clamp_d(content_alpha, 0.0, 1.0);
	if (sz_changed) gtk_widget_queue_resize(w);
	gtk_widget_queue_draw(w);
}

static void on_island_bg_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	draw_m3_surface_card(cr, &app->m3, 0.0, 0.0, (double)width, (double)height,
		app->isl_r, app->isl_alpha, false);
}

static void update_surface_input_rect(GtkWidget *win, int x, int y, int w, int h) {
	GtkNative *nat = GTK_NATIVE(win);
	if (!nat) return;
	GdkSurface *surf = gtk_native_get_surface(nat);
	if (!surf) return;
	if (w <= 0 || h <= 0) {
		cairo_region_t *empty = cairo_region_create();
		gdk_surface_set_input_region(surf, empty);
		cairo_region_destroy(empty);
		return;
	}
	cairo_rectangle_int_t rc = {x, y, w, h};
	cairo_region_t *reg = cairo_region_create_rectangle(&rc);
	gdk_surface_set_input_region(surf, reg);
	cairo_region_destroy(reg);
}

static void spring_step(double *val, double *vel, double target, double k, double damp, double dt) {
	double accel = k * (target - *val) - damp * (*vel);
	*vel += accel * dt;
	*val += (*vel) * dt;
}

static void sync_island_widgets(struct bar_app *app) {
	int ix = (int)lround(app->isl_x);
	int iy = (int)lround(app->isl_y);
	int iw = (int)lround(app->isl_w);
	int ih = (int)lround(app->isl_h);
	if (iw < 2) iw = 2;
	if (ih < 2) ih = 2;

	double cw = (app->isl_cw > 1.0) ? app->isl_cw : 1.0;
	double ch = (app->isl_ch > 1.0) ? app->isl_ch : 1.0;
	double open_ratio = fmin(app->isl_w / cw, app->isl_h / ch);
	double content_alpha = clamp_d((open_ratio - 0.34) / 0.44, 0.0, 1.0) * app->isl_alpha;

	if (app->island_bg_area && gtk_widget_get_visible(app->island_bg_area)) {
		gtk_widget_set_visible(app->island_bg_area, FALSE);
	}
	tiny_morph_bin_set_bg(app->island_card, app->m3.surface,
		((app->island_page == ISLAND_LAUNCHER || app->island_page == ISLAND_WALLPAPER) ? 0.84 : 0.97) * app->isl_alpha);
	if (app->island_stack) {
		bool anim_phase = (app->island_phase == ANIM_OPENING || app->island_phase == ANIM_CLOSING);
		tiny_morph_bin_set_node_cache(app->island_card,
			anim_phase && !gtk_stack_get_transition_running(GTK_STACK(app->island_stack)));
	}
	gtk_fixed_move(GTK_FIXED(app->island_fixed), app->island_card, (double)ix, (double)iy);
	tiny_morph_bin_update(app->island_card, iw, ih,
		(int)lround(cw), (int)lround(ch), app->isl_r, content_alpha);

	if (app->island_phase != ANIM_CLOSING) {
		update_surface_input_rect(app->island_win, ix, iy, iw, ih);
	} else {
		update_surface_input_rect(app->island_win, 0, 0, 0, 0);
	}
}

static gboolean on_island_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
	struct bar_app *app = user_data;
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	gint64 nom_us = bar_nom_dt_us(app);
	gint64 dt_us = (app->isl_last_us > 0) ? (now_us - app->isl_last_us) : nom_us;
	if (dt_us <= 0 || dt_us > nom_us * 3) dt_us = nom_us;
	if (dt_us > 33333) dt_us = 33333;
	app->isl_last_us = now_us;
	double dt = (double)dt_us / 1000000.0;

	double k = (app->island_phase == ANIM_CLOSING) ? 440.0 : 320.0;
	double damp = (app->island_phase == ANIM_CLOSING) ? 42.0 : 34.0;

	spring_step(&app->isl_x, &app->isl_vx, app->isl_tx, k, damp, dt);
	spring_step(&app->isl_y, &app->isl_vy, app->isl_ty, k, damp, dt);
	spring_step(&app->isl_w, &app->isl_vw, app->isl_tw, k, damp, dt);
	spring_step(&app->isl_h, &app->isl_vh, app->isl_th, k, damp, dt);
	if (app->isl_w < 40.0) app->isl_w = 40.0;
	if (app->isl_h < 24.0) app->isl_h = 24.0;

	app->isl_r = lerp_d(app->isl_r, app->isl_tr, 1.0 - exp(-18.0 * dt));
	double target_a = (app->island_phase == ANIM_CLOSING) ? 0.0 : 1.0;
	app->isl_alpha = lerp_d(app->isl_alpha, target_a, 1.0 - exp(-22.0 * dt));

	sync_island_widgets(app);

	bool settled = fabs(app->isl_x - app->isl_tx) < 0.4 &&
		fabs(app->isl_y - app->isl_ty) < 0.4 &&
		fabs(app->isl_w - app->isl_tw) < 0.4 &&
		fabs(app->isl_h - app->isl_th) < 0.4 &&
		fabs(app->isl_vx) < 3.0 && fabs(app->isl_vw) < 3.0 &&
		fabs(app->isl_alpha - target_a) < 0.02;

	if (settled) {
		app->isl_x = app->isl_tx;
		app->isl_y = app->isl_ty;
		app->isl_w = app->isl_tw;
		app->isl_h = app->isl_th;
		app->isl_r = app->isl_tr;
		app->isl_alpha = target_a;
		app->isl_vx = app->isl_vy = app->isl_vw = app->isl_vh = 0.0;
		app->isl_last_us = 0;
		app->isl_tick_id = 0;
		if (app->island_phase == ANIM_CLOSING) {
			app->island_phase = ANIM_HIDDEN;
			app->island_page = ISLAND_NONE;
			sync_island_widgets(app);
			gtk_widget_set_visible(app->island_win, FALSE);
			ipc_send(app, "RESTORE_FOCUS\n");
		} else {
			app->island_phase = ANIM_OPEN;
			sync_island_widgets(app);
		}
		return G_SOURCE_REMOVE;
	}
	(void)widget;
	return G_SOURCE_CONTINUE;
}

static void get_island_page_dims(enum island_page page, double *w, double *h) {
	switch (page) {
	case ISLAND_LAUNCHER:  *w = 340.0; *h = 440.0; break;
	case ISLAND_NETWORK:
	case ISLAND_BLUETOOTH: *w = 340.0; *h = 335.0; break;
	case ISLAND_AUDIO:     *w = 320.0; *h = 178.0; break;
	case ISLAND_MEDIA:     *w = 330.0; *h = 188.0; break;
	case ISLAND_CLOCK:     *w = 340.0; *h = 350.0; break;
	case ISLAND_POWER:     *w = 560.0; *h = 128.0; break;
	case ISLAND_HOME:      *w = 520.0; *h = 380.0; break;
	case ISLAND_WALLPAPER: *w = 740.0; *h = 490.0; break;
	default:               *w = 320.0; *h = 220.0; break;
	}
}

static const char *island_page_name(enum island_page page) {
	switch (page) {
	case ISLAND_LAUNCHER:  return "launcher";
	case ISLAND_NETWORK:
	case ISLAND_BLUETOOTH: return "connect";
	case ISLAND_AUDIO:     return "audio";
	case ISLAND_MEDIA:     return "media";
	case ISLAND_CLOCK:     return "clock";
	case ISLAND_POWER:     return "power";
	case ISLAND_HOME:      return "home";
	case ISLAND_WALLPAPER: return "wallpaper";
	default:               return "launcher";
	}
}

static double get_pill_center_x(struct bar_app *app, GtkWidget *pill) {
	if (!pill || !app->bar_root) return 120.0;
	graphene_rect_t b;
	if (!gtk_widget_compute_bounds(pill, app->bar_root, &b)) return 120.0;
	return 10.0 + (double)b.origin.x + (double)b.size.width * 0.5;
}

static void hide_menu(struct bar_app *app);
static void refresh_network_bt_page(struct bar_app *app, bool rescan_wifi);
static void refresh_audio_page(struct bar_app *app);
static void poll_sys_telemetry(struct bar_app *app);
static gboolean on_media_eq_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data);
static void start_media_eq_capture(struct bar_app *app);
static void stop_media_eq_capture(struct bar_app *app);
static gboolean on_clock_tank_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data);
static void hide_wifi_pw_panel(struct bar_app *app);
static void poll_async_status(struct bar_app *app);
static void populate_wallpaper_grid(struct bar_app *app);

static void hide_island(struct bar_app *app) {
	if (!app->island_win || app->island_phase == ANIM_HIDDEN ||
			app->island_phase == ANIM_CLOSING) {
		return;
	}
	hide_wifi_pw_panel(app);
	int win_w = gtk_widget_get_width(app->bar_win);
	if (win_w < 640) win_w = 1280;
	double screen_w = (double)(win_w + 20);

	app->island_phase = ANIM_CLOSING;
	app->isl_tx = clamp_d(app->isl_anchor_cx - 72.0, 12.0, screen_w - 156.0);
	app->isl_ty = 2.0;
	app->isl_tw = 144.0;
	app->isl_th = 34.0;
	app->isl_tr = 17.0;
	if (app->isl_tick_id == 0) {
		GdkFrameClock *fc = gtk_widget_get_frame_clock(app->island_win);
		app->isl_last_us = fc ? gdk_frame_clock_get_frame_time(fc) : 0;
		app->isl_tick_id = gtk_widget_add_tick_callback(
			app->island_win, on_island_tick, app, NULL);
	}
}

static void sync_conn_tab_ui(struct bar_app *app, bool show_bt) {
	if (!app->conn_sub_stack) return;
	if (show_bt) hide_wifi_pw_panel(app);
	gtk_stack_set_visible_child_name(GTK_STACK(app->conn_sub_stack),
		show_bt ? "bt" : "wifi");
	if (app->conn_seg_wifi && app->conn_seg_bt) {
		if (show_bt) {
			gtk_widget_remove_css_class(app->conn_seg_wifi, "di-chip-active");
			gtk_widget_add_css_class(app->conn_seg_bt, "di-chip-active");
		} else {
			gtk_widget_add_css_class(app->conn_seg_wifi, "di-chip-active");
			gtk_widget_remove_css_class(app->conn_seg_bt, "di-chip-active");
		}
	}
}

static void show_island(struct bar_app *app, enum island_page page, GtkWidget *anchor_pill) {
	if (!app->island_win) return;
	hide_menu(app);

	int win_w = gtk_widget_get_width(app->bar_win);
	if (win_w < 640) win_w = 1280;
	double screen_w = (double)(win_w + 20);

	double tw = 340.0, th = 300.0;
	get_island_page_dims(page, &tw, &th);
	if (tw > screen_w - 24.0) tw = screen_w - 24.0;

	double acx = anchor_pill ? get_pill_center_x(app, anchor_pill) : (screen_w * 0.5);
	app->isl_anchor_cx = acx;

	double tx = clamp_d(acx - tw * 0.5, 12.0, screen_w - tw - 12.0);
	double ty = 6.0;
	if (page == ISLAND_LAUNCHER || page == ISLAND_WALLPAPER) {
		int oh = (app->out_h > 0) ? (app->out_h - 50) : 670;
		tx = clamp_d((screen_w - tw) * 0.5, 12.0, screen_w - tw - 12.0);
		ty = clamp_d(((double)oh - th) * 0.42, 12.0, (double)oh - th - 12.0);
	} else if (page == ISLAND_POWER) {
		tx = clamp_d((screen_w - tw) * 0.5, 12.0, screen_w - tw - 12.0);
		ty = 6.0;
	}

	bool was_hidden = (app->island_phase == ANIM_HIDDEN);
	app->island_page = page;
	app->island_phase = ANIM_OPENING;
	app->isl_tx = tx;
	app->isl_ty = ty;
	app->isl_tw = tw;
	app->isl_th = th;
	app->isl_cw = tw;
	app->isl_ch = th;
	app->isl_tr = 26.0;

	if (was_hidden) {
		app->isl_x = clamp_d(acx - 72.0, 12.0, screen_w - 156.0);
		app->isl_y = 2.0;
		app->isl_w = 144.0;
		app->isl_h = 34.0;
		app->isl_r = 17.0;
		app->isl_alpha = 0.20;
		app->isl_vx = app->isl_vy = app->isl_vw = app->isl_vh = 0.0;
	}

	gtk_stack_set_transition_duration(GTK_STACK(app->island_stack), was_hidden ? 0 : 170);
	gtk_stack_set_visible_child_name(GTK_STACK(app->island_stack), island_page_name(page));

	if (page == ISLAND_LAUNCHER) {
		if (gtk_editable_get_text(GTK_EDITABLE(app->search_entry))[0] != '\0') {
			gtk_editable_set_text(GTK_EDITABLE(app->search_entry), "");
		}
	} else if (page == ISLAND_WALLPAPER) {
		if (app->wp_search_entry &&
				gtk_editable_get_text(GTK_EDITABLE(app->wp_search_entry))[0] != '\0') {
			gtk_editable_set_text(GTK_EDITABLE(app->wp_search_entry), "");
		}
		if (!app->wp_loaded) {
			populate_wallpaper_grid(app);
		}
	} else if (page == ISLAND_NETWORK || page == ISLAND_BLUETOOTH) {
		sync_conn_tab_ui(app, page == ISLAND_BLUETOOTH);
		refresh_network_bt_page(app, false);
	} else if (page == ISLAND_AUDIO) {
		refresh_audio_page(app);
	} else if (page == ISLAND_MEDIA) {
		start_media_eq_capture(app);
		if (app->media_eq_area && app->eq_tick_id == 0) {
			app->eq_last_us = 0;
			app->eq_tick_id = gtk_widget_add_tick_callback(
				app->media_eq_area, on_media_eq_tick, app, NULL);
		}
	} else {
		stop_media_eq_capture(app);
	}
	if (page == ISLAND_CLOCK || page == ISLAND_HOME) {
		poll_sys_telemetry(app);
		if (!app->clock_cal_view && app->clock_tank_area && app->tank_tick_id == 0) {
			app->tank_last_us = 0;
			app->tank_tick_id = gtk_widget_add_tick_callback(
				app->clock_tank_area, on_clock_tank_tick, app, NULL);
		}
		time_t now = time(NULL);
		struct tm tm_now;
		localtime_r(&now, &tm_now);
		char buf[64];
		strftime(buf, sizeof(buf), "%H:%M:%S", &tm_now);
		gtk_label_set_text(GTK_LABEL(app->clock_hero_lbl), buf);
		const char *loc = getenv("LC_ALL");
		if (!loc || !loc[0]) loc = getenv("LANG");
		strftime(buf, sizeof(buf), (loc && strncmp(loc, "zh", 2) == 0) ? "%m月%d日 · 星期%a" : "%b %d · %a", &tm_now);
		gtk_label_set_text(GTK_LABEL(app->clock_date_lbl), buf);
	}

	tiny_morph_bin_invalidate_cache(app->island_card, was_hidden);
	sync_island_widgets(app);
	gtk_widget_set_visible(app->island_win, TRUE);
	gtk_window_present(GTK_WINDOW(app->island_win));
	if (page == ISLAND_LAUNCHER) {
		gtk_widget_grab_focus(app->search_entry);
	} else if (page == ISLAND_WALLPAPER && app->wp_search_entry) {
		gtk_widget_grab_focus(app->wp_search_entry);
	}

	if (app->isl_tick_id == 0) {
		GdkFrameClock *fc = gtk_widget_get_frame_clock(app->island_win);
		app->isl_last_us = fc ? gdk_frame_clock_get_frame_time(fc) : 0;
		app->isl_tick_id = gtk_widget_add_tick_callback(
			app->island_win, on_island_tick, app, NULL);
	}
}

static void toggle_island(struct bar_app *app, enum island_page page, GtkWidget *anchor_pill) {
	if ((app->island_phase == ANIM_OPEN || app->island_phase == ANIM_OPENING) &&
			app->island_page == page) {
		hide_island(app);
	} else {
		show_island(app, page, anchor_pill);
	}
}

/* --- Win11-Inspired Material You Desktop Right-Click Menu --- */

static void on_menu_bg_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	draw_m3_surface_card(cr, &app->m3, 0.0, 0.0, (double)width, (double)height,
		16.0, app->menu_alpha, true);
}

static void sync_menu_widgets(struct bar_app *app) {
	double sw = app->menu_w * app->menu_scale;
	double sh = app->menu_h * app->menu_scale;
	int mx = (int)lround(app->menu_x + (app->menu_w - sw) * 0.5);
	int my = (int)lround(app->menu_y);
	int mw = (int)lround(sw);
	int mh = (int)lround(sh);
	if (mw < 40) mw = 40;
	if (mh < 40) mh = 40;

	if (app->menu_bg_area && gtk_widget_get_visible(app->menu_bg_area)) {
		gtk_widget_set_visible(app->menu_bg_area, FALSE);
	}
	tiny_morph_bin_set_bg(app->menu_card, app->m3.surface_container, 0.97 * app->menu_alpha);
	if (app->menu_stack) {
		bool anim_phase = (app->menu_phase == ANIM_OPENING || app->menu_phase == ANIM_CLOSING);
		tiny_morph_bin_set_node_cache(app->menu_card,
			anim_phase && !gtk_stack_get_transition_running(GTK_STACK(app->menu_stack)));
	}
	gtk_fixed_move(GTK_FIXED(app->menu_fixed), app->menu_card, (double)mx, (double)my);
	tiny_morph_bin_update(app->menu_card, mw, mh,
		(int)lround(app->menu_tw), (int)lround(app->menu_th), 16.0, app->menu_alpha);

	if (app->menu_phase != ANIM_CLOSING) {
		update_surface_input_rect(app->menu_win, mx, my, mw, mh);
	} else {
		update_surface_input_rect(app->menu_win, 0, 0, 0, 0);
	}
}

static gboolean on_menu_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
	struct bar_app *app = user_data;
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	gint64 nom_us = bar_nom_dt_us(app);
	gint64 dt_us = (app->menu_last_us > 0) ? (now_us - app->menu_last_us) : nom_us;
	if (dt_us <= 0 || dt_us > nom_us * 3) dt_us = nom_us;
	if (dt_us > 33333) dt_us = 33333;
	app->menu_last_us = now_us;
	double dt = (double)dt_us / 1000000.0;

	double target_s = (app->menu_phase == ANIM_CLOSING) ? 0.88 : 1.0;
	double target_a = (app->menu_phase == ANIM_CLOSING) ? 0.0 : 1.0;
	double k = (app->menu_phase == ANIM_CLOSING) ? 420.0 : 340.0;
	double d = (app->menu_phase == ANIM_CLOSING) ? 40.0 : 32.0;

	spring_step(&app->menu_scale, &app->menu_vscale, target_s, k, d, dt);
	spring_step(&app->menu_w, &app->menu_vw, app->menu_tw, k, d, dt);
	spring_step(&app->menu_h, &app->menu_vh, app->menu_th, k, d, dt);
	app->menu_scale = clamp_d(app->menu_scale, 0.78, 1.02);
	app->menu_alpha = lerp_d(app->menu_alpha, target_a, 1.0 - exp(-22.0 * dt));
	app->menu_x = lerp_d(app->menu_x, app->menu_tx, 1.0 - exp(-24.0 * dt));
	app->menu_y = lerp_d(app->menu_y, app->menu_ty, 1.0 - exp(-24.0 * dt));

	sync_menu_widgets(app);

	bool settled = fabs(app->menu_scale - target_s) < 0.004 &&
		fabs(app->menu_w - app->menu_tw) < 0.5 &&
		fabs(app->menu_h - app->menu_th) < 0.5 &&
		fabs(app->menu_alpha - target_a) < 0.02;
	if (settled) {
		app->menu_scale = target_s;
		app->menu_w = app->menu_tw;
		app->menu_h = app->menu_th;
		app->menu_alpha = target_a;
		app->menu_vscale = app->menu_vw = app->menu_vh = 0.0;
		app->menu_last_us = 0;
		app->menu_tick_id = 0;
		if (app->menu_phase == ANIM_CLOSING) {
			app->menu_phase = ANIM_HIDDEN;
			sync_menu_widgets(app);
			gtk_widget_set_visible(app->menu_win, FALSE);
			ipc_send(app, "RESTORE_FOCUS\n");
		} else {
			app->menu_phase = ANIM_OPEN;
			sync_menu_widgets(app);
		}
		return G_SOURCE_REMOVE;
	}
	(void)widget;
	return G_SOURCE_CONTINUE;
}

static void ensure_menu_tick(struct bar_app *app) {
	if (app->menu_tick_id == 0 && app->menu_win) {
		GdkFrameClock *fc = gtk_widget_get_frame_clock(app->menu_win);
		app->menu_last_us = fc ? gdk_frame_clock_get_frame_time(fc) : 0;
		app->menu_tick_id = gtk_widget_add_tick_callback(
			app->menu_win, on_menu_tick, app, NULL);
	}
}

static void hide_menu(struct bar_app *app) {
	if (!app->menu_win || app->menu_phase == ANIM_HIDDEN ||
			app->menu_phase == ANIM_CLOSING) {
		return;
	}
	app->menu_phase = ANIM_CLOSING;
	ensure_menu_tick(app);
}

#define TR(zh, en) (is_zh_locale() ? (zh) : (en))

static bool is_zh_locale(void) {
	static int cached = -1;
	if (cached < 0) {
		const char *loc = g_getenv("LC_ALL");
		if (!loc || !loc[0]) loc = g_getenv("LC_MESSAGES");
		if (!loc || !loc[0]) loc = g_getenv("LANG");
		cached = (loc && g_str_has_prefix(loc, "zh")) ? 1 : 0;
	}
	return cached == 1;
}

static int clamp_int(int v, int lo, int hi) {
	return (v < lo) ? lo : (v > hi ? hi : v);
}

static void sync_display_controls(struct bar_app *app) {
	int cur_w = (app->out_w > 0) ? app->out_w : 1280;
	int cur_h = (app->out_h > 0) ? app->out_h : 720;
	int cur_hz = (int)lround((double)app->out_mhz / 1000.0);
	if (cur_hz <= 0) cur_hz = 60;

	if (app->menu_out_badge) {
		char bbuf[128];
		snprintf(bbuf, sizeof(bbuf), "%d×%d · %dHz", cur_w, cur_h, cur_hz);
		gtk_label_set_text(GTK_LABEL(app->menu_out_badge), bbuf);
	}

	if (app->menu_w_spin) {
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->menu_w_spin),
			(double)clamp_int(cur_w, DISP_MIN_W, DISP_MAX_W));
	}
	if (app->menu_h_spin) {
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->menu_h_spin),
			(double)clamp_int(cur_h, DISP_MIN_H, DISP_MAX_H));
	}
	int clamped_hz = clamp_int(cur_hz, DISP_MIN_HZ, DISP_MAX_HZ);
	if (app->menu_hz_spin) {
		gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->menu_hz_spin), (double)clamped_hz);
	}
}

static void apply_custom_display_mode(struct bar_app *app) {
	if (!app->menu_w_spin || !app->menu_h_spin || !app->menu_hz_spin) return;
	gtk_spin_button_update(GTK_SPIN_BUTTON(app->menu_w_spin));
	gtk_spin_button_update(GTK_SPIN_BUTTON(app->menu_h_spin));
	gtk_spin_button_update(GTK_SPIN_BUTTON(app->menu_hz_spin));

	int w = clamp_int(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->menu_w_spin)),
		DISP_MIN_W, DISP_MAX_W);
	int h = clamp_int(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->menu_h_spin)),
		DISP_MIN_H, DISP_MAX_H);
	int hz = clamp_int(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(app->menu_hz_spin)),
		DISP_MIN_HZ, DISP_MAX_HZ);

	gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->menu_w_spin), (double)w);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->menu_h_spin), (double)h);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(app->menu_hz_spin), (double)hz);

	char msg[64];
	snprintf(msg, sizeof(msg), "SET_OUTPUT %d %d %d\n", w, h, hz * 1000);
	ipc_send(app, msg);
}

static void on_disp_apply_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	apply_custom_display_mode(user_data);
}

static void on_disp_spin_activate(GtkSpinButton *spin, gpointer user_data) {
	(void)spin;
	apply_custom_display_mode(user_data);
}

static void on_theme_moon_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	if (!app->is_light_theme) return;
	app->is_light_theme = false;
	start_theme_transition(app, false);
}

static void on_theme_sun_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	if (app->is_light_theme) return;
	app->is_light_theme = true;
	start_theme_transition(app, false);
}

static void show_desktop_menu(struct bar_app *app, int cx, int cy) {
	if (!app->menu_win) return;
	hide_island(app);

	int bw = gtk_widget_get_width(app->bar_win);
	int ow = (app->out_w > 0) ? app->out_w : (bw > 600 ? bw + 20 : 1280);
	int oh = (app->out_h > 0) ? (app->out_h - 50) : 670;
	double mw = 216.0;
	double mh = 192.0;

	double tx = clamp_d((double)cx, 10.0, (double)ow - mw - 12.0);
	double ty = clamp_d((double)cy, 8.0, (double)oh - mh - 12.0);

	gtk_stack_set_transition_type(GTK_STACK(app->menu_stack), GTK_STACK_TRANSITION_TYPE_NONE);
	gtk_stack_set_visible_child_name(GTK_STACK(app->menu_stack), "main");
	gtk_stack_set_transition_type(GTK_STACK(app->menu_stack),
		GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
	sync_display_controls(app);

	app->menu_phase = ANIM_OPENING;
	app->menu_tx = tx;
	app->menu_ty = ty;
	app->menu_tw = mw;
	app->menu_th = mh;
	app->menu_x = tx;
	app->menu_y = ty;
	app->menu_w = mw;
	app->menu_h = mh;
	app->menu_scale = 0.88;
	app->menu_alpha = 0.05;
	app->menu_vscale = app->menu_vw = app->menu_vh = 0.0;

	sync_menu_widgets(app);
	gtk_widget_set_visible(app->menu_win, TRUE);
	gtk_window_present(GTK_WINDOW(app->menu_win));
	gtk_window_set_focus(GTK_WINDOW(app->menu_win), NULL);
	ensure_menu_tick(app);
}

/* --- Action Handlers --- */

static void on_win_pill_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *id = g_object_get_data(G_OBJECT(btn), "win-id");
	if (!id) return;
	char *cmd = g_strdup_printf("FOCUS %s\n", id);
	ipc_send(app, cmd);
	g_free(cmd);
	ipc_send(app, "SPAWN_PENDING\n");
	hide_island(app);
}

static void on_win_close_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *id = g_object_get_data(G_OBJECT(btn), "win-id");
	if (!id) return;
	char *cmd = g_strdup_printf("CLOSE %s\n", id);
	ipc_send(app, cmd);
	g_free(cmd);
}

static void toggle_draw_pad(struct bar_app *app);

static GtkWidget *make_app_icon_widget(struct bar_app *app, const char *app_id,
		const char *title, int px) {
	char *aid_l = g_ascii_strdown(app_id ? app_id : "", -1);
	char *ttl_l = g_ascii_strdown(title ? title : "", -1);

	if (strstr(aid_l, "tiny-files") || strstr(aid_l, "tinyniri.files") ||
			strstr(ttl_l, "tiny files")) {
		g_free(aid_l);
		g_free(ttl_l);
		return make_vector_icon_ex(app, NULL, SVG_FOLDER, px, ICON_PRIMARY, false);
	}

	GIcon *matched = NULL;
	GList *all_apps = g_app_info_get_all();
	for (GList *l = all_apps; l != NULL && !matched; l = l->next) {
		GAppInfo *info = G_APP_INFO(l->data);
		const char *did = g_app_info_get_id(info);
		const char *exec = g_app_info_get_executable(info);
		const char *wm = G_IS_DESKTOP_APP_INFO(info)
			? g_desktop_app_info_get_startup_wm_class(G_DESKTOP_APP_INFO(info)) : NULL;
		const char *dname = g_app_info_get_display_name(info);
		char *did_l = did ? g_ascii_strdown(did, -1) : NULL;
		if (did_l && g_str_has_suffix(did_l, ".desktop")) {
			did_l[strlen(did_l) - 8] = '\0';
		}
		char *exec_b = exec ? g_path_get_basename(exec) : NULL;
		char *exec_l = exec_b ? g_ascii_strdown(exec_b, -1) : NULL;
		char *wm_l = wm ? g_ascii_strdown(wm, -1) : NULL;
		char *dn_l = dname ? g_ascii_strdown(dname, -1) : NULL;

		bool hit = false;
		if (aid_l[0]) {
			if ((did_l && strcmp(did_l, aid_l) == 0) ||
					(wm_l && strcmp(wm_l, aid_l) == 0) ||
					(exec_l && strcmp(exec_l, aid_l) == 0) ||
					(did_l && strstr(did_l, aid_l)) ||
					(dn_l && strcmp(dn_l, aid_l) == 0)) {
				hit = true;
			}
		}
		if (!hit && ttl_l[0] && dn_l && dn_l[0] && strstr(ttl_l, dn_l)) {
			hit = true;
		}
		if (hit) {
			GIcon *gi = g_app_info_get_icon(info);
			if (gi) matched = g_object_ref(gi);
		}
		g_free(did_l);
		g_free(exec_b);
		g_free(exec_l);
		g_free(wm_l);
		g_free(dn_l);
	}
	g_list_free_full(all_apps, g_object_unref);

	GtkWidget *img = NULL;
	if (matched) {
		img = gtk_image_new_from_gicon(matched);
		g_object_unref(matched);
	} else {
		GdkDisplay *disp = gdk_display_get_default();
		GtkIconTheme *theme = disp ? gtk_icon_theme_get_for_display(disp) : NULL;
		if (theme && aid_l[0] && gtk_icon_theme_has_icon(theme, aid_l)) {
			img = gtk_image_new_from_icon_name(aid_l);
		} else {
			img = gtk_image_new_from_icon_name("application-x-executable");
		}
	}
	gtk_image_set_pixel_size(GTK_IMAGE(img), px);
	g_free(aid_l);
	g_free(ttl_l);
	return img;
}

static void on_dock_app_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *id = g_object_get_data(G_OBJECT(btn), "win-id");
	if (!id) return;
	char *cmd = g_strdup_printf("FOCUS %s\n", id);
	ipc_send(app, cmd);
	g_free(cmd);
	if (app->draw_open) toggle_draw_pad(app);
}

static void rebuild_running_pills(struct bar_app *app) {
	if (!app->running_box && !app->draw_apps_flow) return;
	GString *sig = g_string_new("");
	if (app->pending_wins) {
		for (guint i = 0; i < app->pending_wins->len; i++) {
			struct win_entry *w = g_ptr_array_index(app->pending_wins, i);
			g_string_append_printf(sig, "%s:%d:%d:%s:%s|",
				w->id ? w->id : "", w->focused ? 1 : 0, w->ws,
				w->app_id ? w->app_id : "", w->title ? w->title : "");
		}
	}
	if (app->last_wins_sig && strcmp(app->last_wins_sig, sig->str) == 0) {
		g_string_free(sig, TRUE);
		return;
	}
	g_free(app->last_wins_sig);
	app->last_wins_sig = g_string_free(sig, FALSE);

	if (app->running_box) {
		GtkWidget *child;
		while ((child = gtk_widget_get_first_child(app->running_box)) != NULL) {
			gtk_box_remove(GTK_BOX(app->running_box), child);
		}
		if (!app->pending_wins || app->pending_wins->len == 0) {
			gtk_widget_set_visible(app->running_box, FALSE);
			if (app->running_scroll) gtk_widget_set_visible(app->running_scroll, FALSE);
		} else {
			gtk_widget_set_visible(app->running_box, TRUE);
			if (app->running_scroll) gtk_widget_set_visible(app->running_scroll, TRUE);
			for (guint i = 0; i < app->pending_wins->len; i++) {
				struct win_entry *w = g_ptr_array_index(app->pending_wins, i);
				const char *display_title = (w->title && w->title[0]) ? w->title : "Window";
				char *pill_text = g_strdup_printf("%d · %s", w->ws, display_title);

				GtkWidget *wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
				GtkWidget *btn = gtk_button_new_with_label(pill_text);
				g_free(pill_text);
				GtkWidget *lbl = gtk_button_get_child(GTK_BUTTON(btn));
				if (GTK_IS_LABEL(lbl)) {
					gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
					gtk_label_set_max_width_chars(GTK_LABEL(lbl), 12);
				}
				gtk_widget_add_css_class(btn, "win-pill");
				if (w->focused) gtk_widget_add_css_class(btn, "win-pill-active");
				g_object_set_data_full(G_OBJECT(btn), "win-id", g_strdup(w->id), g_free);
				g_signal_connect(btn, "clicked", G_CALLBACK(on_win_pill_clicked), app);

				GtkWidget *xbtn = gtk_button_new_with_label("×");
				gtk_widget_add_css_class(xbtn, "win-pill");
				g_object_set_data_full(G_OBJECT(xbtn), "win-id", g_strdup(w->id), g_free);
				g_signal_connect(xbtn, "clicked", G_CALLBACK(on_win_close_clicked), app);

				gtk_box_append(GTK_BOX(wrap), btn);
				gtk_box_append(GTK_BOX(wrap), xbtn);
				gtk_box_append(GTK_BOX(app->running_box), wrap);
			}
		}
	}

	if (app->draw_apps_flow) {
		GtkWidget *child;
		while ((child = gtk_widget_get_first_child(app->draw_apps_flow)) != NULL) {
			gtk_flow_box_remove(GTK_FLOW_BOX(app->draw_apps_flow), child);
		}
		if (app->pending_wins) {
			for (guint i = 0; i < app->pending_wins->len; i++) {
				struct win_entry *w = g_ptr_array_index(app->pending_wins, i);
				GtkWidget *ov = gtk_overlay_new();
				gtk_widget_set_size_request(ov, 64, 64);

				GtkWidget *btn = gtk_button_new();
				gtk_widget_add_css_class(btn, "di-app-tile");
				if (w->focused) gtk_widget_add_css_class(btn, "di-app-tile-active");
				gtk_button_set_child(GTK_BUTTON(btn),
					make_app_icon_widget(app, w->app_id, w->title, 34));
				g_object_set_data_full(G_OBJECT(btn), "win-id", g_strdup(w->id), g_free);
				g_signal_connect(btn, "clicked", G_CALLBACK(on_dock_app_clicked), app);
				gtk_overlay_set_child(GTK_OVERLAY(ov), btn);

				GtkWidget *xbtn = gtk_button_new_with_label("×");
				gtk_widget_add_css_class(xbtn, "di-app-close");
				gtk_widget_set_halign(xbtn, GTK_ALIGN_END);
				gtk_widget_set_valign(xbtn, GTK_ALIGN_START);
				g_object_set_data_full(G_OBJECT(xbtn), "win-id", g_strdup(w->id), g_free);
				g_signal_connect(xbtn, "clicked", G_CALLBACK(on_win_close_clicked), app);
				gtk_overlay_add_overlay(GTK_OVERLAY(ov), xbtn);

				gtk_flow_box_append(GTK_FLOW_BOX(app->draw_apps_flow), ov);
			}
		}
	}
}

/* --- Bar Click Handlers (no black tooltips!) --- */

static void on_arch_hover_enter(GtkEventControllerMotion *ctrl, double x, double y,
		gpointer user_data) {
	(void)ctrl; (void)x; (void)y;
	struct bar_app *app = user_data;
	app->arch_hovered = true;
	if (app->arch_img) gtk_widget_queue_draw(app->arch_img);
}

static void on_arch_hover_leave(GtkEventControllerMotion *ctrl, gpointer user_data) {
	(void)ctrl;
	struct bar_app *app = user_data;
	app->arch_hovered = false;
	if (app->arch_img) gtk_widget_queue_draw(app->arch_img);
}

static void on_arch_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_LAUNCHER, GTK_WIDGET(btn));
}

static void on_bt_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_BLUETOOTH, GTK_WIDGET(btn));
}

static void on_media_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_MEDIA, GTK_WIDGET(btn));
}

static void on_clock_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_CLOCK, GTK_WIDGET(btn));
}

static void on_wifi_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_NETWORK, GTK_WIDGET(btn));
}

static void on_vol_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_AUDIO, GTK_WIDGET(btn));
}

static gboolean on_vol_scroll(GtkEventControllerScroll *ctrl,
		double dx, double dy, gpointer user_data) {
	(void)ctrl; (void)dx; (void)user_data;
	if (dy < 0) {
		const char *const argv[] = {
			"wpctl", "set-volume", "-l", "1.5", "@DEFAULT_AUDIO_SINK@", "5%+", NULL};
		run_fire_and_forget(argv);
	} else if (dy > 0) {
		const char *const argv[] = {
			"wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", "5%-", NULL};
		run_fire_and_forget(argv);
	}
	return TRUE;
}

static void on_power_clicked(GtkButton *btn, gpointer user_data) {
	toggle_island(user_data, ISLAND_POWER, GTK_WIDGET(btn));
}

/* --- Launcher Page --- */

static void spawn_tiny_files(void) {
	char exe_path[1024] = {0};
	ssize_t n = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
	if (n > 0) {
		exe_path[n] = '\0';
		char *dir = dirname(exe_path);
		char fpath[1280];
		snprintf(fpath, sizeof(fpath), "%s/tiny-files", dir);
		if (access(fpath, X_OK) == 0) {
			const char *const argv[] = {fpath, NULL};
			run_fire_and_forget(argv);
			return;
		}
	}
	const char *const argv[] = {"tiny-files", NULL};
	run_fire_and_forget(argv);
}

static void launch_flow_child(struct bar_app *app, GtkFlowBoxChild *child) {
	if (!child) return;
	if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "is-tiny-files")) == 1) {
		spawn_tiny_files();
		hide_island(app);
		return;
	}
	struct launcher_item *item = g_object_get_data(G_OBJECT(child), "launcher-item");
	if (!item || !item->app) return;

	bool launched = false;
	if (G_IS_DESKTOP_APP_INFO(item->app)) {
		GDesktopAppInfo *dinfo = G_DESKTOP_APP_INFO(item->app);
		const char *app_id = g_app_info_get_id(item->app);
		const char *cmdline = g_app_info_get_commandline(item->app);
		bool is_dbus_act = g_desktop_app_info_get_boolean(dinfo, "DBusActivatable");
		bool is_nautilus = (app_id && g_str_has_prefix(app_id, "org.gnome.Nautilus"));
		bool is_chrome = (app_id && (strstr(app_id, "Chrome") || strstr(app_id, "chrome") ||
			strstr(app_id, "chromium")));
		bool is_vscode = (app_id && (strstr(app_id, "VSCode") || strcmp(app_id, "code.desktop") == 0));
		bool is_wechat = (app_id && strstr(app_id, "wechat") != NULL);
		if ((is_dbus_act || is_nautilus || is_chrome || is_vscode || is_wechat) &&
				cmdline && cmdline[0]) {
			int argc = 0;
			char **argv = NULL;
			if (g_shell_parse_argv(cmdline, &argc, &argv, NULL) && argc > 0) {
				GPtrArray *clean = g_ptr_array_new();
				bool has_new_win = false;
				bool has_no_sandbox = false;
				bool has_user_data = false;
				bool has_ozone = false;
				for (int i = 0; i < argc; i++) {
					if (argv[i][0] == '%' && argv[i][1] != '\0' && argv[i][2] == '\0') {
						continue;
					}
					if (strcmp(argv[i], "--new-window") == 0) has_new_win = true;
					if (strcmp(argv[i], "--no-sandbox") == 0) has_no_sandbox = true;
					if (g_str_has_prefix(argv[i], "--user-data-dir")) has_user_data = true;
					if (g_str_has_prefix(argv[i], "--ozone-platform")) has_ozone = true;
					g_ptr_array_add(clean, argv[i]);
				}
				if (is_nautilus && !has_new_win) {
					g_ptr_array_add(clean, "--new-window");
				}
				char *root_data_arg = NULL;
				if (is_chrome || is_vscode) {
					if (!has_ozone) {
						g_ptr_array_add(clean, "--ozone-platform-hint=auto");
						g_ptr_array_add(clean, "--enable-wayland-ime");
					}
					if (geteuid() == 0) {
						if (!has_no_sandbox) g_ptr_array_add(clean, "--no-sandbox");
						if (!has_user_data) {
							const char *home = g_get_home_dir();
							root_data_arg = g_strdup_printf("--user-data-dir=%s/.config/%s",
								home ? home : "/root",
								is_vscode ? "vscode-root" : "google-chrome-root");
							g_ptr_array_add(clean, root_data_arg);
						}
					}
				}
				g_ptr_array_add(clean, NULL);
				char **child_env = NULL;
				if (is_wechat && !g_getenv("XDG_DOCUMENTS_DIR")) {
					const char *home = g_get_home_dir();
					char *docs = g_build_filename(home ? home : "/root", "Documents", NULL);
					g_mkdir_with_parents(docs, 0755);
					child_env = g_get_environ();
					child_env = g_environ_setenv(child_env, "XDG_DOCUMENTS_DIR", docs, TRUE);
					g_free(docs);
				}
				GError *serr = NULL;
				if (g_spawn_async(NULL, (char **)clean->pdata, child_env,
						G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL |
						G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, &serr)) {
					launched = true;
				} else {
					g_clear_error(&serr);
				}
				g_strfreev(child_env);
				g_free(root_data_arg);
				g_ptr_array_free(clean, TRUE);
				g_strfreev(argv);
			}
		}
	}

	if (!launched) {
		GdkAppLaunchContext *ctx = gdk_display_get_app_launch_context(gdk_display_get_default());
		GError *err = NULL;
		if (!g_app_info_launch(item->app, NULL, G_APP_LAUNCH_CONTEXT(ctx), &err)) {
			g_warning("Failed to launch %s: %s",
				g_app_info_get_display_name(item->app), err ? err->message : "unknown error");
			g_clear_error(&err);
		}
		if (ctx) g_object_unref(ctx);
	}
	ipc_send(app, "SPAWN_PENDING\n");
	hide_island(app);
}

static void on_flow_child_activated(GtkFlowBox *box, GtkFlowBoxChild *child, gpointer user_data) {
	(void)box;
	launch_flow_child(user_data, child);
}

static gboolean launcher_filter_func(GtkFlowBoxChild *child, gpointer user_data) {
	struct bar_app *app = user_data;
	struct launcher_item *item = g_object_get_data(G_OBJECT(child), "launcher-item");
	if (!item || !item->search_haystack) return FALSE;

	if (app->cat_filter && app->cat_filter[0]) {
		const char *cats = item->cats_lower ? item->cats_lower : "";
		if (strcmp(app->cat_filter, "dev") == 0) {
			if (!strstr(cats, "development") && !strstr(cats, "terminal") &&
					!strstr(cats, "system") && !strstr(item->search_haystack, "terminal") &&
					!strstr(item->search_haystack, "code")) {
				return FALSE;
			}
		} else if (strcmp(app->cat_filter, "net") == 0) {
			if (!strstr(cats, "network") && !strstr(cats, "audiovideo") &&
					!strstr(cats, "audio") && !strstr(cats, "video")) {
				return FALSE;
			}
		} else if (strcmp(app->cat_filter, "util") == 0) {
			if (!strstr(cats, "utility") && !strstr(cats, "settings") &&
					!strstr(cats, "office")) {
				return FALSE;
			}
		}
	}

	const char *query = gtk_editable_get_text(GTK_EDITABLE(app->search_entry));
	if (!query || query[0] == '\0') return TRUE;

	char *q_lower = g_utf8_strdown(query, -1);
	gboolean match = (strstr(item->search_haystack, q_lower) != NULL);
	g_free(q_lower);
	return match;
}

static void on_cat_chip_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *cat = g_object_get_data(G_OBJECT(btn), "cat-key");
	app->cat_filter = (cat && cat[0]) ? cat : NULL;
	for (int i = 0; i < 4; i++) {
		if (!app->cat_btns[i]) continue;
		if (app->cat_btns[i] == GTK_WIDGET(btn)) {
			gtk_widget_add_css_class(app->cat_btns[i], "di-chip-active");
		} else {
			gtk_widget_remove_css_class(app->cat_btns[i], "di-chip-active");
		}
	}
	gtk_flow_box_invalidate_filter(GTK_FLOW_BOX(app->flow_box));
}

static void on_search_changed(GtkEditable *entry, gpointer user_data) {
	(void)entry;
	struct bar_app *app = user_data;
	gtk_flow_box_invalidate_filter(GTK_FLOW_BOX(app->flow_box));
}

static void on_search_activate(GtkEntry *entry, gpointer user_data) {
	(void)entry;
	struct bar_app *app = user_data;
	for (int i = 0;; i++) {
		GtkFlowBoxChild *child = gtk_flow_box_get_child_at_index(
			GTK_FLOW_BOX(app->flow_box), i);
		if (!child) break;
		if (gtk_widget_get_child_visible(GTK_WIDGET(child)) &&
				launcher_filter_func(child, app)) {
			launch_flow_child(app, child);
			break;
		}
	}
}

static gboolean on_island_key_pressed(GtkEventControllerKey *ctrl,
		guint keyval, guint keycode, GdkModifierType state, gpointer user_data) {
	(void)ctrl; (void)keycode; (void)state;
	struct bar_app *app = user_data;
	if (keyval == GDK_KEY_Escape) {
		if (app && app->net_wifi_pw_box && gtk_widget_get_visible(app->net_wifi_pw_box)) {
			hide_wifi_pw_panel(app);
			return TRUE;
		}
		hide_island(app);
		return TRUE;
	}
	return FALSE;
}

static gboolean on_menu_key_pressed(GtkEventControllerKey *ctrl,
		guint keyval, guint keycode, GdkModifierType state, gpointer user_data) {
	(void)ctrl; (void)keycode; (void)state;
	if (keyval == GDK_KEY_Escape) {
		hide_menu(user_data);
		return TRUE;
	}
	return FALSE;
}

static gint compare_app_info(gconstpointer a, gconstpointer b) {
	GAppInfo *app_a = G_APP_INFO(*(GAppInfo **)a);
	GAppInfo *app_b = G_APP_INFO(*(GAppInfo **)b);
	const char *na = g_app_info_get_display_name(app_a);
	const char *nb = g_app_info_get_display_name(app_b);
	return g_utf8_collate(na ? na : "", nb ? nb : "");
}

static gboolean prewarm_launcher_icons_idle(gpointer user_data) {
	struct bar_app *app = user_data;
	if (!app->flow_box || !app->bar_win) {
		app->prewarm_id = 0;
		return G_SOURCE_REMOVE;
	}
	GdkDisplay *dpy = gtk_widget_get_display(app->bar_win);
	GtkIconTheme *theme = dpy ? gtk_icon_theme_get_for_display(dpy) : NULL;
	if (!theme) {
		app->prewarm_id = 0;
		return G_SOURCE_REMOVE;
	}
	int done = 0;
	while (done < 4 && app->prewarm_idx < 48) {
		GtkFlowBoxChild *child = gtk_flow_box_get_child_at_index(
			GTK_FLOW_BOX(app->flow_box), app->prewarm_idx);
		if (!child) {
			app->prewarm_id = 0;
			return G_SOURCE_REMOVE;
		}
		app->prewarm_idx++;
		struct launcher_item *item = g_object_get_data(G_OBJECT(child), "launcher-item");
		if (item && item->app) {
			GIcon *gicon = g_app_info_get_icon(item->app);
			GtkIconPaintable *pt = gicon
				? gtk_icon_theme_lookup_by_gicon(theme, gicon, 38, 1, GTK_TEXT_DIR_NONE, 0)
				: gtk_icon_theme_lookup_icon(theme, "application-x-executable", NULL, 38, 1, GTK_TEXT_DIR_NONE, 0);
			if (pt) {
				GtkSnapshot *snap = gtk_snapshot_new();
				gdk_paintable_snapshot(GDK_PAINTABLE(pt), snap, 38.0, 38.0);
				GskRenderNode *node = gtk_snapshot_free_to_node(snap);
				if (node) gsk_render_node_unref(node);
				g_object_unref(pt);
			}
		}
		done++;
	}
	if (app->prewarm_idx >= 48) {
		app->prewarm_id = 0;
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void populate_launcher_apps(struct bar_app *app) {
	{
		GtkWidget *tile = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		gtk_widget_set_size_request(tile, -1, 30);
		gtk_widget_set_hexpand(tile, TRUE);
		gtk_widget_set_halign(tile, GTK_ALIGN_FILL);
		gtk_widget_set_valign(tile, GTK_ALIGN_CENTER);
		gtk_widget_add_css_class(tile, "app-tile");
		GtkWidget *ico = make_vector_icon(app, NULL, SVG_FOLDER, 20, ICON_PRIMARY);
		GtkWidget *lbl = gtk_label_new(TR("文件管理", "Files"));
		gtk_widget_set_halign(lbl, GTK_ALIGN_START);
		gtk_widget_set_hexpand(lbl, TRUE);
		gtk_widget_add_css_class(lbl, "app-title");
		gtk_box_append(GTK_BOX(tile), ico);
		gtk_box_append(GTK_BOX(tile), lbl);
		GtkWidget *flow_child = gtk_flow_box_child_new();
		gtk_flow_box_child_set_child(GTK_FLOW_BOX_CHILD(flow_child), tile);
		g_object_set_data(G_OBJECT(flow_child), "is-tiny-files", GINT_TO_POINTER(1));
		struct launcher_item *item = g_new0(struct launcher_item, 1);
		item->search_haystack = g_strdup("文件管理 files tiny-files nautilus explorer");
		item->cats_lower = g_strdup("system utility");
		g_object_set_data_full(G_OBJECT(flow_child), "launcher-item", item, free_launcher_item);
		gtk_flow_box_append(GTK_FLOW_BOX(app->flow_box), flow_child);
	}

	GList *all_apps = g_app_info_get_all();
	GPtrArray *visible = g_ptr_array_new();
	for (GList *l = all_apps; l != NULL; l = l->next) {
		GAppInfo *info = G_APP_INFO(l->data);
		if (g_app_info_should_show(info)) {
			g_ptr_array_add(visible, g_object_ref(info));
		}
	}
	g_list_free_full(all_apps, g_object_unref);
	g_ptr_array_sort(visible, compare_app_info);

	for (guint i = 0; i < visible->len; i++) {
		GAppInfo *info = g_ptr_array_index(visible, i);
		const char *name = g_app_info_get_display_name(info);
		const char *exec = g_app_info_get_executable(info);
		const char *desc = g_app_info_get_description(info);
		const char *cats = G_IS_DESKTOP_APP_INFO(info)
			? g_desktop_app_info_get_categories(G_DESKTOP_APP_INFO(info)) : NULL;

		GtkWidget *tile = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		gtk_widget_set_size_request(tile, -1, 30);
		gtk_widget_set_hexpand(tile, TRUE);
		gtk_widget_set_halign(tile, GTK_ALIGN_FILL);
		gtk_widget_set_valign(tile, GTK_ALIGN_CENTER);
		gtk_widget_add_css_class(tile, "app-tile");

		GIcon *gicon = g_app_info_get_icon(info);
		GtkWidget *img = gicon
			? gtk_image_new_from_gicon(gicon)
			: gtk_image_new_from_icon_name("application-x-executable");
		gtk_image_set_pixel_size(GTK_IMAGE(img), 20);

		GtkWidget *lbl = gtk_label_new(name ? name : "App");
		gtk_label_set_lines(GTK_LABEL(lbl), 1);
		gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
		gtk_widget_set_halign(lbl, GTK_ALIGN_START);
		gtk_widget_set_hexpand(lbl, TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl), 12);
		gtk_widget_add_css_class(lbl, "app-tile-label");

		gtk_box_append(GTK_BOX(tile), img);
		gtk_box_append(GTK_BOX(tile), lbl);

		GtkWidget *flow_child = gtk_flow_box_child_new();
		gtk_flow_box_child_set_child(GTK_FLOW_BOX_CHILD(flow_child), tile);

		char *raw = g_strdup_printf("%s %s %s", name ? name : "", exec ? exec : "", desc ? desc : "");
		struct launcher_item *item = g_new0(struct launcher_item, 1);
		item->app = g_object_ref(info);
		item->search_haystack = g_utf8_strdown(raw, -1);
		item->cats_lower = cats ? g_utf8_strdown(cats, -1) : g_strdup("");
		g_free(raw);

		g_object_set_data_full(G_OBJECT(flow_child), "launcher-item", item, free_launcher_item);
		gtk_flow_box_append(GTK_FLOW_BOX(app->flow_box), flow_child);
	}
	g_ptr_array_free(visible, TRUE);
}

/* --- Network / Bluetooth / Audio Async --- */

static void set_wifi_status_msg(struct bar_app *app, const char *msg) {
	if (!app || !app->net_wifi_status_lbl) return;
	if (msg && msg[0]) {
		gtk_label_set_text(GTK_LABEL(app->net_wifi_status_lbl), msg);
		gtk_widget_set_visible(app->net_wifi_status_lbl, TRUE);
	} else {
		gtk_label_set_text(GTK_LABEL(app->net_wifi_status_lbl), "");
		gtk_widget_set_visible(app->net_wifi_status_lbl, FALSE);
	}
}

static void resize_island_for_wifi_pw(struct bar_app *app, bool expanded) {
	if (!app || app->island_page != ISLAND_NETWORK) return;
	if (app->island_phase == ANIM_HIDDEN || app->island_phase == ANIM_CLOSING) return;
	double target_h = expanded ? 430.0 : 335.0;
	if (fabs(app->isl_th - target_h) < 0.5) return;
	app->isl_th = target_h;
	app->isl_ch = target_h;
	tiny_morph_bin_invalidate_cache(app->island_card, false);
	if (app->isl_tick_id == 0 && app->island_win) {
		GdkFrameClock *fc = gtk_widget_get_frame_clock(app->island_win);
		app->isl_last_us = fc ? gdk_frame_clock_get_frame_time(fc) : 0;
		app->isl_tick_id = gtk_widget_add_tick_callback(
			app->island_win, on_island_tick, app, NULL);
	}
}

static void hide_wifi_pw_panel(struct bar_app *app) {
	if (!app) return;
	app->wifi_pending_ssid[0] = '\0';
	if (app->net_wifi_pw_entry) {
		gtk_editable_set_text(GTK_EDITABLE(app->net_wifi_pw_entry), "");
	}
	if (app->net_wifi_pw_btn) {
		gtk_widget_set_sensitive(app->net_wifi_pw_btn, TRUE);
	}
	if (app->net_wifi_pw_box && gtk_widget_get_visible(app->net_wifi_pw_box)) {
		gtk_widget_set_visible(app->net_wifi_pw_box, FALSE);
		resize_island_for_wifi_pw(app, false);
	}
}

static void show_wifi_pw_panel(struct bar_app *app, const char *ssid) {
	if (!app || !app->net_wifi_pw_box || !ssid || !ssid[0]) return;
	snprintf(app->wifi_pending_ssid, sizeof(app->wifi_pending_ssid), "%s", ssid);
	if (app->net_wifi_pw_title) {
		char title[192];
		snprintf(title, sizeof(title), "%s %s", TR("连接至", "Join"), ssid);
		gtk_label_set_text(GTK_LABEL(app->net_wifi_pw_title), title);
	}
	if (app->net_wifi_pw_entry) {
		gtk_editable_set_text(GTK_EDITABLE(app->net_wifi_pw_entry), "");
	}
	if (app->net_wifi_pw_btn) {
		gtk_widget_set_sensitive(app->net_wifi_pw_btn, TRUE);
	}
	gtk_widget_set_visible(app->net_wifi_pw_box, TRUE);
	resize_island_for_wifi_pw(app, true);
	if (app->island_win) gtk_window_present(GTK_WINDOW(app->island_win));
	if (app->net_wifi_pw_entry) gtk_widget_grab_focus(app->net_wifi_pw_entry);
}

static gboolean wifi_delayed_refresh_cb(gpointer user_data) {
	struct bar_app *app = user_data;
	if (!app) return G_SOURCE_REMOVE;
	if (app->detail_busy) return G_SOURCE_CONTINUE;
	refresh_network_bt_page(app, false);
	poll_async_status(app);
	return G_SOURCE_REMOVE;
}

struct wifi_action_ctx {
	struct bar_app *app;
	char ssid[128];
	bool is_disconnect;
	bool used_password;
	bool secured;
};

static void on_wifi_action_done(GObject *src, GAsyncResult *res, gpointer user_data) {
	struct wifi_action_ctx *ctx = user_data;
	struct bar_app *app = ctx->app;
	app->wifi_conn_busy = false;
	if (app->net_wifi_pw_btn) gtk_widget_set_sensitive(app->net_wifi_pw_btn, TRUE);

	char *stdout_buf = NULL;
	char *stderr_buf = NULL;
	g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &stdout_buf, &stderr_buf, NULL);
	int status = g_subprocess_get_exit_status(G_SUBPROCESS(src));
	const char *out = stdout_buf ? stdout_buf : "";
	const char *err = stderr_buf ? stderr_buf : "";

	bool need_pw = (strstr(out, "__NEED_PASSWORD__") != NULL) ||
		(status != 0 && !ctx->is_disconnect && !ctx->used_password && (
			ctx->secured ||
			strstr(out, "Secrets were required") != NULL ||
			strstr(err, "Secrets were required") != NULL ||
			strstr(out, "No secrets") != NULL ||
			strstr(err, "No secrets") != NULL ||
			strstr(out, "802-11-wireless-security") != NULL ||
			strstr(err, "802-11-wireless-security") != NULL ||
			strstr(out, "password") != NULL ||
			strstr(err, "password") != NULL));

	if (need_pw) {
		set_wifi_status_msg(app, TR("请输入密码以连接", "Enter password to connect"));
		show_wifi_pw_panel(app, ctx->ssid);
	} else if (status == 0) {
		hide_wifi_pw_panel(app);
		char msg[192];
		snprintf(msg, sizeof(msg), "%s %s",
			ctx->is_disconnect ? TR("已断开", "Disconnected") : TR("已连接", "Connected to"),
			ctx->ssid);
		set_wifi_status_msg(app, msg);
		if (app->detail_busy) {
			g_timeout_add(200, wifi_delayed_refresh_cb, app);
		} else {
			refresh_network_bt_page(app, false);
			poll_async_status(app);
		}
	} else {
		bool bad_pw = (strstr(out, "Secrets") != NULL || strstr(err, "Secrets") != NULL ||
			strstr(out, "802-11-wireless-security") != NULL ||
			strstr(err, "802-11-wireless-security") != NULL);
		if (bad_pw && ctx->used_password) {
			set_wifi_status_msg(app, TR("密码错误或认证失败，请重试", "Wrong password, please retry"));
		} else {
			const char *raw = (err[0]) ? err : out;
			char clean[160] = {0};
			snprintf(clean, sizeof(clean), "%s", raw);
			char *nl = strchr(clean, '\n');
			if (nl) *nl = '\0';
			g_strstrip(clean);
			char msg[220];
			if (clean[0]) {
				snprintf(msg, sizeof(msg), "%s: %.120s", TR("连接失败", "Failed"), clean);
			} else {
				snprintf(msg, sizeof(msg), "%s", TR("连接失败，请检查信号或密码", "Connection failed"));
			}
			set_wifi_status_msg(app, msg);
		}
		if (ctx->used_password && app->net_wifi_pw_entry) {
			gtk_editable_select_region(GTK_EDITABLE(app->net_wifi_pw_entry), 0, -1);
			gtk_widget_grab_focus(app->net_wifi_pw_entry);
		}
	}

	g_free(stdout_buf);
	g_free(stderr_buf);
	g_free(ctx);
}

static void start_wifi_action(struct bar_app *app, const char *ssid,
		bool secured, bool in_use, const char *password) {
	if (!app || !ssid || !ssid[0] || app->wifi_conn_busy) return;

	const char *script = NULL;
	const char *arg2 = "";
	if (in_use) {
		script =
			"LC_ALL=C nmcli con down id \"$1\" 2>&1 || "
			"{ dev=$(LC_ALL=C nmcli -t -f DEVICE,TYPE dev 2>/dev/null | awk -F: '$2==\"wifi\"{print $1; exit}'); "
			"  [ -n \"$dev\" ] && LC_ALL=C nmcli dev disconnect \"$dev\" 2>&1; }";
	} else if (password && password[0]) {
		script =
			"LC_ALL=C nmcli con delete id \"$1\" >/dev/null 2>&1 || true; "
			"LC_ALL=C nmcli --wait 20 dev wifi connect \"$1\" password \"$2\" 2>&1";
		arg2 = password;
	} else {
		script =
			"if LC_ALL=C nmcli -t -f NAME,TYPE con show 2>/dev/null | grep -Fqx \"$1:802-11-wireless\"; then "
			"  LC_ALL=C nmcli --wait 12 con up id \"$1\" 2>&1; "
			"else "
			"  if [ \"$2\" = \"1\" ]; then echo '__NEED_PASSWORD__'; exit 2; fi; "
			"  LC_ALL=C nmcli --wait 15 dev wifi connect \"$1\" 2>&1; "
			"fi";
		arg2 = secured ? "1" : "0";
	}

	const char *const argv[] = {"/bin/sh", "-c", script, "_", ssid, arg2, NULL};
	GSubprocess *proc = g_subprocess_newv(argv,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, NULL);
	if (!proc) {
		set_wifi_status_msg(app, TR("无法调用 nmcli", "Failed to launch nmcli"));
		return;
	}

	app->wifi_conn_busy = true;
	if (app->net_wifi_pw_btn) gtk_widget_set_sensitive(app->net_wifi_pw_btn, FALSE);
	char msg[192];
	snprintf(msg, sizeof(msg), "%s %s…",
		in_use ? TR("正在断开", "Disconnecting") : TR("正在连接", "Connecting to"), ssid);
	set_wifi_status_msg(app, msg);

	struct wifi_action_ctx *ctx = g_new0(struct wifi_action_ctx, 1);
	ctx->app = app;
	snprintf(ctx->ssid, sizeof(ctx->ssid), "%s", ssid);
	ctx->is_disconnect = in_use;
	ctx->used_password = (password && password[0]);
	ctx->secured = secured;

	g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_wifi_action_done, ctx);
	g_object_unref(proc);
}

static void on_wifi_pw_submit(GtkWidget *w, gpointer user_data) {
	(void)w;
	struct bar_app *app = user_data;
	if (!app || !app->wifi_pending_ssid[0] || !app->net_wifi_pw_entry) return;
	const char *pw = gtk_editable_get_text(GTK_EDITABLE(app->net_wifi_pw_entry));
	if (!pw || !pw[0]) {
		set_wifi_status_msg(app, TR("密码不能为空", "Password cannot be empty"));
		gtk_widget_grab_focus(app->net_wifi_pw_entry);
		return;
	}
	start_wifi_action(app, app->wifi_pending_ssid, true, false, pw);
}

static void on_wifi_pw_cancel(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	hide_wifi_pw_panel(app);
	set_wifi_status_msg(app, "");
}

static void on_wifi_ssid_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *ssid = g_object_get_data(G_OBJECT(btn), "ssid");
	if (!ssid || !ssid[0]) return;
	bool in_use = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "wifi-in-use")) != 0;
	bool secured = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "wifi-sec")) != 0;
	start_wifi_action(app, ssid, secured, in_use, NULL);
}

static void set_bt_status_msg(struct bar_app *app, const char *msg) {
	if (!app || !app->bt_status_lbl) return;
	if (msg && msg[0]) {
		gtk_label_set_text(GTK_LABEL(app->bt_status_lbl), msg);
		gtk_widget_set_visible(app->bt_status_lbl, TRUE);
	} else {
		gtk_label_set_text(GTK_LABEL(app->bt_status_lbl), "");
		gtk_widget_set_visible(app->bt_status_lbl, FALSE);
	}
}

struct bt_action_ctx {
	struct bar_app *app;
	char label[128];
	int kind; /* 0=connect, 1=disconnect, 2=pair+connect, 3=power, 4=scan */
	bool power_on;
};

static void on_bt_action_done(GObject *src, GAsyncResult *res, gpointer user_data) {
	struct bt_action_ctx *ctx = user_data;
	struct bar_app *app = ctx->app;
	app->bt_action_busy = false;

	char *stdout_buf = NULL;
	char *stderr_buf = NULL;
	g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &stdout_buf, &stderr_buf, NULL);
	int status = g_subprocess_get_exit_status(G_SUBPROCESS(src));
	const char *out = stdout_buf ? stdout_buf : "";
	const char *err = stderr_buf ? stderr_buf : "";

	if (ctx->kind == 4) {
		set_bt_status_msg(app, TR("扫描完成", "Scan complete"));
	} else if (ctx->kind == 3) {
		if (status == 0) {
			set_bt_status_msg(app, ctx->power_on ? TR("蓝牙已开启", "Bluetooth enabled") : TR("蓝牙已关闭", "Bluetooth disabled"));
		} else {
			set_bt_status_msg(app, TR("切换蓝牙电源失败", "Failed to toggle Bluetooth"));
		}
	} else if (status == 0 && strstr(out, "Failed to") == NULL && strstr(err, "Failed to") == NULL) {
		char msg[192];
		snprintf(msg, sizeof(msg), "%s %.120s",
			ctx->kind == 1 ? TR("已断开", "Disconnected") : TR("已连接", "Connected to"),
			ctx->label);
		set_bt_status_msg(app, msg);
	} else {
		const char *raw = (err[0]) ? err : out;
		char clean[160] = {0};
		snprintf(clean, sizeof(clean), "%s", raw);
		char *nl = strchr(clean, '\n');
		if (nl) *nl = '\0';
		g_strstrip(clean);
		char msg[220];
		if (clean[0]) {
			snprintf(msg, sizeof(msg), "%s: %.120s", TR("操作失败", "Failed"), clean);
		} else {
			snprintf(msg, sizeof(msg), "%s", TR("蓝牙连接失败，请确认设备处于可连接状态", "Bluetooth connection failed"));
		}
		set_bt_status_msg(app, msg);
	}

	if (app->detail_busy) {
		g_timeout_add(200, wifi_delayed_refresh_cb, app);
	} else {
		refresh_network_bt_page(app, false);
	}

	g_free(stdout_buf);
	g_free(stderr_buf);
	g_free(ctx);
}

static void start_bt_script(struct bar_app *app, const char *script, const char *arg1,
		const char *label, const char *busy_msg, int kind, bool power_on) {
	if (!app || app->bt_action_busy) return;
	const char *const argv[] = {"/bin/sh", "-c", script, "_", arg1 ? arg1 : "", NULL};
	GSubprocess *proc = g_subprocess_newv(argv,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE, NULL);
	if (!proc) {
		set_bt_status_msg(app, TR("无法调用 bluetoothctl", "Failed to launch bluetoothctl"));
		return;
	}
	app->bt_action_busy = true;
	set_bt_status_msg(app, busy_msg);

	struct bt_action_ctx *ctx = g_new0(struct bt_action_ctx, 1);
	ctx->app = app;
	snprintf(ctx->label, sizeof(ctx->label), "%s", label ? label : "");
	ctx->kind = kind;
	ctx->power_on = power_on;

	g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_bt_action_done, ctx);
	g_object_unref(proc);
}

static void on_bt_dev_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *mac = g_object_get_data(G_OBJECT(btn), "bt-mac");
	const char *name = g_object_get_data(G_OBJECT(btn), "bt-name");
	bool is_conn = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "bt-conn")) != 0;
	bool is_paired = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "bt-paired")) != 0;
	if (!mac || !mac[0]) return;
	const char *disp = (name && name[0]) ? name : mac;

	char busy[192];
	if (is_conn) {
		snprintf(busy, sizeof(busy), "%s %.120s…", TR("正在断开", "Disconnecting"), disp);
		start_bt_script(app, "LC_ALL=C bluetoothctl disconnect \"$1\" 2>&1", mac, disp, busy, 1, false);
	} else if (is_paired) {
		snprintf(busy, sizeof(busy), "%s %.120s…", TR("正在连接", "Connecting to"), disp);
		start_bt_script(app, "LC_ALL=C bluetoothctl connect \"$1\" 2>&1", mac, disp, busy, 0, false);
	} else {
		snprintf(busy, sizeof(busy), "%s %.120s…", TR("正在配对并连接", "Pairing"), disp);
		start_bt_script(app,
			"LC_ALL=C bluetoothctl pair \"$1\" 2>&1 && "
			"LC_ALL=C bluetoothctl trust \"$1\" 2>&1 && "
			"LC_ALL=C bluetoothctl connect \"$1\" 2>&1",
			mac, disp, busy, 2, false);
	}
}

static void on_bt_scan_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	start_bt_script(app,
		"LC_ALL=C bluetoothctl --timeout 6 scan on >/dev/null 2>&1 || true",
		"", "", TR("正在扫描附近蓝牙设备 (6s)…", "Scanning Bluetooth devices (6s)…"), 4, false);
}

static void on_wifi_switch_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
	(void)pspec;
	struct bar_app *app = user_data;
	if (app->net_sw_updating) return;
	bool active = gtk_switch_get_active(GTK_SWITCH(obj));
	const char *const argv[] = {"nmcli", "radio", "wifi", active ? "on" : "off", NULL};
	run_fire_and_forget(argv);
	refresh_network_bt_page(app, active);
}

static void on_bt_switch_toggled(GObject *obj, GParamSpec *pspec, gpointer user_data) {
	(void)pspec;
	struct bar_app *app = user_data;
	if (app->bt_sw_updating) return;
	bool active = gtk_switch_get_active(GTK_SWITCH(obj));
	app->bt_connected = active;
	if (app->bt_btn) {
		gtk_widget_remove_css_class(app->bt_btn, "sb-pill-dim");
	}
	if (active) {
		start_bt_script(app,
			"rfkill unblock bluetooth >/dev/null 2>&1 || true; LC_ALL=C bluetoothctl power on 2>&1",
			"", "", TR("正在开启蓝牙…", "Enabling Bluetooth…"), 3, true);
	} else {
		start_bt_script(app,
			"LC_ALL=C bluetoothctl power off 2>&1",
			"", "", TR("正在关闭蓝牙…", "Disabling Bluetooth…"), 3, false);
	}
}

static void clear_box_children(GtkWidget *box) {
	if (!box) return;
	GtkWidget *c;
	while ((c = gtk_widget_get_first_child(box)) != NULL) {
		gtk_box_remove(GTK_BOX(box), c);
	}
}

static void on_net_bt_detail_done(GObject *src, GAsyncResult *res, gpointer user_data) {
	struct bar_app *app = user_data;
	app->detail_busy = false;
	char *out = NULL;
	if (!g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL) || !out) {
		g_free(out);
		return;
	}

	char **sections = g_strsplit(out, "---SEC---\n", 5);
	if (sections[0]) {
		char **lines = g_strsplit(sections[0], "\n", 4);
		const char *iface_ip = (lines[0] && lines[0][0]) ? lines[0] : "--|--";
		char **parts = g_strsplit(iface_ip, "|", 2);
		if (app->net_status_lbl && parts[0]) {
			gtk_label_set_text(GTK_LABEL(app->net_status_lbl), parts[0]);
		}
		if (app->net_detail_lbl) {
			gtk_label_set_text(GTK_LABEL(app->net_detail_lbl),
				(parts[0] && parts[1] && parts[1][0]) ? parts[1] : "--");
		}
		g_strfreev(parts);

		if (lines[0] && lines[1]) {
			bool wifi_on = (strstr(lines[1], "enabled") != NULL);
			if (app->net_wifi_sw) {
				app->net_sw_updating = true;
				gtk_switch_set_active(GTK_SWITCH(app->net_wifi_sw), wifi_on);
				app->net_sw_updating = false;
			}
			if (app->net_wifi_detail_lbl) {
				gtk_label_set_text(GTK_LABEL(app->net_wifi_detail_lbl),
					wifi_on ? TR("已开启", "Enabled") : TR("已关闭", "Disabled"));
			}
		}
		g_strfreev(lines);
	}

	if (sections[0] && sections[1] && app->net_wifi_list) {
		clear_box_children(app->net_wifi_list);
		char **lines = g_strsplit(sections[1], "\n", 36);
		char seen_ssids[12][128];
		int added = 0;
		for (int i = 0; lines[i] != NULL && added < 12; i++) {
			if (!lines[i][0]) continue;
			/* Parse nmcli -t fields (IN-USE:SSID:SIGNAL:SECURITY) respecting \: escapes */
			char f[4][128];
			memset(f, 0, sizeof(f));
			int fi = 0, pos = 0;
			for (const char *p = lines[i]; *p && fi < 4; p++) {
				if (*p == '\\' && p[1] != '\0') {
					p++;
					if (pos < 127) f[fi][pos++] = *p;
				} else if (*p == ':' && fi < 3) {
					f[fi][pos] = '\0';
					fi++;
					pos = 0;
				} else {
					if (pos < 127) f[fi][pos++] = *p;
				}
			}
			f[fi < 4 ? fi : 3][pos < 128 ? pos : 127] = '\0';
			const char *ssid = f[1];
			if (!ssid[0]) continue;
			bool dup = false;
			for (int k = 0; k < added; k++) {
				if (strcmp(seen_ssids[k], ssid) == 0) { dup = true; break; }
			}
			if (dup) continue;
			snprintf(seen_ssids[added], sizeof(seen_ssids[added]), "%s", ssid);

			bool in_use = (strcmp(f[0], "*") == 0);
			const char *sig = f[2][0] ? f[2] : "--";
			bool secured = (f[3][0] != '\0' && strcmp(f[3], "--") != 0);

			GtkWidget *row = gtk_button_new();
			gtk_widget_add_css_class(row, "di-row-btn");
			if (in_use) gtk_widget_add_css_class(row, "di-row-active");
			gtk_widget_set_cursor_from_name(row, "pointer");

			GtkWidget *rbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
			char left_txt[160];
			snprintf(left_txt, sizeof(left_txt), "%s%s", in_use ? "● " : "", ssid);
			GtkWidget *name_lbl = gtk_label_new(left_txt);
			gtk_widget_set_hexpand(name_lbl, TRUE);
			gtk_widget_set_halign(name_lbl, GTK_ALIGN_START);
			gtk_label_set_ellipsize(GTK_LABEL(name_lbl), PANGO_ELLIPSIZE_END);

			char right_txt[160];
			snprintf(right_txt, sizeof(right_txt), "%s%.16s%%", secured ? "🔒 " : "", sig);
			GtkWidget *sig_lbl = gtk_label_new(right_txt);
			gtk_widget_set_halign(sig_lbl, GTK_ALIGN_END);

			gtk_box_append(GTK_BOX(rbox), name_lbl);
			gtk_box_append(GTK_BOX(rbox), sig_lbl);
			gtk_button_set_child(GTK_BUTTON(row), rbox);

			g_object_set_data_full(G_OBJECT(row), "ssid", g_strdup(ssid), g_free);
			g_object_set_data(G_OBJECT(row), "wifi-in-use", GINT_TO_POINTER(in_use ? 1 : 0));
			g_object_set_data(G_OBJECT(row), "wifi-sec", GINT_TO_POINTER(secured ? 1 : 0));
			g_signal_connect(row, "clicked", G_CALLBACK(on_wifi_ssid_clicked), app);
			gtk_box_append(GTK_BOX(app->net_wifi_list), row);
			added++;
		}
		if (added == 0) {
			GtkWidget *empty = gtk_label_new("—");
			gtk_widget_add_css_class(empty, "di-subtitle");
			gtk_box_append(GTK_BOX(app->net_wifi_list), empty);
		}
		g_strfreev(lines);
	}

	if (sections[0] && sections[1] && sections[2]) {
		char **lines = g_strsplit(sections[2], "\n", 32);
		bool powered = (lines[0] && strstr(lines[0], "yes") != NULL);
		if (app->bt_sw) {
			app->bt_sw_updating = true;
			gtk_switch_set_active(GTK_SWITCH(app->bt_sw), powered);
			app->bt_sw_updating = false;
		}
		if (app->bt_detail_lbl) {
			gtk_label_set_text(GTK_LABEL(app->bt_detail_lbl),
				powered ? TR("已开启", "Enabled") : TR("已关闭", "Disabled"));
		}
		app->bt_connected = powered;
		if (app->bt_btn) {
			gtk_widget_remove_css_class(app->bt_btn, "sb-pill-dim");
		}
		if (app->bt_list) {
			clear_box_children(app->bt_list);
			struct bt_row_item {
				char mac[48];
				char name[128];
				bool conn;
				bool paired;
			} items[24];
			int count = 0;
			for (int i = 1; lines[i] != NULL && count < 24; i++) {
				if (!lines[i][0]) continue;
				char **cols = g_strsplit(lines[i], "|", 4);
				if (cols[0] && cols[0][0] && cols[1] && cols[2]) {
					bool dup = false;
					for (int k = 0; k < count; k++) {
						if (strcmp(items[k].mac, cols[0]) == 0) { dup = true; break; }
					}
					if (!dup) {
						snprintf(items[count].mac, sizeof(items[count].mac), "%s", cols[0]);
						snprintf(items[count].name, sizeof(items[count].name), "%s",
							cols[1][0] ? cols[1] : cols[0]);
						items[count].conn = (strcmp(cols[2], "1") == 0);
						items[count].paired = (cols[3] && strcmp(cols[3], "1") == 0);
						count++;
					}
				}
				g_strfreev(cols);
			}
			/* Render order: connected -> paired -> discovered unpaired */
			int added = 0;
			for (int pass = 0; pass < 3; pass++) {
				for (int i = 0; i < count; i++) {
					int grp = items[i].conn ? 0 : (items[i].paired ? 1 : 2);
					if (grp != pass) continue;
					GtkWidget *row = gtk_button_new();
					gtk_widget_add_css_class(row, "di-row-btn");
					if (items[i].conn) gtk_widget_add_css_class(row, "di-row-active");
					gtk_widget_set_cursor_from_name(row, "pointer");

					GtkWidget *rbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
					char left_txt[160];
					snprintf(left_txt, sizeof(left_txt), "%s %s",
						items[i].conn ? "●" : (items[i].paired ? "○" : "+"),
						items[i].name);
					GtkWidget *name_lbl = gtk_label_new(left_txt);
					gtk_widget_set_hexpand(name_lbl, TRUE);
					gtk_widget_set_halign(name_lbl, GTK_ALIGN_START);
					gtk_label_set_ellipsize(GTK_LABEL(name_lbl), PANGO_ELLIPSIZE_END);

					const char *tag = items[i].conn
						? TR("已连接", "Connected")
						: (items[i].paired ? TR("已配对", "Paired") : TR("配对", "Pair"));
					GtkWidget *tag_lbl = gtk_label_new(tag);
					gtk_widget_set_halign(tag_lbl, GTK_ALIGN_END);

					gtk_box_append(GTK_BOX(rbox), name_lbl);
					gtk_box_append(GTK_BOX(rbox), tag_lbl);
					gtk_button_set_child(GTK_BUTTON(row), rbox);

					g_object_set_data_full(G_OBJECT(row), "bt-mac", g_strdup(items[i].mac), g_free);
					g_object_set_data_full(G_OBJECT(row), "bt-name", g_strdup(items[i].name), g_free);
					g_object_set_data(G_OBJECT(row), "bt-conn", GINT_TO_POINTER(items[i].conn ? 1 : 0));
					g_object_set_data(G_OBJECT(row), "bt-paired", GINT_TO_POINTER(items[i].paired ? 1 : 0));
					g_signal_connect(row, "clicked", G_CALLBACK(on_bt_dev_clicked), app);
					gtk_box_append(GTK_BOX(app->bt_list), row);
					added++;
				}
			}
			if (added == 0) {
				GtkWidget *empty = gtk_label_new(
					powered ? TR("暂无设备，点击右上角刷新扫描", "No devices, tap refresh to scan") : "—");
				gtk_widget_add_css_class(empty, "di-subtitle");
				gtk_box_append(GTK_BOX(app->bt_list), empty);
			}
		}
		g_strfreev(lines);
	}

	g_strfreev(sections);
	g_free(out);
}

static void refresh_network_bt_page(struct bar_app *app, bool rescan_wifi) {
	if (app->detail_busy) return;
	const char *cmd = rescan_wifi
		? "dev=$(nmcli -t -f DEVICE,TYPE,STATE dev 2>/dev/null | awk -F: '$2==\"ethernet\"&&$3==\"connected\"{print $1; exit}'); "
		  "ip=$([ -n \"$dev\" ] && ip -4 -o addr show dev \"$dev\" 2>/dev/null | awk '{print $4; exit}' || true); "
		  "printf '%s|%s\\n' \"${dev:-" "}\" \"${ip:---}\"; "
		  "nmcli radio wifi 2>/dev/null || echo disabled; "
		  "echo '---SEC---'; "
		  "nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list --rescan yes 2>/dev/null | head -n 30; "
		  "echo '---SEC---'; "
		  "LC_ALL=C bluetoothctl show 2>/dev/null | awk '/Powered:/{print $2; f=1; exit} END{if(!f) print \"no\"}'; "
		  "LC_ALL=C bluetoothctl devices 2>/dev/null | while read -r _ mac name; do "
		  "  [ -n \"$mac\" ] || continue; "
		  "  info=$(LC_ALL=C bluetoothctl info \"$mac\" 2>/dev/null); "
		  "  c=$(printf '%s\\n' \"$info\" | grep -q 'Connected: yes' && echo 1 || echo 0); "
		  "  p=$(printf '%s\\n' \"$info\" | grep -q 'Paired: yes' && echo 1 || echo 0); "
		  "  printf '%s|%s|%s|%s\\n' \"$mac\" \"${name:-$mac}\" \"$c\" \"$p\"; "
		  "done"
		: "dev=$(nmcli -t -f DEVICE,TYPE,STATE dev 2>/dev/null | awk -F: '$2==\"ethernet\"&&$3==\"connected\"{print $1; exit}'); "
		  "ip=$([ -n \"$dev\" ] && ip -4 -o addr show dev \"$dev\" 2>/dev/null | awk '{print $4; exit}' || true); "
		  "printf '%s|%s\\n' \"${dev:-" "}\" \"${ip:---}\"; "
		  "nmcli radio wifi 2>/dev/null || echo disabled; "
		  "echo '---SEC---'; "
		  "nmcli -t -f IN-USE,SSID,SIGNAL,SECURITY dev wifi list --rescan no 2>/dev/null | head -n 30; "
		  "echo '---SEC---'; "
		  "LC_ALL=C bluetoothctl show 2>/dev/null | awk '/Powered:/{print $2; f=1; exit} END{if(!f) print \"no\"}'; "
		  "LC_ALL=C bluetoothctl devices 2>/dev/null | while read -r _ mac name; do "
		  "  [ -n \"$mac\" ] || continue; "
		  "  info=$(LC_ALL=C bluetoothctl info \"$mac\" 2>/dev/null); "
		  "  c=$(printf '%s\\n' \"$info\" | grep -q 'Connected: yes' && echo 1 || echo 0); "
		  "  p=$(printf '%s\\n' \"$info\" | grep -q 'Paired: yes' && echo 1 || echo 0); "
		  "  printf '%s|%s|%s|%s\\n' \"$mac\" \"${name:-$mac}\" \"$c\" \"$p\"; "
		  "done";
	const char *const argv[] = {"/bin/sh", "-c", cmd, NULL};
	GSubprocess *proc = g_subprocess_newv(argv,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (!proc) return;
	app->detail_busy = true;
	g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_net_bt_detail_done, app);
	g_object_unref(proc);
}

static void on_audio_sink_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *id = g_object_get_data(G_OBJECT(btn), "sink-id");
	if (!id || !id[0]) return;
	const char *const argv[] = {"wpctl", "set-default", id, NULL};
	run_fire_and_forget(argv);
	refresh_audio_page(app);
}

static const char *sink_svg_for_name(const char *name) {
	if (!name) return SVG_VOL;
	char *lo = g_ascii_strdown(name, -1);
	const char *svg = SVG_VOL;
	if (strstr(lo, "hdmi") || strstr(lo, "display") || strstr(lo, "dp") ||
			strstr(lo, "monitor") || strstr(lo, "aoc")) {
		svg = SVG_DISPLAY;
	} else if (strstr(lo, "blue") || strstr(lo, "head") || strstr(lo, "airpod") ||
			strstr(lo, "ear") || strstr(lo, "tws") || strstr(lo, "bud") ||
			strstr(lo, "sony") || strstr(lo, "bt")) {
		svg = SVG_HEADPHONES;
	}
	g_free(lo);
	return svg;
}

static void on_audio_detail_done(GObject *src, GAsyncResult *res, gpointer user_data) {
	struct bar_app *app = user_data;
	char *out = NULL;
	if (!g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL, NULL) || !out) {
		g_free(out);
		return;
	}
	if (app->audio_sinks_box) {
		clear_box_children(app->audio_sinks_box);
		char **lines = g_strsplit(out, "\n", 16);
		int added = 0;
		for (int i = 0; lines[i] != NULL; i++) {
			if (!lines[i][0]) continue;
			char **cols = g_strsplit(lines[i], "|", 3);
			if (cols[0] && cols[1] && cols[2]) {
				bool active = (strcmp(cols[0], "1") == 0);
				GtkWidget *btn = gtk_button_new();
				gtk_widget_add_css_class(btn, "di-chip");
				gtk_widget_add_css_class(btn, "di-theme-btn");
				if (active) gtk_widget_add_css_class(btn, "di-chip-active");
				gtk_widget_set_hexpand(btn, TRUE);
				gtk_widget_set_focus_on_click(btn, FALSE);
				GtkWidget *ico = make_vector_icon_ex(app, NULL,
					sink_svg_for_name(cols[2]), 16,
					active ? ICON_ON_PRIMARY : ICON_ON_SURFACE, false);
				gtk_button_set_child(GTK_BUTTON(btn), ico);
				g_object_set_data_full(G_OBJECT(btn), "sink-id", g_strdup(cols[1]), g_free);
				g_signal_connect(btn, "clicked", G_CALLBACK(on_audio_sink_clicked), app);
				gtk_box_append(GTK_BOX(app->audio_sinks_box), btn);
				added++;
			}
			g_strfreev(cols);
		}
		if (added == 0) {
			GtkWidget *empty = gtk_label_new("—");
			gtk_widget_set_hexpand(empty, TRUE);
			gtk_widget_add_css_class(empty, "di-subtitle");
			gtk_box_append(GTK_BOX(app->audio_sinks_box), empty);
		}
		g_strfreev(lines);
	}
	g_free(out);
}

static void update_audio_mute_icon(struct bar_app *app) {
	if (app->audio_mute_img) gtk_widget_queue_draw(app->audio_mute_img);
}

static void refresh_audio_page(struct bar_app *app) {
	update_audio_mute_icon(app);
	if (app->audio_scale) {
		app->audio_scale_updating = true;
		gtk_range_set_value(GTK_RANGE(app->audio_scale), (double)app->cur_vol_pct);
		app->audio_scale_updating = false;
	}
	if (app->audio_pct_lbl) {
		char buf[24];
		snprintf(buf, sizeof(buf), "%d%%", app->cur_vol_pct);
		gtk_label_set_text(GTK_LABEL(app->audio_pct_lbl), buf);
	}
	const char *cmd =
		"wpctl status 2>/dev/null | awk '"
		"/├─ Sinks:/{in_s=1; next} "
		"/├─ /{if(in_s) exit} "
		"in_s && /[0-9]+\\./ {"
		"  act = (index($0, \"*\") > 0) ? 1 : 0;"
		"  line = $0; sub(/^[^0-9]*/, \"\", line);"
		"  split(line, a, \"\\\\.\"); id = a[1];"
		"  name = substr(line, length(id) + 2);"
		"  sub(/\\[vol:.*/, \"\", name); gsub(/^[ \\t]+|[ \\t]+$/, \"\", name);"
		"  if (id != \"\" && name != \"\") printf \"%d|%s|%s\\n\", act, id, name;"
		"}'";
	const char *const argv[] = {"/bin/sh", "-c", cmd, NULL};
	GSubprocess *proc = g_subprocess_newv(argv,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (!proc) return;
	g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_audio_detail_done, app);
	g_object_unref(proc);
}

static void on_audio_scale_changed(GtkRange *range, gpointer user_data) {
	struct bar_app *app = user_data;
	if (app->audio_scale_updating) return;
	int val = (int)lround(gtk_range_get_value(range));
	app->cur_vol_pct = val;
	char pct_s[16];
	snprintf(pct_s, sizeof(pct_s), "%d%%", val);
	const char *const argv[] = {
		"wpctl", "set-volume", "-l", "1.5", "@DEFAULT_AUDIO_SINK@", pct_s, NULL};
	run_fire_and_forget(argv);
	if (app->audio_pct_lbl) gtk_label_set_text(GTK_LABEL(app->audio_pct_lbl), pct_s);
	if (app->vol_lbl) gtk_label_set_text(GTK_LABEL(app->vol_lbl), pct_s);
}

static void on_audio_mute_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	const char *const argv[] = {"wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle", NULL};
	run_fire_and_forget(argv);
	app->cur_vol_muted = !app->cur_vol_muted;
	update_audio_mute_icon(app);
}

static void on_audio_mic_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn; (void)user_data;
	const char *const argv[] = {"wpctl", "set-mute", "@DEFAULT_AUDIO_SOURCE@", "toggle", NULL};
	run_fire_and_forget(argv);
}

static void on_media_prev_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn; (void)user_data;
	const char *const argv[] = {"playerctl", "previous", NULL};
	run_fire_and_forget(argv);
}

static void on_media_playpause_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn; (void)user_data;
	const char *const argv[] = {"playerctl", "play-pause", NULL};
	run_fire_and_forget(argv);
}

static void on_media_next_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn; (void)user_data;
	const char *const argv[] = {"playerctl", "next", NULL};
	run_fire_and_forget(argv);
}

static void parse_cava_eq_line(struct bar_app *app, const char *line) {
	double band_vals[EQ_BANDS];
	for (int b = 0; b < EQ_BANDS; b++) band_vals[b] = 0.14;

	const char *p = line;
	int idx = 0;
	while (*p && idx < EQ_BANDS) {
		char *end = NULL;
		long val = strtol(p, &end, 10);
		if (end == p) break;
		double norm = clamp_d((double)val / 1000.0, 0.0, 1.0);
		/* Slight treble lift so edge highs remain vivid next to center bass */
		double tilted = clamp_d(norm * (1.0 + 0.025 * (double)idx), 0.0, 1.0);
		band_vals[idx++] = clamp_d(0.14 + 0.84 * pow(tilted, 0.88), 0.14, 0.98);
		if (*end == ';') p = end + 1;
		else break;
	}
	if (idx == 0) return;

	for (int i = 0; i < EQ_BARS; i++) {
		int band = abs(i - (EQ_BANDS - 1));
		app->eq_target[i] = band_vals[band];
	}
	app->eq_has_audio = true;
}

static gboolean on_eq_cava_readable(gint fd, GIOCondition cond, gpointer user_data) {
	struct bar_app *app = user_data;
	if ((cond & (G_IO_ERR | G_IO_HUP | G_IO_NVAL)) && !(cond & G_IO_IN)) {
		stop_media_eq_capture(app);
		return G_SOURCE_REMOVE;
	}

	char buf[512];
	for (;;) {
		ssize_t nr = read(fd, buf, sizeof(buf));
		if (nr > 0) {
			for (ssize_t i = 0; i < nr; i++) {
				char ch = buf[i];
				if (ch == '\n') {
					app->eq_line_buf[app->eq_line_len] = '\0';
					if (app->eq_line_len > 0) {
						parse_cava_eq_line(app, app->eq_line_buf);
					}
					app->eq_line_len = 0;
				} else if (ch != '\r' && app->eq_line_len < (int)sizeof(app->eq_line_buf) - 1) {
					app->eq_line_buf[app->eq_line_len++] = ch;
				}
			}
		} else if (nr == 0) {
			stop_media_eq_capture(app);
			return G_SOURCE_REMOVE;
		} else {
			if (errno == EINTR) continue;
			if (errno == EAGAIN || errno == EWOULDBLOCK) break;
			stop_media_eq_capture(app);
			return G_SOURCE_REMOVE;
		}
	}
	return G_SOURCE_CONTINUE;
}

static void stop_media_eq_capture(struct bar_app *app) {
	if (app->eq_fd_src) {
		g_source_remove(app->eq_fd_src);
		app->eq_fd_src = 0;
	}
	app->eq_fd = -1;
	if (app->eq_proc) {
		g_subprocess_force_exit(app->eq_proc);
		g_clear_object(&app->eq_proc);
	}
	app->eq_line_len = 0;
	app->eq_has_audio = false;
	for (int i = 0; i < EQ_BARS; i++) app->eq_target[i] = 0.14;
}

static void start_media_eq_capture(struct bar_app *app) {
	if (app->eq_proc) return;
	const char *rt = g_get_user_runtime_dir();
	char cfg_path[256];
	snprintf(cfg_path, sizeof(cfg_path), "%s/tiny_bar_cava.conf",
		(rt && rt[0]) ? rt : "/tmp");
	static const char cfg_txt[] =
		"[general]\n"
		"framerate = 60\n"
		"bars = 15\n"
		"lower_cutoff_freq = 50\n"
		"higher_cutoff_freq = 10000\n"
		"sleep_timer = 0\n"
		"\n"
		"[input]\n"
		"method = pipewire\n"
		"source = auto\n"
		"\n"
		"[output]\n"
		"method = raw\n"
		"raw_target = /dev/stdout\n"
		"data_format = ascii\n"
		"ascii_max_range = 1000\n"
		"bar_delimiter = 59\n"
		"frame_delimiter = 10\n"
		"channels = mono\n"
		"\n"
		"[smoothing]\n"
		"monstercat = 1\n"
		"noise_reduction = 68\n";
	if (!g_file_set_contents(cfg_path, cfg_txt, -1, NULL)) return;

	GSubprocessLauncher *launcher = g_subprocess_launcher_new(
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
	const char *const argv[] = {"cava", "-p", cfg_path, NULL};
	GError *err = NULL;
	app->eq_proc = g_subprocess_launcher_spawnv(launcher, argv, &err);
	g_object_unref(launcher);
	if (!app->eq_proc) {
		if (err) g_error_free(err);
		return;
	}
	GInputStream *in = g_subprocess_get_stdout_pipe(app->eq_proc);
	if (!in || !G_IS_UNIX_INPUT_STREAM(in)) {
		stop_media_eq_capture(app);
		return;
	}
	int fd = g_unix_input_stream_get_fd(G_UNIX_INPUT_STREAM(in));
	int flags = fcntl(fd, F_GETFL, 0);
	if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	app->eq_fd = fd;
	app->eq_line_len = 0;
	app->eq_fd_src = g_unix_fd_add(fd, G_IO_IN | G_IO_ERR | G_IO_HUP,
		on_eq_cava_readable, app);
}

static void on_media_eq_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	const struct m3_palette *m = &app->m3;
	int bars = EQ_BARS;
	double gap = 4.0;
	double bw = ((double)width - (double)(bars - 1) * gap) / (double)bars;
	if (bw < 2.5) bw = 2.5;
	double max_bar = 0.0;
	for (int i = 0; i < bars; i++) {
		if (app->eq_bars[i] > max_bar) max_bar = app->eq_bars[i];
	}
	bool active = app->media_playing || (app->eq_has_audio && max_bar > 0.18);
	for (int i = 0; i < bars; i++) {
		int sym = abs(i - (EQ_BANDS - 1));
		double v = (app->eq_has_audio || app->eq_proc != NULL) ? app->eq_bars[i] :
			(app->media_playing
				? (0.22 + 0.72 * fabs(sin(app->eq_phase * 2.4 + (double)sym * 0.55)))
				: 0.14);
		double bh = fmax(bw, v * (double)height);
		double bx = (double)i * (bw + gap);
		double by = ((double)height - bh) * 0.5;
		cairo_rounded_rect(cr, bx, by, bw, bh, bw * 0.5);
		if (active) {
			cairo_set_source_rgb(cr, m->primary[0], m->primary[1], m->primary[2]);
		} else {
			cairo_set_source_rgb(cr, m->surface_container_highest[0],
				m->surface_container_highest[1], m->surface_container_highest[2]);
		}
		cairo_fill(cr);
	}
}

static gboolean on_media_eq_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
	struct bar_app *app = user_data;
	if (app->island_phase == ANIM_HIDDEN || app->island_page != ISLAND_MEDIA) {
		stop_media_eq_capture(app);
		app->eq_tick_id = 0;
		app->eq_last_us = 0;
		return G_SOURCE_REMOVE;
	}
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	double dt = (app->eq_last_us > 0) ? ((double)(now_us - app->eq_last_us) / 1e6) : 0.016;
	if (dt < 0.0 || dt > 0.05) dt = 0.016;
	app->eq_last_us = now_us;
	app->eq_phase += dt * 2.7;
	for (int i = 0; i < EQ_BARS; i++) {
		double tgt = app->eq_has_audio ? app->eq_target[i] : 0.14;
		double speed = (tgt > app->eq_bars[i]) ? 28.0 : 12.0;
		double k = clamp_d(dt * speed, 0.0, 1.0);
		app->eq_bars[i] = lerp_d(app->eq_bars[i], tgt, k);
	}
	gtk_widget_queue_draw(widget);
	return G_SOURCE_CONTINUE;
}

/* --- Material You Liquid Tank Telemetry (Screenshot 3 Inspiration) --- */

static void poll_sys_telemetry(struct bar_app *app) {
	FILE *fp = fopen("/proc/stat", "r");
	if (fp) {
		char tag[16] = {0};
		uint64_t u = 0, n = 0, s = 0, id = 0, io = 0, irq = 0, sirq = 0, st = 0;
		if (fscanf(fp, "%15s %lu %lu %lu %lu %lu %lu %lu %lu",
				tag, &u, &n, &s, &id, &io, &irq, &sirq, &st) >= 5) {
			uint64_t idle_all = id + io;
			uint64_t total = u + n + s + idle_all + irq + sirq + st;
			if (app->prev_cpu_total > 0 && total > app->prev_cpu_total) {
				double dt = (double)(total - app->prev_cpu_total);
				double di = (double)(idle_all - app->prev_cpu_idle);
				app->cpu_pct = clamp_d((1.0 - di / dt) * 100.0, 0.0, 100.0);
			}
			app->prev_cpu_total = total;
			app->prev_cpu_idle = idle_all;
		}
		fclose(fp);
	}

	fp = fopen("/proc/meminfo", "r");
	if (fp) {
		char k[64];
		uint64_t val = 0;
		uint64_t tot_kb = 0, avail_kb = 0;
		while (fscanf(fp, "%63s %lu %*s\n", k, &val) == 2) {
			if (strcmp(k, "MemTotal:") == 0) tot_kb = val;
			else if (strcmp(k, "MemAvailable:") == 0) avail_kb = val;
			if (tot_kb && avail_kb) break;
		}
		fclose(fp);
		if (tot_kb > 0) {
			uint64_t used_kb = (tot_kb > avail_kb) ? (tot_kb - avail_kb) : 0;
			app->ram_gb = (double)used_kb / (1024.0 * 1024.0);
			app->ram_pct = clamp_d((double)used_kb / (double)tot_kb * 100.0, 0.0, 100.0);
		}
	}

	app->has_temp = false;
	for (int z = 0; z < 8; z++) {
		char p[96];
		snprintf(p, sizeof(p), "/sys/class/thermal/thermal_zone%d/temp", z);
		fp = fopen(p, "r");
		if (fp) {
			long millic = 0;
			if (fscanf(fp, "%ld", &millic) == 1 && millic > 1000 && millic < 130000) {
				app->temp_c = (double)millic / 1000.0;
				app->has_temp = true;
				fclose(fp);
				break;
			}
			fclose(fp);
		}
	}
	if (app->hist_count < 36) {
		app->cpu_hist[app->hist_count] = app->cpu_pct;
		app->ram_hist[app->hist_count] = app->ram_pct;
		app->hist_count++;
	} else {
		memmove(&app->cpu_hist[0], &app->cpu_hist[1], 35 * sizeof(double));
		memmove(&app->ram_hist[0], &app->ram_hist[1], 35 * sizeof(double));
		app->cpu_hist[35] = app->cpu_pct;
		app->ram_hist[35] = app->ram_pct;
	}
	if (app->home_cpu_lbl) {
		char cb[64];
		snprintf(cb, sizeof(cb), "CPU %.0f%%  ·  %.0f°C", app->cpu_pct, app->temp_c);
		gtk_label_set_text(GTK_LABEL(app->home_cpu_lbl), cb);
	}
	if (app->home_ram_lbl) {
		char rb[64];
		snprintf(rb, sizeof(rb), "RAM %.1f G (%.0f%%)", app->ram_gb, app->ram_pct);
		gtk_label_set_text(GTK_LABEL(app->home_ram_lbl), rb);
	}
	if (app->home_uptime_lbl) {
		FILE *uf = fopen("/proc/uptime", "r");
		if (uf) {
			double up = 0;
			if (fscanf(uf, "%lf", &up) == 1) {
				int h = (int)(up / 3600.0);
				int m = ((int)up % 3600) / 60;
				char ub[64];
				snprintf(ub, sizeof(ub), "%s %dh %dm", TR("已运行", "Up"), h, m);
				gtk_label_set_text(GTK_LABEL(app->home_uptime_lbl), ub);
			}
			fclose(uf);
		}
	}
	if (app->home_chart_area) gtk_widget_queue_draw(app->home_chart_area);
	if (app->clock_tank_area) {
		gtk_widget_queue_draw(app->clock_tank_area);
	}
}

static void build_wave_path(cairo_t *cr, double x, double y, double w, double h,
		double base_y, double amp, double freq, double phase) {
	cairo_new_sub_path(cr);
	cairo_move_to(cr, x, y + h);
	int steps = (int)ceil(w / 3.0);
	if (steps < 8) steps = 8;
	for (int i = 0; i <= steps; i++) {
		double t = (double)i / (double)steps;
		double px = x + t * w;
		double py = base_y + amp * (0.72 * sin(t * 2.0 * G_PI * freq + phase)
			+ 0.28 * sin(t * 2.0 * G_PI * (freq * 1.8) - phase * 0.65));
		cairo_line_to(cr, px, py);
	}
	cairo_line_to(cr, x + w, y + h);
	cairo_close_path(cr);
}

static void draw_single_tank(cairo_t *cr, double x, double y, double w, double h,
		double frac, double phase, double seed, const double bg[3], const double fill[3],
		const double ink_dark[3], const double ink_light[3],
		const char *top_lbl, const char *val_lbl) {
	double r = 18.0;
	cairo_rounded_rect(cr, x, y, w, h, r);
	cairo_set_source_rgb(cr, bg[0], bg[1], bg[2]);
	cairo_fill(cr);

	cairo_save(cr);
	cairo_rounded_rect(cr, x, y, w, h, r);
	cairo_clip(cr);

	double clamped = clamp_d(frac, 0.14, 1.0);
	double fh = h * clamped;
	double fy = y + h - fh;
	double amp = (clamped > 0.94) ? 2.2 : 4.2;

	/* Back wave layer for liquid depth */
	build_wave_path(cr, x, y, w, h, fy - 1.5, amp * 0.9, 1.25, -phase * 0.85 + seed + 2.1);
	cairo_set_source_rgba(cr, fill[0], fill[1], fill[2], 0.36);
	cairo_fill(cr);

	/* Front primary wave */
	build_wave_path(cr, x, y, w, h, fy, amp, 1.05, phase + seed);
	cairo_set_source_rgb(cr, fill[0], fill[1], fill[2]);
	cairo_fill(cr);

	/* Subtle liquid crest highlight along the front wave */
	cairo_new_sub_path(cr);
	int steps = (int)ceil(w / 3.0);
	if (steps < 8) steps = 8;
	for (int i = 0; i <= steps; i++) {
		double t = (double)i / (double)steps;
		double px = x + t * w;
		double py = fy + amp * (0.72 * sin(t * 2.0 * G_PI * 1.05 + phase + seed)
			+ 0.28 * sin(t * 2.0 * G_PI * (1.05 * 1.8) - (phase + seed) * 0.65));
		if (i == 0) cairo_move_to(cr, px, py + 0.5);
		else cairo_line_to(cr, px, py + 0.5);
	}
	cairo_set_line_width(cr, 1.2);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.22);
	cairo_stroke(cr);

	cairo_restore(cr);

	/* Small label top-left */
	PangoLayout *l1 = pango_cairo_create_layout(cr);
	PangoFontDescription *d1 = pango_font_description_from_string("monospace Bold 8.5");
	pango_layout_set_font_description(l1, d1);
	pango_layout_set_text(l1, top_lbl, -1);
	const double *top_c = (frac > 0.85) ? ink_dark : ink_light;
	cairo_set_source_rgb(cr, top_c[0], top_c[1], top_c[2]);
	cairo_move_to(cr, x + 11.0, y + 10.0);
	pango_cairo_show_layout(cr, l1);
	pango_font_description_free(d1);
	g_object_unref(l1);

	/* Big value bottom-left */
	PangoLayout *l2 = pango_cairo_create_layout(cr);
	PangoFontDescription *d2 = pango_font_description_from_string("monospace Bold 13.5");
	pango_layout_set_font_description(l2, d2);
	pango_layout_set_text(l2, val_lbl, -1);
	int pw = 0, ph = 0;
	pango_layout_get_pixel_size(l2, &pw, &ph);
	const double *bot_c = ink_dark;
	cairo_set_source_rgb(cr, bot_c[0], bot_c[1], bot_c[2]);
	cairo_move_to(cr, x + 11.0, y + h - ph - 10.0);
	pango_cairo_show_layout(cr, l2);
	pango_font_description_free(d2);
	g_object_unref(l2);
}

static gboolean on_clock_tank_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
	struct bar_app *app = user_data;
	if (app->island_phase == ANIM_HIDDEN || app->island_page != ISLAND_CLOCK || app->clock_cal_view) {
		app->tank_tick_id = 0;
		app->tank_last_us = 0;
		return G_SOURCE_REMOVE;
	}
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	double dt = (app->tank_last_us > 0) ? ((double)(now_us - app->tank_last_us) / 1e6) : 0.016;
	if (dt < 0.0 || dt > 0.05) dt = 0.016;
	app->tank_last_us = now_us;
	app->tank_phase += dt * 2.6;
	gtk_widget_queue_draw(widget);
	return G_SOURCE_CONTINUE;
}

static void on_clock_tank_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	const struct m3_palette *m = &app->m3;
	double gap = 8.0;
	double tw = ((double)width - gap * 2.0) / 3.0;
	double th = (double)height;

	char cpu_s[16], ram_s[16], tmp_s[16];
	snprintf(cpu_s, sizeof(cpu_s), "%.0f%%", app->cpu_pct);
	snprintf(ram_s, sizeof(ram_s), "%.1fG", app->ram_gb);
	if (app->has_temp) {
		snprintf(tmp_s, sizeof(tmp_s), "%.0f°", app->temp_c);
	} else {
		snprintf(tmp_s, sizeof(tmp_s), "%d%%", app->cur_vol_pct);
	}

	draw_single_tank(cr, 0.0, 0.0, tw, th, app->cpu_pct / 100.0, app->tank_phase, 0.0,
		m->surface_container, m->primary_container, m->on_primary_container,
		m->on_surface_variant, "CPU", cpu_s);
	draw_single_tank(cr, tw + gap, 0.0, tw, th, app->ram_pct / 100.0, app->tank_phase, 1.9,
		m->surface_container, m->primary, m->on_primary,
		m->on_surface_variant, "RAM", ram_s);
	draw_single_tank(cr, (tw + gap) * 2.0, 0.0, tw, th,
		app->has_temp ? (app->temp_c / 100.0) : ((double)app->cur_vol_pct / 100.0),
		app->tank_phase, 3.7,
		m->surface_container, m->tertiary, m->on_primary,
		m->on_surface_variant, app->has_temp ? "TEMP" : "VOL", tmp_s);
}

static void on_clock_flip_cal_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	app->clock_cal_view = !app->clock_cal_view;
	gtk_stack_set_visible_child_name(GTK_STACK(app->clock_sub_stack),
		app->clock_cal_view ? "cal" : "tanks");
	if (!app->clock_cal_view && app->clock_tank_area && app->tank_tick_id == 0) {
		app->tank_last_us = 0;
		app->tank_tick_id = gtk_widget_add_tick_callback(
			app->clock_tank_area, on_clock_tank_tick, app, NULL);
	}
}

static void on_clock_sec_toggle_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	app->clock_detailed = !app->clock_detailed;
	time_t now = time(NULL);
	struct tm tm_now;
	localtime_r(&now, &tm_now);
	char time_buf[64];
	if (app->clock_detailed) {
		strftime(time_buf, sizeof(time_buf), "%m-%d  %H : %M : %S", &tm_now);
	} else {
		strftime(time_buf, sizeof(time_buf), "%H : %M", &tm_now);
	}
	gtk_button_set_label(GTK_BUTTON(app->clock_btn), time_buf);
}

static void on_conn_seg_wifi_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	sync_conn_tab_ui(user_data, false);
}

static void on_conn_seg_bt_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	sync_conn_tab_ui(user_data, true);
}

/* --- Win11 Desktop Menu Handlers --- */

static void on_w11_display_sub_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	gtk_stack_set_visible_child_name(GTK_STACK(app->menu_stack), "display");
	sync_display_controls(app);
	int bw = gtk_widget_get_width(app->bar_win);
	int ow = (app->out_w > 0) ? app->out_w : (bw > 600 ? bw + 20 : 1280);
	int oh = (app->out_h > 0) ? (app->out_h - 50) : 670;
	app->menu_tw = 276.0;
	app->menu_th = 228.0;
	tiny_morph_bin_invalidate_cache(app->menu_card, false);
	app->menu_tx = clamp_d(app->menu_tx, 10.0, (double)ow - app->menu_tw - 12.0);
	app->menu_ty = clamp_d(app->menu_ty, 8.0, (double)oh - app->menu_th - 12.0);
	ensure_menu_tick(app);
}

static void on_w11_display_back_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	gtk_stack_set_visible_child_name(GTK_STACK(app->menu_stack), "main");
	app->menu_tw = 216.0;
	app->menu_th = 192.0;
	tiny_morph_bin_invalidate_cache(app->menu_card, false);
	ensure_menu_tick(app);
}

static void wp_save_dir(const char *dir) {
	if (!dir || !dir[0]) return;
	const char *cfg_home = getenv("XDG_CONFIG_HOME");
	char *cfg_dir = (cfg_home && cfg_home[0])
		? g_build_filename(cfg_home, "tiny-niri", NULL)
		: g_build_filename(g_get_home_dir(), ".config", "tiny-niri", NULL);
	g_mkdir_with_parents(cfg_dir, 0755);
	char *cfg = g_build_filename(cfg_dir, "wp_dir", NULL);
	g_free(cfg_dir);
	FILE *f = fopen(cfg, "w");
	if (f) {
		fprintf(f, "%s\n", dir);
		fclose(f);
	}
	g_free(cfg);
}



static void on_w11_wallpaper_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	hide_menu(app);
	show_island(app, ISLAND_WALLPAPER, NULL);
}

static void on_w11_terminal_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	ipc_send(app, "SPAWN_TERMINAL\n");
	hide_menu(app);
}

static void on_w11_files_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	spawn_tiny_files();
	hide_menu(app);
}

static void on_w11_apps_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	hide_menu(app);
	show_island(app, ISLAND_LAUNCHER, app->arch_btn);
}

/* --- Live System Polling --- */

static void update_network_fallback(struct bar_app *app) {
	DIR *dir = opendir("/sys/class/net");
	if (!dir) {
		gtk_label_set_text(GTK_LABEL(app->wifi_lbl), "离线");
		return;
	}
	char active_iface[256] = {0};
	struct dirent *ent;
	while ((ent = readdir(dir)) != NULL) {
		if (ent->d_name[0] == '.' || strcmp(ent->d_name, "lo") == 0) continue;
		char path[320];
		snprintf(path, sizeof(path), "/sys/class/net/%s/operstate", ent->d_name);
		FILE *f = fopen(path, "r");
		if (!f) continue;
		char state[32] = {0};
		if (fgets(state, sizeof(state), f) && strncmp(state, "up", 2) == 0) {
			snprintf(active_iface, sizeof(active_iface), "%.63s", ent->d_name);
			fclose(f);
			break;
		}
		fclose(f);
	}
	closedir(dir);
	gtk_label_set_text(GTK_LABEL(app->wifi_lbl), active_iface[0] ? active_iface : "离线");
}

static void update_battery_label(struct bar_app *app) {
	DIR *dir = opendir("/sys/class/power_supply");
	if (!dir) {
		gtk_widget_set_visible(app->bat_btn, FALSE);
		return;
	}
	int cap = -1;
	struct dirent *ent;
	while ((ent = readdir(dir)) != NULL) {
		if (strncmp(ent->d_name, "BAT", 3) != 0) continue;
		char path[320];
		snprintf(path, sizeof(path), "/sys/class/power_supply/%s/capacity", ent->d_name);
		FILE *f = fopen(path, "r");
		if (f) {
			if (fscanf(f, "%d", &cap) != 1) cap = -1;
			fclose(f);
			break;
		}
	}
	closedir(dir);
	if (cap >= 0) {
		char buf[32];
		snprintf(buf, sizeof(buf), "%d%%", cap);
		gtk_label_set_text(GTK_LABEL(app->bat_lbl), buf);
		gtk_widget_set_visible(app->bat_btn, TRUE);
	} else {
		gtk_widget_set_visible(app->bat_btn, FALSE);
	}
}

static void apply_media_art_tex(struct bar_app *app, GdkTexture *tex) {
	g_clear_object(&app->media_art_tex);
	app->media_art_tex = tex;
	bool has_tex = (tex != NULL);
	if (app->media_cover_bar) {
		gtk_image_set_from_paintable(GTK_IMAGE(app->media_cover_bar),
			has_tex ? GDK_PAINTABLE(tex) : NULL);
		gtk_widget_set_visible(app->media_cover_bar, has_tex);
	}
	if (app->media_img) gtk_widget_set_visible(app->media_img, !has_tex);
	if (app->media_cover_isl) {
		gtk_image_set_from_paintable(GTK_IMAGE(app->media_cover_isl),
			has_tex ? GDK_PAINTABLE(tex) : NULL);
		gtk_widget_set_visible(app->media_cover_isl, has_tex);
	}
	if (app->media_disc_isl) gtk_widget_set_visible(app->media_disc_isl, !has_tex);
}

static void on_media_art_http_done(GObject *src, GAsyncResult *res, gpointer user_data) {
	struct bar_app *app = user_data;
	GBytes *bytes = NULL;
	if (g_subprocess_communicate_finish(G_SUBPROCESS(src), res, &bytes, NULL, NULL) && bytes) {
		if (g_bytes_get_size(bytes) > 0) {
			GdkTexture *tex = gdk_texture_new_from_bytes(bytes, NULL);
			if (tex) apply_media_art_tex(app, tex);
		}
		g_bytes_unref(bytes);
	}
}

static void update_media_art(struct bar_app *app, const char *art_url) {
	if (!art_url) art_url = "";
	if (strcmp(app->media_art_url, art_url) == 0) return;
	snprintf(app->media_art_url, sizeof(app->media_art_url), "%.*s",
		(int)(sizeof(app->media_art_url) - 1), art_url);
	if (!art_url[0]) {
		apply_media_art_tex(app, NULL);
		return;
	}
	if (g_str_has_prefix(art_url, "file://")) {
		GdkTexture *tex = NULL;
		char *path = g_filename_from_uri(art_url, NULL, NULL);
		if (path) {
			tex = gdk_texture_new_from_filename(path, NULL);
			g_free(path);
		}
		apply_media_art_tex(app, tex);
	} else if (g_str_has_prefix(art_url, "http://") || g_str_has_prefix(art_url, "https://")) {
		const char *const argv[] = {"curl", "-fsSL", "--max-time", "4", art_url, NULL};
		GSubprocess *proc = g_subprocess_newv(argv,
			G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
		if (proc) {
			g_subprocess_communicate_async(proc, NULL, NULL, on_media_art_http_done, app);
			g_object_unref(proc);
		}
	}
}

static void on_async_status_done(GObject *src, GAsyncResult *res, gpointer user_data) {
	struct bar_app *app = user_data;
	app->async_busy = false;
	char *stdout_buf = NULL;
	if (!g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &stdout_buf, NULL, NULL) ||
			!stdout_buf) {
		g_free(stdout_buf);
		return;
	}

	char **lines = g_strsplit(stdout_buf, "\n", 4);
	if (lines && lines[0] && strncmp(lines[0], "Volume:", 7) == 0) {
		double val = 0.0;
		if (sscanf(lines[0] + 7, "%lf", &val) == 1) {
			int pct = (int)lround(val * 100.0);
			bool muted = (strstr(lines[0], "MUTED") != NULL);
			app->cur_vol_pct = pct;
			app->cur_vol_muted = muted;
			char vbuf[24];
			snprintf(vbuf, sizeof(vbuf), "%d%%", pct);
			gtk_label_set_text(GTK_LABEL(app->vol_lbl), vbuf);
			if (app->vol_img) {
				gtk_widget_queue_draw(app->vol_img);
			}
			if (app->audio_mute_img) {
				gtk_widget_queue_draw(app->audio_mute_img);
			}
			if (app->island_page == ISLAND_AUDIO && app->audio_pct_lbl) {
				gtk_label_set_text(GTK_LABEL(app->audio_pct_lbl), vbuf);
			}
		}
	}

	if (lines && lines[0] && lines[1]) {
		char *sep = strchr(lines[1], '|');
		if (sep) {
			*sep = '\0';
			const char *st = lines[1];
			char **meta = g_strsplit(sep + 1, "|||", 3);
			const char *title = (meta[0] && meta[0][0]) ? meta[0] : "";
			const char *artist = (meta[0] && meta[1] && meta[1][0]) ? meta[1] : "";
			const char *art_url = (meta[0] && meta[1] && meta[2] && meta[2][0]) ? meta[2] : "";
			if (title[0]) {
				app->media_playing = (strcmp(st, "Playing") == 0);
				char bar_txt[256];
				if (artist[0]) {
					snprintf(bar_txt, sizeof(bar_txt), "%s - %s", title, artist);
				} else {
					snprintf(bar_txt, sizeof(bar_txt), "%s", title);
				}
				gtk_label_set_text(GTK_LABEL(app->media_lbl), bar_txt);
				snprintf(app->media_track_str, sizeof(app->media_track_str), "%.*s",
					(int)(sizeof(app->media_track_str) - 1), title);
				snprintf(app->media_artist_str, sizeof(app->media_artist_str), "%.*s",
					(int)(sizeof(app->media_artist_str) - 1), artist);
			} else {
				app->media_playing = false;
				gtk_label_set_text(GTK_LABEL(app->media_lbl), "--");
				snprintf(app->media_track_str, sizeof(app->media_track_str), "%s", TR("暂无播放", "Nothing playing"));
				app->media_artist_str[0] = '\0';
			}
			update_media_art(app, art_url);
			g_strfreev(meta);
			if (app->media_img) gtk_widget_queue_draw(app->media_img);
			if (app->media_title_lbl) {
				gtk_label_set_text(GTK_LABEL(app->media_title_lbl), app->media_track_str);
			}
			if (app->media_sub_lbl) {
				char sub_buf[192];
				const char *st_s = app->media_playing ? TR("正在播放", "Playing") : TR("已暂停", "Paused");
				if (app->media_artist_str[0]) {
					snprintf(sub_buf, sizeof(sub_buf), "%s · %s", app->media_artist_str, st_s);
				} else {
					snprintf(sub_buf, sizeof(sub_buf), "MPRIS · %s", st_s);
				}
				gtk_label_set_text(GTK_LABEL(app->media_sub_lbl), sub_buf);
			}
			if (app->media_play_img) {
				gtk_widget_queue_draw(app->media_play_img);
			}
			if (app->island_page == ISLAND_MEDIA && app->media_eq_area && app->eq_tick_id == 0) {
				start_media_eq_capture(app);
				app->eq_last_us = 0;
				app->eq_tick_id = gtk_widget_add_tick_callback(
					app->media_eq_area, on_media_eq_tick, app, NULL);
			}
		}
	}

	if (lines && lines[0] && lines[1] && lines[2]) {
		g_strstrip(lines[2]);
		if (lines[2][0]) {
			gtk_label_set_text(GTK_LABEL(app->wifi_lbl), lines[2]);
		} else {
			update_network_fallback(app);
		}
	}

	g_strfreev(lines);
	g_free(stdout_buf);
}

static void poll_async_status(struct bar_app *app) {
	if (app->async_busy) return;
	const char *cmd =
		"wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || echo 'Volume: --'; "
		"st=$(playerctl status 2>/dev/null || true); "
		"tt=$(playerctl metadata --format '{{title}}|||{{artist}}|||{{mpris:artUrl}}' 2>/dev/null || true); "
		"printf '%s|%s\\n' \"$st\" \"$tt\"; "
		"nmcli -t -f ACTIVE,SSID dev wifi 2>/dev/null | sed -n 's/^yes://p' | head -n1";
	const char *const argv[] = {"/bin/sh", "-c", cmd, NULL};
	GSubprocess *proc = g_subprocess_newv(argv,
		G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
	if (!proc) return;
	app->async_busy = true;
	g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_async_status_done, app);
	g_object_unref(proc);
}

static gboolean on_status_tick(gpointer user_data) {
	struct bar_app *app = user_data;
	time_t now = time(NULL);
	struct tm tm_now;
	localtime_r(&now, &tm_now);

	char time_buf[64];
	if (app->clock_detailed) {
		strftime(time_buf, sizeof(time_buf), "%m-%d  %H : %M : %S", &tm_now);
	} else {
		strftime(time_buf, sizeof(time_buf), "%H : %M", &tm_now);
	}
	gtk_button_set_label(GTK_BUTTON(app->clock_btn), time_buf);

	if (app->island_page == ISLAND_CLOCK && app->clock_hero_lbl) {
		char hbuf[32];
		strftime(hbuf, sizeof(hbuf), "%H:%M:%S", &tm_now);
		gtk_label_set_text(GTK_LABEL(app->clock_hero_lbl), hbuf);
	}

	static int tick_count = 0;
	if (tick_count % 2 == 0) {
		update_battery_label(app);
		poll_async_status(app);
		if (app->island_page == ISLAND_CLOCK || app->draw_open) {
			poll_sys_telemetry(app);
		}
	}
	tick_count++;
	return G_SOURCE_CONTINUE;
}

/* --- IPC --- */

static void toggle_draw_pad(struct bar_app *app);

static void handle_ipc_line(struct bar_app *app, const char *line) {
	if (strncmp(line, "SHOT_CLIPBOARD ", 15) == 0) {
		const char *spath = line + 15;
		if (spath[0]) {
			GdkTexture *tex = gdk_texture_new_from_filename(spath, NULL);
			if (tex) {
				GdkClipboard *cb = gdk_display_get_clipboard(gdk_display_get_default());
				if (cb) gdk_clipboard_set_texture(cb, tex);
				g_object_unref(tex);
			}
		}
		return;
	}
	if (strcmp(line, "TOGGLE_LAUNCHER") == 0) {
		toggle_island(app, ISLAND_LAUNCHER, app->arch_btn);
	} else if (strcmp(line, "HIDE_LAUNCHER") == 0) {
		hide_island(app);
	} else if (strcmp(line, "HIDE_MENU") == 0) {
		hide_menu(app);
	} else if (strcmp(line, "HIDE_DRAW") == 0) {
		if (app->draw_open) toggle_draw_pad(app);
	} else if (strcmp(line, "TOGGLE_HOTKEYS") == 0) {
		extern void toggle_hotkeys_modal(struct bar_app *app);
		toggle_hotkeys_modal(app);
	} else if (strncmp(line, "DESKTOP_MENU ", 13) == 0) {
		int cx = 100, cy = 100;
		if (sscanf(line + 13, "%d %d", &cx, &cy) == 2) {
			show_desktop_menu(app, cx, cy);
		}
	} else if (strncmp(line, "THEME_SEED ", 11) == 0) {
		double sr = 0.816, sg = 0.737, sb = 1.000;
		if (sscanf(line + 11, "%lf %lf %lf", &sr, &sg, &sb) == 3) {
			if (fabs(sr - app->seed_r) > 0.004 ||
					fabs(sg - app->seed_g) > 0.004 ||
					fabs(sb - app->seed_b) > 0.004) {
				app->seed_r = sr;
				app->seed_g = sg;
				app->seed_b = sb;
				start_theme_transition(app, false);
			}
		}
	} else if (strncmp(line, "OUT_INFO ", 9) == 0) {
		char oname[64] = {0};
		int w = 0, h = 0, mhz = 0;
		if (sscanf(line + 9, "%63s %d %d %d", oname, &w, &h, &mhz) >= 4) {
			snprintf(app->out_name, sizeof(app->out_name), "%s", oname);
			app->out_w = w;
			app->out_h = h;
			app->out_mhz = mhz;
			app->num_pending_modes = 0;
		}
	} else if (strncmp(line, "OUT_MODE ", 9) == 0) {
		int mw = 0, mh = 0, mmhz = 0;
		if (sscanf(line + 9, "%d %d %d", &mw, &mh, &mmhz) == 3 &&
				app->num_pending_modes < MAX_OUT_MODES) {
			app->pending_modes[app->num_pending_modes++] =
				(struct out_mode_entry){mw, mh, mmhz};
		}
	} else if (strcmp(line, "OUT_MODES_END") == 0) {
		app->num_out_modes = app->num_pending_modes;
		if (app->num_out_modes > 0) {
			memcpy(app->out_modes, app->pending_modes,
				(size_t)app->num_out_modes * sizeof(app->out_modes[0]));
		}
		if (app->menu_phase == ANIM_OPEN || app->menu_phase == ANIM_OPENING) {
			sync_display_controls(app);
		}
		if (app->bar_win) gtk_widget_queue_draw(app->bar_win);
		if (app->ws_area) gtk_widget_queue_draw(app->ws_area);
		if (app->draw_card) gtk_widget_queue_draw(app->draw_card);
		if (app->draw_win) gtk_widget_queue_draw(app->draw_win);
	} else if (strncmp(line, "WS ", 3) == 0) {
		int ws = 1, mask = 0, count = app->num_workspaces;
		int parsed = sscanf(line + 3, "%d %d %d", &ws, &mask, &count);
		if (parsed >= 1) {
			if (parsed >= 3) {
				count = clamp_int(count, 1, MAX_WORKSPACES);
				if (count != app->num_workspaces) {
					app->num_workspaces = count;
					if (app->ws_area) {
						gtk_drawing_area_set_content_width(
							GTK_DRAWING_AREA(app->ws_area), ws_area_w(count));
					}
					if (app->active_ws >= count) app->active_ws = count - 1;
					double max_gx = ws_slot_x(count - 1);
					if (app->glider_x > max_gx) app->glider_x = max_gx;
				}
			}
			app->occupied_mask = mask;
			if (ws >= 1 && ws <= app->num_workspaces && (ws - 1) != app->active_ws) {
				start_ws_glide_to(app, ws - 1);
			}
			if (app->ws_area) gtk_widget_queue_draw(app->ws_area);
		}
	} else if (strcmp(line, "WIN_BEGIN") == 0) {
		app->collecting_wins = true;
		if (!app->pending_wins) {
			app->pending_wins = g_ptr_array_new_with_free_func(free_win_entry);
		} else {
			g_ptr_array_set_size(app->pending_wins, 0);
		}
	} else if (strncmp(line, "WIN ", 4) == 0 && app->collecting_wins) {
		const char *p = line + 4;
		const char *sp1 = strchr(p, ' ');
		if (!sp1) return;
		const char *sp2 = strchr(sp1 + 1, ' ');
		if (!sp2) return;
		const char *sp3 = strchr(sp2 + 1, ' ');
		if (!sp3) return;
		struct win_entry *w = g_new0(struct win_entry, 1);
		w->id = g_strndup(p, (gsize)(sp1 - p));
		w->focused = (sp1[1] == '1');
		w->ws = atoi(sp2 + 1);
		const char *rest = sp3 + 1;
		const char *tab = strchr(rest, '\t');
		if (tab) {
			w->app_id = g_strndup(rest, (gsize)(tab - rest));
			w->title = g_strdup(tab + 1);
		} else {
			w->app_id = g_strdup("");
			w->title = g_strdup(rest);
		}
		g_ptr_array_add(app->pending_wins, w);
	} else if (strcmp(line, "WIN_END") == 0) {
		app->collecting_wins = false;
		rebuild_running_pills(app);
	}
}

static gboolean on_ipc_readable(GIOChannel *src, GIOCondition cond, gpointer user_data) {
	(void)src;
	struct bar_app *app = user_data;
	if (cond & (G_IO_HUP | G_IO_ERR)) {
		g_application_quit(G_APPLICATION(app->gtk_app));
		return G_SOURCE_REMOVE;
	}
	char buf[2048];
	ssize_t n = read(app->ipc_fd, buf, sizeof(buf));
	if (n <= 0) {
		if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
			g_application_quit(G_APPLICATION(app->gtk_app));
			return G_SOURCE_REMOVE;
		}
		return G_SOURCE_CONTINUE;
	}
	g_string_append_len(app->ipc_buf, buf, n);
	char *nl;
	while ((nl = strchr(app->ipc_buf->str, '\n')) != NULL) {
		gsize line_len = (gsize)(nl - app->ipc_buf->str);
		char *line = g_strndup(app->ipc_buf->str, line_len);
		handle_ipc_line(app, line);
		g_free(line);
		g_string_erase(app->ipc_buf, 0, (gssize)(line_len + 1));
	}
	return G_SOURCE_CONTINUE;
}

static void connect_ipc(struct bar_app *app) {
	app->ipc_fd = -1;
	app->ipc_buf = g_string_new(NULL);
	const char *sock_path = getenv("TINY_NIRI_SOCK");
	if (!sock_path || !sock_path[0]) return;

	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return;
	struct sockaddr_un addr = {0};
	addr.sun_family = AF_UNIX;
	snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path);
	if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		close(fd);
		return;
	}
	app->ipc_fd = fd;
	app->ipc_chan = g_io_channel_unix_new(fd);
	g_io_add_watch(app->ipc_chan, G_IO_IN | G_IO_HUP | G_IO_ERR, on_ipc_readable, app);
}

/* --- Dynamic Island & Win11 Menu Builders --- */

static bool wp_is_video_ext(const char *name) {
	if (!name) return false;
	const char *dot = strrchr(name, '.');
	if (!dot) return false;
	return g_ascii_strcasecmp(dot, ".mp4") == 0 ||
		g_ascii_strcasecmp(dot, ".webm") == 0 ||
		g_ascii_strcasecmp(dot, ".mkv") == 0 ||
		g_ascii_strcasecmp(dot, ".mov") == 0;
}

static bool wp_is_supported_file(const char *name) {
	if (!name || name[0] == '.') return false;
	const char *dot = strrchr(name, '.');
	if (!dot) return false;
	return g_ascii_strcasecmp(dot, ".png") == 0 ||
		g_ascii_strcasecmp(dot, ".jpg") == 0 ||
		g_ascii_strcasecmp(dot, ".jpeg") == 0 ||
		g_ascii_strcasecmp(dot, ".webp") == 0 ||
		g_ascii_strcasecmp(dot, ".bmp") == 0 ||
		wp_is_video_ext(name);
}

static void wp_read_saved_active_path(struct bar_app *app) {
	if (app->wp_active_path && app->wp_active_path[0]) return;
	const char *cfg_home = getenv("XDG_CONFIG_HOME");
	char *cfg = (cfg_home && cfg_home[0])
		? g_build_filename(cfg_home, "tiny-niri", "config", NULL)
		: g_build_filename(g_get_home_dir(), ".config", "tiny-niri", "config", NULL);
	FILE *f = fopen(cfg, "r");
	g_free(cfg);
	if (!f) return;
	char line[640];
	while (fgets(line, sizeof(line), f)) {
		size_t len = strlen(line);
		while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
		if (strncmp(line, "wallpaper=", 10) == 0 && line[10]) {
			g_free(app->wp_active_path);
			app->wp_active_path = g_strdup(line + 10);
			break;
		}
	}
	fclose(f);
}

static GdkTexture *wp_load_square_thumb(const char *path, bool is_video) {
	char *load_path = NULL;
	if (is_video) {
		g_mkdir_with_parents("/tmp/tiny_niri_wp_thumbs", 0755);
		guint h = g_str_hash(path);
		load_path = g_strdup_printf("/tmp/tiny_niri_wp_thumbs/v_%08x.jpg", h);
		if (!g_file_test(load_path, G_FILE_TEST_EXISTS)) {
			char *argv1[] = {
				"ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
				"-ss", "00:00:00.5", "-i", (char *)path,
				"-frames:v", "1",
				"-vf", "scale=272:272:force_original_aspect_ratio=increase,crop=272:272",
				load_path, NULL
			};
			g_spawn_sync(NULL, argv1, NULL,
				G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
				NULL, NULL, NULL, NULL, NULL, NULL);
			if (!g_file_test(load_path, G_FILE_TEST_EXISTS)) {
				char *argv2[] = {
					"ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
					"-i", (char *)path,
					"-frames:v", "1",
					"-vf", "scale=272:272:force_original_aspect_ratio=increase,crop=272:272",
					load_path, NULL
				};
				g_spawn_sync(NULL, argv2, NULL,
					G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
					NULL, NULL, NULL, NULL, NULL, NULL);
			}
		}
	}
	const char *img_path = load_path ? load_path : path;
	GdkPixbuf *raw = gdk_pixbuf_new_from_file_at_scale(img_path, 272, 272, TRUE, NULL);
	g_free(load_path);
	if (!raw) return NULL;

	int pw = gdk_pixbuf_get_width(raw);
	int ph = gdk_pixbuf_get_height(raw);
	int side = (pw < ph) ? pw : ph;
	int ox = (pw - side) / 2;
	int oy = (ph - side) / 2;
	GdkPixbuf *sub = gdk_pixbuf_new_subpixbuf(raw, ox, oy, side, side);
	GdkPixbuf *sq = gdk_pixbuf_scale_simple(sub, 136, 136, GDK_INTERP_BILINEAR);
	g_object_unref(sub);
	g_object_unref(raw);
	if (!sq) return NULL;

	int nch = gdk_pixbuf_get_n_channels(sq);
	int rs = gdk_pixbuf_get_rowstride(sq);
	gsize sz = (gsize)rs * (gsize)gdk_pixbuf_get_height(sq);
	GBytes *bytes = g_bytes_new(gdk_pixbuf_read_pixels(sq), sz);
	GdkTexture *tex = gdk_memory_texture_new(
		gdk_pixbuf_get_width(sq), gdk_pixbuf_get_height(sq),
		(nch == 4) ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8,
		bytes, (gsize)rs);
	g_bytes_unref(bytes);
	g_object_unref(sq);
	return tex;
}

static void wp_sync_active_cards(struct bar_app *app) {
	if (!app->wp_flow_box) return;
	for (GtkWidget *c = gtk_widget_get_first_child(app->wp_flow_box);
			c != NULL; c = gtk_widget_get_next_sibling(c)) {
		const char *p = g_object_get_data(G_OBJECT(c), "wp-path");
		GtkWidget *card = gtk_flow_box_child_get_child(GTK_FLOW_BOX_CHILD(c));
		if (!card) continue;
		if (p && app->wp_active_path && strcmp(p, app->wp_active_path) == 0) {
			gtk_widget_add_css_class(card, "wp-card-active");
		} else {
			gtk_widget_remove_css_class(card, "wp-card-active");
		}
	}
}

static void wp_apply_path(struct bar_app *app, const char *path) {
	if (!path || !path[0]) return;
	g_free(app->wp_active_path);
	app->wp_active_path = g_strdup(path);
	wp_sync_active_cards(app);
	char *msg = g_strdup_printf("SET_WALLPAPER %s\n", path);
	ipc_send(app, msg);
	g_free(msg);
}

static void wp_navigate_to(struct bar_app *app, const char *dir) {
	if (!dir || !dir[0] || !g_file_test(dir, G_FILE_TEST_IS_DIR)) return;
	char *copy = g_strdup(dir);
	g_free(app->wp_dir);
	app->wp_dir = copy;
	wp_save_dir(app->wp_dir);
	if (app->wp_search_entry &&
			gtk_editable_get_text(GTK_EDITABLE(app->wp_search_entry))[0] != '\0') {
		gtk_editable_set_text(GTK_EDITABLE(app->wp_search_entry), "");
	}
	app->wp_loaded = false;
	populate_wallpaper_grid(app);
}

static void on_wp_child_activated(GtkFlowBox *box, GtkFlowBoxChild *child, gpointer user_data) {
	(void)box;
	struct bar_app *app = user_data;
	const char *path = g_object_get_data(G_OBJECT(child), "wp-path");
	gboolean is_dir = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "wp-is-dir"));
	if (is_dir) {
		wp_navigate_to(app, path);
	} else {
		wp_apply_path(app, path);
	}
}

static gboolean wp_filter_func(GtkFlowBoxChild *child, gpointer user_data) {
	struct bar_app *app = user_data;
	const char *q = app->wp_search_entry
		? gtk_editable_get_text(GTK_EDITABLE(app->wp_search_entry)) : "";
	if (!q || !q[0]) return TRUE;
	const char *hay = g_object_get_data(G_OBJECT(child), "wp-name-lower");
	if (!hay) return FALSE;
	char *ql = g_utf8_strdown(q, -1);
	gboolean ok = (strstr(hay, ql) != NULL);
	g_free(ql);
	return ok;
}

static void on_wp_search_changed(GtkEditable *entry, gpointer user_data) {
	(void)entry;
	struct bar_app *app = user_data;
	if (app->wp_flow_box) {
		gtk_flow_box_invalidate_filter(GTK_FLOW_BOX(app->wp_flow_box));
	}
}

static void on_wp_search_activate(GtkEntry *entry, gpointer user_data) {
	(void)entry;
	struct bar_app *app = user_data;
	if (!app->wp_flow_box) return;
	for (GtkWidget *c = gtk_widget_get_first_child(app->wp_flow_box);
			c != NULL; c = gtk_widget_get_next_sibling(c)) {
		GtkFlowBoxChild *fc = GTK_FLOW_BOX_CHILD(c);
		if (wp_filter_func(fc, app)) {
			const char *path = g_object_get_data(G_OBJECT(fc), "wp-path");
			gboolean is_dir = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(fc), "wp-is-dir"));
			if (is_dir) wp_navigate_to(app, path);
			else wp_apply_path(app, path);
			break;
		}
	}
}

static const char *SVG_WP_FOLDER_OUTLINE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='1.7' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M3 7a2 2 0 0 1 2-2h4.2l2 2.2H19a2 2 0 0 1 2 2v8.8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V7z'/></svg>";

static void wp_load_saved_dir(struct bar_app *app) {
	if (app->wp_dir && app->wp_dir[0] && g_file_test(app->wp_dir, G_FILE_TEST_IS_DIR)) return;
	g_free(app->wp_dir);
	app->wp_dir = NULL;
	const char *cfg_home = getenv("XDG_CONFIG_HOME");
	char *cfg = (cfg_home && cfg_home[0])
		? g_build_filename(cfg_home, "tiny-niri", "wp_dir", NULL)
		: g_build_filename(g_get_home_dir(), ".config", "tiny-niri", "wp_dir", NULL);
	FILE *f = fopen(cfg, "r");
	g_free(cfg);
	if (f) {
		char line[640];
		if (fgets(line, sizeof(line), f)) {
			size_t len = strlen(line);
			while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
			if (line[0] && g_file_test(line, G_FILE_TEST_IS_DIR)) {
				app->wp_dir = g_strdup(line);
			}
		}
		fclose(f);
	}
	if (!app->wp_dir) {
		char *pic = g_build_filename(g_get_home_dir(), "Pictures", NULL);
		if (g_file_test(pic, G_FILE_TEST_IS_DIR)) {
			app->wp_dir = pic;
		} else {
			g_free(pic);
			app->wp_dir = g_strdup(g_get_home_dir());
		}
	}
}

static void on_wp_up_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	if (!app->wp_dir || strcmp(app->wp_dir, "/") == 0) return;
	char *parent = g_path_get_dirname(app->wp_dir);
	if (parent && strcmp(parent, app->wp_dir) != 0) {
		wp_navigate_to(app, parent);
	}
	g_free(parent);
}

static void on_wp_home_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	wp_navigate_to(user_data, g_get_home_dir());
}

static void on_wp_refresh_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	app->wp_loaded = false;
	populate_wallpaper_grid(app);
}

static gint wp_cmp_paths(gconstpointer a, gconstpointer b) {
	const char *pa = *(const char *const *)a;
	const char *pb = *(const char *const *)b;
	const char *ba = strrchr(pa, '/');
	const char *bb = strrchr(pb, '/');
	return g_ascii_strcasecmp(ba ? ba + 1 : pa, bb ? bb + 1 : pb);
}

struct wp_thumb_job {
	struct bar_app *app;
	guint gen;
	guint idx_offset;
	GPtrArray *paths;
};

struct wp_thumb_done {
	struct bar_app *app;
	guint gen;
	guint idx;
	GdkTexture *tex;
};

static gboolean wp_apply_thumb_idle(gpointer data) {
	struct wp_thumb_done *d = data;
	if (d->app && d->app->wp_flow_box && d->gen == d->app->wp_load_gen && d->tex) {
		GtkFlowBoxChild *fc = gtk_flow_box_get_child_at_index(
			GTK_FLOW_BOX(d->app->wp_flow_box), (gint)d->idx);
		if (fc) {
			GtkWidget *pic = g_object_get_data(G_OBJECT(fc), "wp-pic");
			if (pic && GTK_IS_PICTURE(pic)) {
				gtk_picture_set_paintable(GTK_PICTURE(pic), GDK_PAINTABLE(d->tex));
			}
		}
	}
	if (d->tex) g_object_unref(d->tex);
	g_free(d);
	return G_SOURCE_REMOVE;
}

static gpointer wp_thumb_worker(gpointer data) {
	struct wp_thumb_job *job = data;
	for (guint i = 0; i < job->paths->len; i++) {
		if (g_atomic_int_get((gint *)&job->app->wp_load_gen) != (gint)job->gen) {
			break;
		}
		const char *p = g_ptr_array_index(job->paths, i);
		const char *base = strrchr(p, '/');
		const char *fname = base ? base + 1 : p;
		GdkTexture *tex = wp_load_square_thumb(p, wp_is_video_ext(fname));
		if (tex) {
			struct wp_thumb_done *done = g_new0(struct wp_thumb_done, 1);
			done->app = job->app;
			done->gen = job->gen;
			done->idx = job->idx_offset + i;
			done->tex = tex;
			g_idle_add(wp_apply_thumb_idle, done);
		}
	}
	g_ptr_array_free(job->paths, TRUE);
	g_free(job);
	return NULL;
}

static void populate_wallpaper_grid(struct bar_app *app) {
	if (!app->wp_flow_box) return;
	wp_read_saved_active_path(app);
	wp_load_saved_dir(app);

	guint gen = (guint)g_atomic_int_add((gint *)&app->wp_load_gen, 1) + 1;

	GtkWidget *child;
	while ((child = gtk_widget_get_first_child(app->wp_flow_box)) != NULL) {
		gtk_flow_box_remove(GTK_FLOW_BOX(app->wp_flow_box), child);
	}

	if (app->wp_up_btn) {
		gtk_widget_set_sensitive(app->wp_up_btn,
			app->wp_dir && strcmp(app->wp_dir, "/") != 0);
	}

	GPtrArray *dirs = g_ptr_array_new_with_free_func(g_free);
	GPtrArray *files = g_ptr_array_new_with_free_func(g_free);
	GDir *d = g_dir_open(app->wp_dir, 0, NULL);
	if (d) {
		const char *name;
		while ((name = g_dir_read_name(d)) != NULL) {
			if (name[0] == '.') continue;
			char *full = g_build_filename(app->wp_dir, name, NULL);
			if (g_file_test(full, G_FILE_TEST_IS_DIR)) {
				g_ptr_array_add(dirs, full);
			} else if (wp_is_supported_file(name) && g_file_test(full, G_FILE_TEST_IS_REGULAR)) {
				g_ptr_array_add(files, full);
			} else {
				g_free(full);
			}
		}
		g_dir_close(d);
	}
	g_ptr_array_sort(dirs, wp_cmp_paths);
	g_ptr_array_sort(files, wp_cmp_paths);

	/* 1. Folder cards first (just like the reference design) */
	for (guint i = 0; i < dirs->len; i++) {
		const char *p = g_ptr_array_index(dirs, i);
		const char *base = strrchr(p, '/');
		const char *fname = base ? base + 1 : p;

		GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
		gtk_widget_add_css_class(card, "wp-card");
		gtk_widget_set_halign(card, GTK_ALIGN_CENTER);

		GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
		gtk_widget_set_size_request(box, 136, 136);
		gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
		gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
		gtk_widget_add_css_class(box, "wp-folder-frame");

		GtkWidget *ico = make_vector_icon_ex(app, NULL, SVG_WP_FOLDER_OUTLINE, 44, ICON_ON_SURFACE, false);
		gtk_widget_set_halign(ico, GTK_ALIGN_CENTER);
		gtk_widget_set_valign(ico, GTK_ALIGN_CENTER);
		gtk_widget_set_hexpand(ico, TRUE);
		gtk_widget_set_vexpand(ico, TRUE);
		gtk_box_append(GTK_BOX(box), ico);

		GtkWidget *lbl = gtk_label_new(fname);
		gtk_widget_add_css_class(lbl, "wp-name");
		gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl), 16);
		gtk_widget_set_halign(lbl, GTK_ALIGN_CENTER);

		gtk_box_append(GTK_BOX(card), box);
		gtk_box_append(GTK_BOX(card), lbl);

		GtkWidget *fc = gtk_flow_box_child_new();
		gtk_flow_box_child_set_child(GTK_FLOW_BOX_CHILD(fc), card);
		g_object_set_data(G_OBJECT(fc), "wp-is-dir", GINT_TO_POINTER(1));
		g_object_set_data_full(G_OBJECT(fc), "wp-path", g_strdup(p), g_free);
		g_object_set_data_full(G_OBJECT(fc), "wp-name-lower", g_utf8_strdown(fname, -1), g_free);
		gtk_flow_box_insert(GTK_FLOW_BOX(app->wp_flow_box), fc, -1);
	}
	guint dir_count = dirs->len;
	g_ptr_array_free(dirs, TRUE);

	/* 2. Image & MP4 wallpaper cards */
	for (guint i = 0; i < files->len; i++) {
		const char *p = g_ptr_array_index(files, i);
		const char *base = strrchr(p, '/');
		const char *fname = base ? base + 1 : p;
		bool is_vid = wp_is_video_ext(fname);

		GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
		gtk_widget_add_css_class(card, "wp-card");
		gtk_widget_set_halign(card, GTK_ALIGN_CENTER);
		if (app->wp_active_path && strcmp(p, app->wp_active_path) == 0) {
			gtk_widget_add_css_class(card, "wp-card-active");
		}

		GtkWidget *ov = gtk_overlay_new();
		gtk_widget_set_size_request(ov, 136, 136);
		gtk_widget_set_halign(ov, GTK_ALIGN_CENTER);
		gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
		gtk_widget_add_css_class(ov, "wp-thumb-frame");

		GtkWidget *pic = gtk_picture_new();
		gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
		gtk_widget_set_size_request(pic, 136, 136);
		gtk_overlay_set_child(GTK_OVERLAY(ov), pic);

		if (is_vid) {
			GtkWidget *badge = gtk_label_new("▶ MP4");
			gtk_widget_add_css_class(badge, "wp-mp4-badge");
			gtk_widget_set_halign(badge, GTK_ALIGN_END);
			gtk_widget_set_valign(badge, GTK_ALIGN_START);
			gtk_overlay_add_overlay(GTK_OVERLAY(ov), badge);
		}

		GtkWidget *lbl = gtk_label_new(fname);
		gtk_widget_add_css_class(lbl, "wp-name");
		gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
		gtk_label_set_max_width_chars(GTK_LABEL(lbl), 16);
		gtk_widget_set_halign(lbl, GTK_ALIGN_CENTER);

		gtk_box_append(GTK_BOX(card), ov);
		gtk_box_append(GTK_BOX(card), lbl);

		GtkWidget *fc = gtk_flow_box_child_new();
		gtk_flow_box_child_set_child(GTK_FLOW_BOX_CHILD(fc), card);
		g_object_set_data(G_OBJECT(fc), "wp-is-dir", GINT_TO_POINTER(0));
		g_object_set_data(G_OBJECT(fc), "wp-pic", pic);
		g_object_set_data_full(G_OBJECT(fc), "wp-path", g_strdup(p), g_free);
		g_object_set_data_full(G_OBJECT(fc), "wp-name-lower", g_utf8_strdown(fname, -1), g_free);
		gtk_flow_box_insert(GTK_FLOW_BOX(app->wp_flow_box), fc, -1);
	}

	if (files->len == 0) {
		g_ptr_array_free(files, TRUE);
	} else {
		struct wp_thumb_job *job = g_new0(struct wp_thumb_job, 1);
		job->app = app;
		job->gen = gen;
		job->idx_offset = dir_count;
		job->paths = files;
		GThread *th = g_thread_new("wp-thumbs", wp_thumb_worker, job);
		if (th) g_thread_unref(th);
	}
	app->wp_loaded = true;
}

static GtkWidget *build_wallpaper_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_add_css_class(page, "wp-page");
	gtk_widget_set_hexpand(page, TRUE);
	gtk_widget_set_vexpand(page, TRUE);

	GtkWidget *search_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_add_css_class(search_bar, "wp-search-bar");

	app->wp_up_btn = gtk_button_new_with_label("←");
	gtk_widget_add_css_class(app->wp_up_btn, "wp-browse-btn");
	gtk_widget_set_tooltip_text(app->wp_up_btn, TR("返回上一级目录", "Parent folder"));
	g_signal_connect(app->wp_up_btn, "clicked", G_CALLBACK(on_wp_up_clicked), app);

	GtkWidget *title_lbl = gtk_label_new("Wallpaper");
	gtk_widget_add_css_class(title_lbl, "wp-search-title");

	app->wp_search_entry = gtk_entry_new();
	gtk_widget_set_hexpand(app->wp_search_entry, TRUE);
	gtk_widget_add_css_class(app->wp_search_entry, "wp-search-entry");
	gtk_entry_set_placeholder_text(GTK_ENTRY(app->wp_search_entry), "Search Wallpapers...");
	g_signal_connect(app->wp_search_entry, "changed", G_CALLBACK(on_wp_search_changed), app);
	g_signal_connect(app->wp_search_entry, "activate", G_CALLBACK(on_wp_search_activate), app);

	GtkWidget *home_btn = gtk_button_new_with_label("⌂");
	gtk_widget_add_css_class(home_btn, "wp-browse-btn");
	gtk_widget_set_tooltip_text(home_btn, TR("主目录", "Home folder"));
	g_signal_connect(home_btn, "clicked", G_CALLBACK(on_wp_home_clicked), app);

	GtkWidget *refresh_btn = gtk_button_new_with_label("↻");
	gtk_widget_add_css_class(refresh_btn, "wp-browse-btn");
	gtk_widget_set_tooltip_text(refresh_btn, TR("刷新当前目录", "Refresh folder"));
	g_signal_connect(refresh_btn, "clicked", G_CALLBACK(on_wp_refresh_clicked), app);

	gtk_box_append(GTK_BOX(search_bar), app->wp_up_btn);
	gtk_box_append(GTK_BOX(search_bar), title_lbl);
	gtk_box_append(GTK_BOX(search_bar), app->wp_search_entry);
	gtk_box_append(GTK_BOX(search_bar), home_btn);
	gtk_box_append(GTK_BOX(search_bar), refresh_btn);

	app->wp_flow_box = gtk_flow_box_new();
	gtk_widget_add_css_class(app->wp_flow_box, "wp-grid");
	gtk_widget_set_valign(app->wp_flow_box, GTK_ALIGN_START);
	gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->wp_flow_box), 4);
	gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->wp_flow_box), 4);
	gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app->wp_flow_box), TRUE);
	gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->wp_flow_box), 10);
	gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->wp_flow_box), 12);
	gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->wp_flow_box), GTK_SELECTION_NONE);
	gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(app->wp_flow_box), TRUE);
	gtk_flow_box_set_filter_func(GTK_FLOW_BOX(app->wp_flow_box), wp_filter_func, app, NULL);
	g_signal_connect(app->wp_flow_box, "child-activated", G_CALLBACK(on_wp_child_activated), app);

	GtkWidget *scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
		GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->wp_flow_box);

	gtk_box_append(GTK_BOX(page), search_bar);
	gtk_box_append(GTK_BOX(page), scroll);
	return page;
}

static GtkWidget *build_launcher_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);

	GtkWidget *search_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_add_css_class(search_wrap, "di-search-wrap");
	GtkWidget *search_ico = make_vector_icon(app, app->h_search, NULL, 14, ICON_ON_SURFACE_VAR);

	app->search_entry = gtk_entry_new();
	gtk_widget_set_hexpand(app->search_entry, TRUE);
	gtk_widget_add_css_class(app->search_entry, "di-search");
	gtk_entry_set_placeholder_text(GTK_ENTRY(app->search_entry), "Search…");
	g_signal_connect(app->search_entry, "changed", G_CALLBACK(on_search_changed), app);
	g_signal_connect(app->search_entry, "activate", G_CALLBACK(on_search_activate), app);
	gtk_box_append(GTK_BOX(search_wrap), search_ico);
	gtk_box_append(GTK_BOX(search_wrap), app->search_entry);

	GtkWidget *cat_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	const char *cat_labels[4] = {
		TR("⊞ 全部", "⊞ All"),
		TR(">_ 开发", ">_ Dev"),
		TR("◎ 影音", "◎ Media"),
		TR("⚙ 工具", "⚙ Tools")
	};
	const char *cat_keys[4] = {"", "dev", "net", "util"};
	for (int i = 0; i < 4; i++) {
		GtkWidget *cb = gtk_button_new_with_label(cat_labels[i]);
		gtk_widget_add_css_class(cb, "di-chip");
		if (i == 0) gtk_widget_add_css_class(cb, "di-chip-active");
		g_object_set_data(G_OBJECT(cb), "cat-key", (gpointer)cat_keys[i]);
		g_signal_connect(cb, "clicked", G_CALLBACK(on_cat_chip_clicked), app);
		app->cat_btns[i] = cb;
		gtk_box_append(GTK_BOX(cat_row), cb);
	}

	app->running_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_visible(app->running_box, FALSE);

	app->running_scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app->running_scroll),
		GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
	gtk_scrolled_window_set_propagate_natural_width(
		GTK_SCROLLED_WINDOW(app->running_scroll), FALSE);
	gtk_scrolled_window_set_propagate_natural_height(
		GTK_SCROLLED_WINDOW(app->running_scroll), TRUE);
	gtk_widget_set_hexpand(app->running_scroll, TRUE);
	gtk_widget_set_size_request(app->running_scroll, 0, -1);
	gtk_widget_set_visible(app->running_scroll, FALSE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(app->running_scroll), app->running_box);

	app->flow_box = gtk_flow_box_new();
	gtk_widget_set_valign(app->flow_box, GTK_ALIGN_START);
	gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->flow_box), 1);
	gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(app->flow_box), 1);
	gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->flow_box), 0);
	gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->flow_box), 2);
	gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app->flow_box), FALSE);
	gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->flow_box), GTK_SELECTION_SINGLE);
	gtk_flow_box_set_filter_func(GTK_FLOW_BOX(app->flow_box), launcher_filter_func, app, NULL);
	g_signal_connect(app->flow_box, "child-activated", G_CALLBACK(on_flow_child_activated), app);
	populate_launcher_apps(app);

	GtkWidget *scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
		GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->flow_box);

	gtk_widget_set_visible(cat_row, FALSE);
	gtk_box_append(GTK_BOX(page), search_wrap);
	gtk_box_append(GTK_BOX(page), cat_row);
	gtk_box_append(GTK_BOX(page), app->running_scroll);
	gtk_box_append(GTK_BOX(page), scroll);
	return page;
}

static void on_wifi_rescan_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	refresh_network_bt_page(user_data, true);
}

static GtkWidget *build_connect_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);

	app->conn_sub_stack = gtk_stack_new();
	gtk_stack_set_transition_type(GTK_STACK(app->conn_sub_stack),
		GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
	gtk_stack_set_transition_duration(GTK_STACK(app->conn_sub_stack), 180);
	gtk_widget_set_vexpand(app->conn_sub_stack, TRUE);

	/* Network Tab: Wired Ethernet + Wi-Fi separated */
	GtkWidget *wtab = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

	GtkWidget *eth_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(eth_card, "di-tonal-card");
	GtkWidget *etxt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_hexpand(etxt, TRUE);
	gtk_widget_set_valign(etxt, GTK_ALIGN_CENTER);
	GtkWidget *eth_hdr = gtk_label_new(TR("有线网口", "Ethernet"));
	gtk_widget_set_halign(eth_hdr, GTK_ALIGN_START);
	gtk_widget_add_css_class(eth_hdr, "di-subtitle");
	GtkWidget *eth_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	app->net_status_lbl = gtk_label_new("--");
	gtk_widget_set_halign(app->net_status_lbl, GTK_ALIGN_START);
	gtk_label_set_ellipsize(GTK_LABEL(app->net_status_lbl), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(app->net_status_lbl, "di-title");
	app->net_detail_lbl = gtk_label_new("--");
	gtk_widget_set_halign(app->net_detail_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->net_detail_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(eth_row), app->net_status_lbl);
	gtk_box_append(GTK_BOX(eth_row), app->net_detail_lbl);
	gtk_box_append(GTK_BOX(etxt), eth_hdr);
	gtk_box_append(GTK_BOX(etxt), eth_row);
	gtk_box_append(GTK_BOX(eth_card), etxt);

	GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(hero, "di-tonal-card");

	GtkWidget *wbadge = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(wbadge, "di-badge-circle");
	gtk_widget_set_halign(wbadge, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(wbadge, GTK_ALIGN_CENTER);
	GtkWidget *wico = make_vector_icon(app, app->h_wifi, NULL, 18, ICON_ON_PRIMARY_CONT);
	gtk_widget_set_hexpand(wico, TRUE);
	gtk_box_append(GTK_BOX(wbadge), wico);

	GtkWidget *wtxt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_hexpand(wtxt, TRUE);
	gtk_widget_set_valign(wtxt, GTK_ALIGN_CENTER);
	GtkWidget *wtitle = gtk_label_new("Wi-Fi");
	gtk_widget_set_halign(wtitle, GTK_ALIGN_START);
	gtk_widget_add_css_class(wtitle, "di-title");
	app->net_wifi_detail_lbl = gtk_label_new("--");
	gtk_widget_set_halign(app->net_wifi_detail_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->net_wifi_detail_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(wtxt), wtitle);
	gtk_box_append(GTK_BOX(wtxt), app->net_wifi_detail_lbl);

	GtkWidget *scan_btn = gtk_button_new();
	gtk_widget_add_css_class(scan_btn, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(scan_btn),
		make_vector_icon(app, NULL, SVG_REFRESH, 15, ICON_ON_SURFACE));
	g_signal_connect(scan_btn, "clicked", G_CALLBACK(on_wifi_rescan_clicked), app);

	app->net_wifi_sw = gtk_switch_new();
	gtk_widget_set_valign(app->net_wifi_sw, GTK_ALIGN_CENTER);
	g_signal_connect(app->net_wifi_sw, "notify::active", G_CALLBACK(on_wifi_switch_toggled), app);

	gtk_box_append(GTK_BOX(hero), wbadge);
	gtk_box_append(GTK_BOX(hero), wtxt);
	gtk_box_append(GTK_BOX(hero), scan_btn);
	gtk_box_append(GTK_BOX(hero), app->net_wifi_sw);

	app->net_wifi_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	GtkWidget *wscroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(wscroll, TRUE);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(wscroll),
		GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(wscroll), app->net_wifi_list);

	app->net_wifi_status_lbl = gtk_label_new("");
	gtk_widget_set_halign(app->net_wifi_status_lbl, GTK_ALIGN_START);
	gtk_label_set_ellipsize(GTK_LABEL(app->net_wifi_status_lbl), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(app->net_wifi_status_lbl, "di-subtitle");
	gtk_widget_set_margin_start(app->net_wifi_status_lbl, 4);
	gtk_widget_set_visible(app->net_wifi_status_lbl, FALSE);

	app->net_wifi_pw_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_widget_add_css_class(app->net_wifi_pw_box, "di-tonal-card");
	gtk_widget_set_visible(app->net_wifi_pw_box, FALSE);

	GtkWidget *pw_head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	app->net_wifi_pw_title = gtk_label_new("");
	gtk_widget_set_hexpand(app->net_wifi_pw_title, TRUE);
	gtk_widget_set_halign(app->net_wifi_pw_title, GTK_ALIGN_START);
	gtk_label_set_ellipsize(GTK_LABEL(app->net_wifi_pw_title), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(app->net_wifi_pw_title, "di-subtitle");

	GtkWidget *pw_cancel = gtk_button_new_with_label("✕");
	gtk_widget_add_css_class(pw_cancel, "di-chip");
	gtk_widget_set_cursor_from_name(pw_cancel, "pointer");
	g_signal_connect(pw_cancel, "clicked", G_CALLBACK(on_wifi_pw_cancel), app);
	gtk_box_append(GTK_BOX(pw_head), app->net_wifi_pw_title);
	gtk_box_append(GTK_BOX(pw_head), pw_cancel);

	GtkWidget *pw_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *pw_wrap = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_set_hexpand(pw_wrap, TRUE);
	gtk_widget_add_css_class(pw_wrap, "di-search-wrap");

	app->net_wifi_pw_entry = gtk_entry_new();
	gtk_widget_set_hexpand(app->net_wifi_pw_entry, TRUE);
	gtk_widget_add_css_class(app->net_wifi_pw_entry, "di-search");
	gtk_entry_set_visibility(GTK_ENTRY(app->net_wifi_pw_entry), FALSE);
	gtk_entry_set_invisible_char(GTK_ENTRY(app->net_wifi_pw_entry), 0x2022);
	gtk_entry_set_placeholder_text(GTK_ENTRY(app->net_wifi_pw_entry),
		TR("输入 Wi-Fi 密码…", "Wi-Fi password…"));
	g_signal_connect(app->net_wifi_pw_entry, "activate", G_CALLBACK(on_wifi_pw_submit), app);
	gtk_box_append(GTK_BOX(pw_wrap), app->net_wifi_pw_entry);

	app->net_wifi_pw_btn = gtk_button_new_with_label(TR("连接", "Join"));
	gtk_widget_add_css_class(app->net_wifi_pw_btn, "di-chip");
	gtk_widget_add_css_class(app->net_wifi_pw_btn, "di-chip-active");
	gtk_widget_set_cursor_from_name(app->net_wifi_pw_btn, "pointer");
	g_signal_connect(app->net_wifi_pw_btn, "clicked", G_CALLBACK(on_wifi_pw_submit), app);

	gtk_box_append(GTK_BOX(pw_row), pw_wrap);
	gtk_box_append(GTK_BOX(pw_row), app->net_wifi_pw_btn);
	gtk_box_append(GTK_BOX(app->net_wifi_pw_box), pw_head);
	gtk_box_append(GTK_BOX(app->net_wifi_pw_box), pw_row);

	gtk_box_append(GTK_BOX(wtab), eth_card);
	gtk_box_append(GTK_BOX(wtab), hero);
	gtk_box_append(GTK_BOX(wtab), app->net_wifi_status_lbl);
	gtk_box_append(GTK_BOX(wtab), app->net_wifi_pw_box);
	gtk_box_append(GTK_BOX(wtab), wscroll);

	/* Bluetooth Tab */
	GtkWidget *btab = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	GtkWidget *bhero = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(bhero, "di-tonal-card");
	GtkWidget *bbadge = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(bbadge, "di-badge-circle");
	gtk_widget_set_valign(bbadge, GTK_ALIGN_CENTER);
	GtkWidget *bico = make_vector_icon(app, app->h_bt, NULL, 16, ICON_ON_PRIMARY_CONT);
	gtk_widget_set_hexpand(bico, TRUE);
	gtk_box_append(GTK_BOX(bbadge), bico);

	GtkWidget *btxt = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_hexpand(btxt, TRUE);
	GtkWidget *blbl = gtk_label_new(TR("蓝牙", "Bluetooth"));
	gtk_widget_set_halign(blbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(blbl, "di-title");
	app->bt_detail_lbl = gtk_label_new("--");
	gtk_widget_set_halign(app->bt_detail_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->bt_detail_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(btxt), blbl);
	gtk_box_append(GTK_BOX(btxt), app->bt_detail_lbl);

	GtkWidget *bt_scan_btn = gtk_button_new();
	gtk_widget_add_css_class(bt_scan_btn, "di-icon-btn");
	gtk_widget_set_cursor_from_name(bt_scan_btn, "pointer");
	gtk_button_set_child(GTK_BUTTON(bt_scan_btn),
		make_vector_icon(app, NULL, SVG_REFRESH, 15, ICON_ON_SURFACE));
	g_signal_connect(bt_scan_btn, "clicked", G_CALLBACK(on_bt_scan_clicked), app);

	app->bt_sw = gtk_switch_new();
	gtk_widget_set_valign(app->bt_sw, GTK_ALIGN_CENTER);
	g_signal_connect(app->bt_sw, "notify::active", G_CALLBACK(on_bt_switch_toggled), app);
	gtk_box_append(GTK_BOX(bhero), bbadge);
	gtk_box_append(GTK_BOX(bhero), btxt);
	gtk_box_append(GTK_BOX(bhero), bt_scan_btn);
	gtk_box_append(GTK_BOX(bhero), app->bt_sw);

	app->bt_status_lbl = gtk_label_new("");
	gtk_widget_set_halign(app->bt_status_lbl, GTK_ALIGN_START);
	gtk_label_set_ellipsize(GTK_LABEL(app->bt_status_lbl), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(app->bt_status_lbl, "di-subtitle");
	gtk_widget_set_margin_start(app->bt_status_lbl, 4);
	gtk_widget_set_visible(app->bt_status_lbl, FALSE);

	app->bt_list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	GtkWidget *bscroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(bscroll, TRUE);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(bscroll),
		GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(bscroll), app->bt_list);
	gtk_box_append(GTK_BOX(btab), bhero);
	gtk_box_append(GTK_BOX(btab), app->bt_status_lbl);
	gtk_box_append(GTK_BOX(btab), bscroll);

	gtk_stack_add_named(GTK_STACK(app->conn_sub_stack), wtab, "wifi");
	gtk_stack_add_named(GTK_STACK(app->conn_sub_stack), btab, "bt");

	/* Bottom Material You Segmented Pill Switcher (like screenshot 3!) */
	GtkWidget *seg_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_set_homogeneous(GTK_BOX(seg_row), TRUE);
	app->conn_seg_wifi = gtk_button_new_with_label("Wi-Fi");
	app->conn_seg_bt = gtk_button_new_with_label(TR("蓝牙", "Bluetooth"));
	gtk_widget_add_css_class(app->conn_seg_wifi, "di-chip");
	gtk_widget_add_css_class(app->conn_seg_wifi, "di-chip-active");
	gtk_widget_add_css_class(app->conn_seg_bt, "di-chip");
	g_signal_connect(app->conn_seg_wifi, "clicked", G_CALLBACK(on_conn_seg_wifi_clicked), app);
	g_signal_connect(app->conn_seg_bt, "clicked", G_CALLBACK(on_conn_seg_bt_clicked), app);
	gtk_box_append(GTK_BOX(seg_row), app->conn_seg_wifi);
	gtk_box_append(GTK_BOX(seg_row), app->conn_seg_bt);

	gtk_box_append(GTK_BOX(page), app->conn_sub_stack);
	gtk_box_append(GTK_BOX(page), seg_row);
	return page;
}

static GtkWidget *build_audio_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);

	GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_add_css_class(hero, "di-tonal-card");

	GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	app->audio_pct_lbl = gtk_label_new("--%");
	gtk_widget_set_hexpand(app->audio_pct_lbl, TRUE);
	gtk_widget_set_halign(app->audio_pct_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->audio_pct_lbl, "di-hero-num");

	app->audio_mute_btn = gtk_button_new();
	gtk_widget_add_css_class(app->audio_mute_btn, "di-icon-btn");
	app->audio_mute_img = make_vector_icon(app, NULL, NULL, 15, ICON_VOL_MUTE);
	gtk_button_set_child(GTK_BUTTON(app->audio_mute_btn), app->audio_mute_img);
	g_signal_connect(app->audio_mute_btn, "clicked", G_CALLBACK(on_audio_mute_clicked), app);

	app->audio_mic_btn = gtk_button_new();
	gtk_widget_add_css_class(app->audio_mic_btn, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(app->audio_mic_btn),
		make_vector_icon(app, NULL, SVG_MIC, 15, ICON_ON_SURFACE));
	g_signal_connect(app->audio_mic_btn, "clicked", G_CALLBACK(on_audio_mic_clicked), app);

	gtk_box_append(GTK_BOX(top), app->audio_pct_lbl);
	gtk_box_append(GTK_BOX(top), app->audio_mute_btn);
	gtk_box_append(GTK_BOX(top), app->audio_mic_btn);

	app->audio_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 150.0, 1.0);
	gtk_scale_set_draw_value(GTK_SCALE(app->audio_scale), FALSE);
	g_signal_connect(app->audio_scale, "value-changed", G_CALLBACK(on_audio_scale_changed), app);

	gtk_box_append(GTK_BOX(hero), top);
	gtk_box_append(GTK_BOX(hero), app->audio_scale);

	app->audio_sinks_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_add_css_class(app->audio_sinks_box, "di-seg-wrap");
	gtk_widget_set_hexpand(app->audio_sinks_box, TRUE);

	gtk_box_append(GTK_BOX(page), hero);
	gtk_box_append(GTK_BOX(page), app->audio_sinks_box);
	return page;
}

static GtkWidget *build_media_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);

	GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	app->media_disc_isl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(app->media_disc_isl, "di-badge-circle");
	gtk_widget_set_valign(app->media_disc_isl, GTK_ALIGN_CENTER);
	GtkWidget *mico = make_vector_icon(app, NULL, SVG_MUSIC, 18, ICON_ON_PRIMARY_CONT);
	gtk_widget_set_hexpand(mico, TRUE);
	gtk_box_append(GTK_BOX(app->media_disc_isl), mico);

	app->media_cover_isl = gtk_image_new();
	gtk_image_set_pixel_size(GTK_IMAGE(app->media_cover_isl), 54);
	gtk_widget_set_size_request(app->media_cover_isl, 54, 54);
	gtk_widget_set_halign(app->media_cover_isl, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(app->media_cover_isl, GTK_ALIGN_CENTER);
	gtk_widget_set_hexpand(app->media_cover_isl, FALSE);
	gtk_widget_set_vexpand(app->media_cover_isl, FALSE);
	gtk_widget_set_overflow(app->media_cover_isl, GTK_OVERFLOW_HIDDEN);
	gtk_widget_add_css_class(app->media_cover_isl, "media-cover-isl");
	gtk_widget_set_visible(app->media_cover_isl, FALSE);

	GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_hexpand(tcol, TRUE);
	gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
	app->media_title_lbl = gtk_label_new(TR("暂无播放", "Nothing playing"));
	gtk_widget_set_halign(app->media_title_lbl, GTK_ALIGN_START);
	gtk_label_set_ellipsize(GTK_LABEL(app->media_title_lbl), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(app->media_title_lbl, "di-title");
	app->media_sub_lbl = gtk_label_new("MPRIS");
	gtk_widget_set_halign(app->media_sub_lbl, GTK_ALIGN_START);
	gtk_label_set_ellipsize(GTK_LABEL(app->media_sub_lbl), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(app->media_sub_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(tcol), app->media_title_lbl);
	gtk_box_append(GTK_BOX(tcol), app->media_sub_lbl);

	gtk_box_append(GTK_BOX(top), app->media_disc_isl);
	gtk_box_append(GTK_BOX(top), app->media_cover_isl);
	gtk_box_append(GTK_BOX(top), tcol);

	app->media_eq_area = gtk_drawing_area_new();
	gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->media_eq_area), 30);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->media_eq_area),
		on_media_eq_draw, app, NULL);

	GtkWidget *ctrl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_widget_set_halign(ctrl, GTK_ALIGN_CENTER);
	GtkWidget *prev = gtk_button_new();
	gtk_widget_add_css_class(prev, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(prev),
		make_vector_icon(app, NULL, SVG_PREV, 16, ICON_ON_SURFACE));
	g_signal_connect(prev, "clicked", G_CALLBACK(on_media_prev_clicked), app);

	GtkWidget *pp = gtk_button_new();
	gtk_widget_add_css_class(pp, "di-fab");
	app->media_play_img = make_vector_icon(app, NULL, NULL, 18, ICON_MEDIA_PLAY);
	gtk_button_set_child(GTK_BUTTON(pp), app->media_play_img);
	g_signal_connect(pp, "clicked", G_CALLBACK(on_media_playpause_clicked), app);

	GtkWidget *next = gtk_button_new();
	gtk_widget_add_css_class(next, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(next),
		make_vector_icon(app, NULL, SVG_NEXT, 16, ICON_ON_SURFACE));
	g_signal_connect(next, "clicked", G_CALLBACK(on_media_next_clicked), app);

	gtk_box_append(GTK_BOX(ctrl), prev);
	gtk_box_append(GTK_BOX(ctrl), pp);
	gtk_box_append(GTK_BOX(ctrl), next);

	gtk_box_append(GTK_BOX(page), top);
	gtk_box_append(GTK_BOX(page), app->media_eq_area);
	gtk_box_append(GTK_BOX(page), ctrl);
	return page;
}

static gboolean on_block_scroll(GtkEventControllerScroll *ctrl,
		double dx, double dy, gpointer data) {
	(void)ctrl; (void)dx; (void)dy; (void)data;
	return TRUE;
}

static void disable_scroll_controllers(GtkWidget *w) {
	GListModel *ctrls = gtk_widget_observe_controllers(w);
	if (ctrls) {
		guint n = g_list_model_get_n_items(ctrls);
		for (guint i = 0; i < n; i++) {
			gpointer item = g_list_model_get_item(ctrls, i);
			if (GTK_IS_EVENT_CONTROLLER_SCROLL(item)) {
				gtk_event_controller_set_propagation_phase(
					GTK_EVENT_CONTROLLER(item), GTK_PHASE_NONE);
			}
			g_object_unref(item);
		}
		g_object_unref(ctrls);
	}
	for (GtkWidget *c = gtk_widget_get_first_child(w); c;
			c = gtk_widget_get_next_sibling(c)) {
		disable_scroll_controllers(c);
	}
}

static GtkWidget *build_clock_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);

	GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *tcol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
	gtk_widget_set_hexpand(tcol, TRUE);
	app->clock_hero_lbl = gtk_label_new("00:00:00");
	gtk_widget_set_halign(app->clock_hero_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->clock_hero_lbl, "di-hero-num");
	app->clock_date_lbl = gtk_label_new("--");
	gtk_widget_set_halign(app->clock_date_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->clock_date_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(tcol), app->clock_hero_lbl);
	gtk_box_append(GTK_BOX(tcol), app->clock_date_lbl);

	GtkWidget *sec_btn = gtk_button_new_with_label(":ss");
	gtk_widget_add_css_class(sec_btn, "di-chip");
	gtk_widget_set_valign(sec_btn, GTK_ALIGN_CENTER);
	g_signal_connect(sec_btn, "clicked", G_CALLBACK(on_clock_sec_toggle_clicked), app);

	GtkWidget *cal_btn = gtk_button_new();
	gtk_widget_add_css_class(cal_btn, "di-icon-btn");
	gtk_widget_set_valign(cal_btn, GTK_ALIGN_CENTER);
	gtk_button_set_child(GTK_BUTTON(cal_btn),
		make_vector_icon(app, NULL, SVG_CAL, 15, ICON_ON_SURFACE));
	g_signal_connect(cal_btn, "clicked", G_CALLBACK(on_clock_flip_cal_clicked), app);

	gtk_box_append(GTK_BOX(hdr), tcol);
	gtk_box_append(GTK_BOX(hdr), sec_btn);
	gtk_box_append(GTK_BOX(hdr), cal_btn);

	app->clock_sub_stack = gtk_stack_new();
	gtk_stack_set_vhomogeneous(GTK_STACK(app->clock_sub_stack), FALSE);
	gtk_stack_set_transition_type(GTK_STACK(app->clock_sub_stack),
		GTK_STACK_TRANSITION_TYPE_CROSSFADE);
	gtk_stack_set_transition_duration(GTK_STACK(app->clock_sub_stack), 180);
	gtk_widget_set_vexpand(app->clock_sub_stack, TRUE);

	app->clock_tank_area = gtk_drawing_area_new();
	gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->clock_tank_area), 170);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->clock_tank_area),
		on_clock_tank_draw, app, NULL);

	GtkWidget *cal = gtk_calendar_new();
	gtk_widget_add_css_class(cal, "di-tonal-card");
	disable_scroll_controllers(cal);
	GtkEventController *cal_scroll = gtk_event_controller_scroll_new(
		GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
	gtk_event_controller_set_propagation_phase(cal_scroll, GTK_PHASE_CAPTURE);
	g_signal_connect(cal_scroll, "scroll", G_CALLBACK(on_block_scroll), NULL);
	gtk_widget_add_controller(cal, cal_scroll);

	gtk_stack_add_named(GTK_STACK(app->clock_sub_stack), app->clock_tank_area, "tanks");
	gtk_stack_add_named(GTK_STACK(app->clock_sub_stack), cal, "cal");

	gtk_box_append(GTK_BOX(page), hdr);
	gtk_box_append(GTK_BOX(page), app->clock_sub_stack);
	return page;
}

static const char *SVG_LOCK =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='currentColor' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='5' y='11' width='14' height='10' rx='2'/>"
	"<path d='M8 11V7a4 4 0 0 1 8 0v4'/></svg>";

static void on_power_action_clicked(GtkButton *btn, gpointer user_data) {
	struct bar_app *app = user_data;
	int act = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(btn), "pwr-act"));
	hide_island(app);
	if (act == 1) {
		ipc_send(app, "LOCK_SCREEN\n");
	} else if (act == 2) {
		ipc_send(app, "QUIT\n");
	} else if (act == 3) {
		ipc_send(app, "LOCK_SCREEN\n");
		const char *const argv[] = {"systemctl", "suspend", NULL};
		run_fire_and_forget(argv);
	} else if (act == 4) {
		const char *const argv[] = {"systemctl", "reboot", NULL};
		run_fire_and_forget(argv);
	} else if (act == 5) {
		const char *const argv[] = {"systemctl", "poweroff", NULL};
		run_fire_and_forget(argv);
	}
}

static GtkWidget *build_power_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);
	gtk_box_set_homogeneous(GTK_BOX(page), TRUE);

	const char *icons[5] = {"🔒", "↪", "⏸", "↻", "⏻"};
	const char *labels[5] = {
		TR("锁定", "Lock"),
		TR("注销", "Logout"),
		TR("锁定并挂起", "Suspend"),
		TR("重启", "Reboot"),
		TR("关机", "Poweroff")
	};
	for (int i = 0; i < 5; i++) {
		GtkWidget *btn = gtk_button_new();
		gtk_widget_add_css_class(btn, (i == 4) ? "pwr-danger" : "pwr-card");
		gtk_widget_set_focus_on_click(btn, FALSE);
		g_object_set_data(G_OBJECT(btn), "pwr-act", GINT_TO_POINTER(i + 1));
		g_signal_connect(btn, "clicked", G_CALLBACK(on_power_action_clicked), app);

		GtkWidget *ov = gtk_overlay_new();
		GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
		gtk_widget_set_halign(vbox, GTK_ALIGN_CENTER);
		gtk_widget_set_valign(vbox, GTK_ALIGN_CENTER);
		GtkWidget *ilbl = (i == 0)
			? make_vector_icon(app, NULL, SVG_LOCK, 20, ICON_ON_SURFACE)
			: gtk_label_new(icons[i]);
		if (i != 0) gtk_widget_add_css_class(ilbl, "pwr-ico");
		GtkWidget *tlbl = gtk_label_new(labels[i]);
		gtk_widget_add_css_class(tlbl, "pwr-lbl");
		gtk_box_append(GTK_BOX(vbox), ilbl);
		gtk_box_append(GTK_BOX(vbox), tlbl);
		gtk_overlay_set_child(GTK_OVERLAY(ov), vbox);

		char nbuf[4];
		snprintf(nbuf, sizeof(nbuf), "%d", i + 1);
		GtkWidget *badge = gtk_label_new(nbuf);
		gtk_widget_add_css_class(badge, "pwr-badge");
		gtk_widget_set_halign(badge, GTK_ALIGN_END);
		gtk_widget_set_valign(badge, GTK_ALIGN_START);
		gtk_overlay_add_overlay(GTK_OVERLAY(ov), badge);

		gtk_button_set_child(GTK_BUTTON(btn), ov);
		gtk_box_append(GTK_BOX(page), btn);
	}
	return page;
}

static void on_home_apps_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	show_island(user_data, ISLAND_LAUNCHER, NULL);
}

static void on_home_theme_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	app->is_light_theme = !app->is_light_theme;
	start_theme_transition(app, false);
}

static void on_home_lock_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	hide_island(app);
	ipc_send(app, "LOCK_SCREEN\n");
}

static void on_home_chart_draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	const struct m3_palette *m = &app->m3;
	cairo_rounded_rect(cr, 0, 0, (double)w, (double)h, 14.0);
	cairo_set_source_rgb(cr, m->surface_container[0], m->surface_container[1], m->surface_container[2]);
	cairo_fill(cr);

	int n = app->hist_count;
	if (n < 2) return;
	const double pad = 12.0;
	double cw = (double)w - 2.0 * pad;
	double ch = (double)h - 2.0 * pad;

	cairo_new_sub_path(cr);
	for (int i = 0; i < n; i++) {
		double px = pad + ((double)i / 35.0) * cw;
		double py = pad + ch * (1.0 - clamp_d(app->ram_hist[i] / 100.0, 0.0, 1.0));
		if (i == 0) cairo_move_to(cr, px, py);
		else cairo_line_to(cr, px, py);
	}
	cairo_set_source_rgba(cr, m->tertiary[0], m->tertiary[1], m->tertiary[2], 0.85);
	cairo_set_line_width(cr, 2.0);
	cairo_stroke(cr);

	cairo_new_sub_path(cr);
	for (int i = 0; i < n; i++) {
		double px = pad + ((double)i / 35.0) * cw;
		double py = pad + ch * (1.0 - clamp_d(app->cpu_hist[i] / 100.0, 0.0, 1.0));
		if (i == 0) cairo_move_to(cr, px, py);
		else cairo_line_to(cr, px, py);
	}
	cairo_set_source_rgba(cr, m->primary[0], m->primary[1], m->primary[2], 0.95);
	cairo_set_line_width(cr, 2.4);
	cairo_stroke(cr);
}

static GtkWidget *build_home_page(struct bar_app *app) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_add_css_class(page, "di-page");
	gtk_widget_set_hexpand(page, TRUE);

	GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(hdr, "di-tonal-card");
	GtkWidget *ucol = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_hexpand(ucol, TRUE);
	char uh[128];
	snprintf(uh, sizeof(uh), "%s@%s", g_get_user_name(), g_get_host_name());
	app->home_user_lbl = gtk_label_new(uh);
	gtk_widget_set_halign(app->home_user_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->home_user_lbl, "di-title");
	app->home_uptime_lbl = gtk_label_new("--");
	gtk_widget_set_halign(app->home_uptime_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->home_uptime_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(ucol), app->home_user_lbl);
	gtk_box_append(GTK_BOX(ucol), app->home_uptime_lbl);

	GtkWidget *apps_b = gtk_button_new();
	gtk_widget_add_css_class(apps_b, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(apps_b), make_vector_icon(app, NULL, SVG_APPS, 15, ICON_ON_SURFACE));
	g_signal_connect(apps_b, "clicked", G_CALLBACK(on_home_apps_clicked), app);
	GtkWidget *thm_b = gtk_button_new_with_label("◐");
	gtk_widget_add_css_class(thm_b, "di-icon-btn");
	g_signal_connect(thm_b, "clicked", G_CALLBACK(on_home_theme_clicked), app);
	GtkWidget *lck_b = gtk_button_new();
	gtk_widget_add_css_class(lck_b, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(lck_b), make_vector_icon(app, NULL, SVG_LOCK, 15, ICON_ON_SURFACE));
	g_signal_connect(lck_b, "clicked", G_CALLBACK(on_home_lock_clicked), app);

	gtk_box_append(GTK_BOX(hdr), ucol);
	gtk_box_append(GTK_BOX(hdr), apps_b);
	gtk_box_append(GTK_BOX(hdr), thm_b);
	gtk_box_append(GTK_BOX(hdr), lck_b);

	GtkWidget *stat_hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	app->home_cpu_lbl = gtk_label_new("CPU --%");
	gtk_widget_set_hexpand(app->home_cpu_lbl, TRUE);
	gtk_widget_set_halign(app->home_cpu_lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->home_cpu_lbl, "di-subtitle");
	app->home_ram_lbl = gtk_label_new("RAM --");
	gtk_widget_set_halign(app->home_ram_lbl, GTK_ALIGN_END);
	gtk_widget_add_css_class(app->home_ram_lbl, "di-subtitle");
	gtk_box_append(GTK_BOX(stat_hdr), app->home_cpu_lbl);
	gtk_box_append(GTK_BOX(stat_hdr), app->home_ram_lbl);

	app->home_chart_area = gtk_drawing_area_new();
	gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->home_chart_area), 115);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->home_chart_area),
		on_home_chart_draw, app, NULL);

	GtkWidget *qrow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_set_homogeneous(GTK_BOX(qrow), TRUE);
	GtkWidget *qw = gtk_button_new();
	gtk_widget_add_css_class(qw, "di-chip");
	gtk_button_set_child(GTK_BUTTON(qw), make_vector_icon(app, app->h_wifi, NULL, 15, ICON_ON_SURFACE));
	g_signal_connect(qw, "clicked", G_CALLBACK(on_wifi_clicked), app);
	GtkWidget *qb = gtk_button_new();
	gtk_widget_add_css_class(qb, "di-chip");
	gtk_button_set_child(GTK_BUTTON(qb), make_vector_icon(app, app->h_bt, NULL, 15, ICON_ON_SURFACE));
	g_signal_connect(qb, "clicked", G_CALLBACK(on_bt_clicked), app);
	GtkWidget *qa = gtk_button_new();
	gtk_widget_add_css_class(qa, "di-chip");
	gtk_button_set_child(GTK_BUTTON(qa), make_vector_icon(app, app->h_vol, NULL, 15, ICON_ON_SURFACE));
	g_signal_connect(qa, "clicked", G_CALLBACK(on_vol_clicked), app);
	GtkWidget *qp = gtk_button_new();
	gtk_widget_add_css_class(qp, "di-chip");
	gtk_button_set_child(GTK_BUTTON(qp), make_vector_icon(app, app->h_power, NULL, 15, ICON_ON_SURFACE));
	g_signal_connect(qp, "clicked", G_CALLBACK(on_power_clicked), app);
	gtk_box_append(GTK_BOX(qrow), qw);
	gtk_box_append(GTK_BOX(qrow), qb);
	gtk_box_append(GTK_BOX(qrow), qa);
	gtk_box_append(GTK_BOX(qrow), qp);

	gtk_box_append(GTK_BOX(page), hdr);
	gtk_box_append(GTK_BOX(page), stat_hdr);
	gtk_box_append(GTK_BOX(page), app->home_chart_area);
	gtk_box_append(GTK_BOX(page), qrow);
	return page;
}

struct draw_pt {
	double x, y;
};

struct draw_stroke {
	GArray *pts;
	double r, g, b;
	double width;
	bool eraser;
};

static void sync_draw_widgets(struct bar_app *app) {
	if (!app->draw_win || !app->draw_card) return;
	int dx = (int)lround(app->draw_x);
	int dy = (int)lround(app->draw_y);
	int dw = (int)lround(app->draw_w);
	int dh = (int)lround(app->draw_h);
	if (dw < 20) dw = 20;
	if (dh < 40) dh = 40;

	tiny_morph_bin_set_bg(app->draw_card, app->m3.surface, 0.96);
	gtk_fixed_move(GTK_FIXED(app->draw_fixed), app->draw_card, (double)dx, (double)dy);
	double rad = app->draw_open ? 22.0 : 12.0;
	tiny_morph_bin_update(app->draw_card, dw, dh,
		app->draw_open ? 520 : 24, app->draw_open ? 440 : 96, rad, 1.0);
	if (app->draw_tab_dragging) {
		int fw = gtk_widget_get_width(app->draw_win);
		int fh = gtk_widget_get_height(app->draw_win);
		if (fw < 1280) fw = (app->out_w > 0) ? app->out_w : 1920;
		if (fh < 670) fh = (app->out_h > 0) ? app->out_h : 1080;
		update_surface_input_rect(app->draw_win, 0, 0, fw, fh);
	} else {
		update_surface_input_rect(app->draw_win, dx, dy, dw, dh);
	}
}

static gboolean on_draw_tick(GtkWidget *w, GdkFrameClock *clock, gpointer user_data) {
	(void)w;
	struct bar_app *app = user_data;
	gint64 now_us = gdk_frame_clock_get_frame_time(clock);
	gint64 nom_us = bar_nom_dt_us(app);
	gint64 dt_us = (app->draw_last_us > 0) ? (now_us - app->draw_last_us) : nom_us;
	if (dt_us <= 0 || dt_us > nom_us * 3) dt_us = nom_us;
	app->draw_last_us = now_us;
	double dt = (double)dt_us / 1000000.0;

	spring_step(&app->draw_x, &app->draw_vx, app->draw_tx, 340.0, 34.0, dt);
	spring_step(&app->draw_y, &app->draw_vy, app->draw_ty, 340.0, 34.0, dt);
	spring_step(&app->draw_w, &app->draw_vw, app->draw_tw, 340.0, 34.0, dt);
	spring_step(&app->draw_h, &app->draw_vh, app->draw_th, 340.0, 34.0, dt);
	sync_draw_widgets(app);

	bool settled = fabs(app->draw_w - app->draw_tw) < 0.5 &&
		fabs(app->draw_h - app->draw_th) < 0.5 &&
		fabs(app->draw_vw) < 3.0;
	if (settled) {
		app->draw_x = app->draw_tx;
		app->draw_y = app->draw_ty;
		app->draw_w = app->draw_tw;
		app->draw_h = app->draw_th;
		app->draw_vx = app->draw_vy = app->draw_vw = app->draw_vh = 0.0;
		app->draw_last_us = 0;
		app->draw_tick_id = 0;
		sync_draw_widgets(app);
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static const char *SVG_PEN =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='currentColor' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M12 20h9'/><path d='M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4Z'/></svg>";

static const char *SVG_WINDOWS =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='currentColor' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='3' y='7' width='13' height='13' rx='2'/>"
	"<path d='M8 7V5a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2h-2'/></svg>";

static void toggle_draw_pad(struct bar_app *app) {
	int oh = (app->out_h > 0) ? (app->out_h - 50) : 670;
	app->draw_open = !app->draw_open;
	if (app->draw_open) {
		app->draw_tx = 10.0;
		app->draw_tw = 520.0;
		app->draw_th = 440.0;
		double cy = (app->draw_anchor_y > 8.0) ? app->draw_anchor_y : ((double)oh * 0.5);
		app->draw_ty = clamp_d(cy - 220.0, 8.0, (double)oh - 448.0);
		gtk_stack_set_visible_child_name(GTK_STACK(app->draw_stack), "pad");
		poll_sys_telemetry(app);
	} else {
		app->draw_tx = 6.0;
		app->draw_tw = 24.0;
		app->draw_th = 96.0;
		double cy = (app->draw_anchor_y > 8.0) ? app->draw_anchor_y : ((double)oh * 0.5);
		app->draw_ty = clamp_d(cy - 48.0, 8.0, (double)oh - 104.0);
		gtk_stack_set_visible_child_name(GTK_STACK(app->draw_stack), "tab");
	}
	tiny_morph_bin_invalidate_cache(app->draw_card, false);
	if (app->draw_tick_id == 0 && app->draw_win) {
		GdkFrameClock *fc = gtk_widget_get_frame_clock(app->draw_win);
		app->draw_last_us = fc ? gdk_frame_clock_get_frame_time(fc) : 0;
		app->draw_tick_id = gtk_widget_add_tick_callback(app->draw_win, on_draw_tick, app, NULL);
	}
}

static void on_draw_tab_drag_begin(GtkGestureDrag *g, double x, double y, gpointer d) {
	struct bar_app *app = d;
	GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
	graphene_point_t pt = GRAPHENE_POINT_INIT((float)x, (float)y), fpt;
	if (app->draw_fixed && gtk_widget_compute_point(w, app->draw_fixed, &pt, &fpt)) {
		app->draw_tab_drag_y0 = (double)fpt.y - app->draw_y;
	} else {
		app->draw_tab_drag_y0 = y;
	}
	app->draw_tab_dragged = false;
	app->draw_tab_dragging = true;
	sync_draw_widgets(app);
	if (app->draw_win) gtk_widget_queue_draw(app->draw_win);
}

static void on_draw_tab_drag_update(GtkGestureDrag *g, double ox, double oy, gpointer d) {
	struct bar_app *app = d;
	double sx = 0, sy = 0;
	gtk_gesture_drag_get_start_point(g, &sx, &sy);
	GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
	graphene_point_t pt = GRAPHENE_POINT_INIT((float)(sx + ox), (float)(sy + oy)), fpt;
	if (!app->draw_fixed || !gtk_widget_compute_point(w, app->draw_fixed, &pt, &fpt)) return;
	double ny = (double)fpt.y - app->draw_tab_drag_y0;
	if (!app->draw_tab_dragged && fabs(ny - app->draw_y) > 4.0) {
		app->draw_tab_dragged = true;
		gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
	}
	if (!app->draw_tab_dragged) return;
	int oh = (app->out_h > 0) ? (app->out_h - 50) : 670;
	ny = clamp_d(ny, 8.0, (double)oh - app->draw_h - 8.0);
	app->draw_y = app->draw_ty = ny;
	app->draw_anchor_y = ny + app->draw_h * 0.5;
	sync_draw_widgets(app);
}

static void on_draw_tab_drag_end(GtkGestureDrag *g, double ox, double oy, gpointer d) {
	(void)g; (void)ox; (void)oy;
	struct bar_app *app = d;
	app->draw_tab_dragging = false;
	sync_draw_widgets(app);
	if (app->draw_win) gtk_widget_queue_draw(app->draw_win);
}

static void on_draw_toggle_clicked(GtkButton *btn, gpointer user_data) {
	(void)btn;
	struct bar_app *app = user_data;
	if (app->draw_tab_dragged) {
		app->draw_tab_dragged = false;
		return;
	}
	toggle_draw_pad(app);
}

static void on_draw_canvas_draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user_data) {
	(void)area;
	struct bar_app *app = user_data;
	cairo_rounded_rect(cr, 0, 0, (double)w, (double)h, 14.0);
	cairo_set_source_rgb(cr, 0.11, 0.12, 0.15);
	cairo_fill(cr);

	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.10);
	for (int gy = 14; gy < h - 8; gy += 16) {
		for (int gx = 14; gx < w - 8; gx += 16) {
			cairo_arc(cr, (double)gx, (double)gy, 1.0, 0, 2.0 * G_PI);
			cairo_fill(cr);
		}
	}

	if (!app->draw_strokes) return;
	cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
	cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
	for (guint i = 0; i < app->draw_strokes->len; i++) {
		struct draw_stroke *st = &g_array_index(app->draw_strokes, struct draw_stroke, i);
		if (!st->pts || st->pts->len == 0) continue;
		if (st->eraser) cairo_set_source_rgb(cr, 0.11, 0.12, 0.15);
		else cairo_set_source_rgb(cr, st->r, st->g, st->b);
		cairo_set_line_width(cr, st->width);
		struct draw_pt *p0 = &g_array_index(st->pts, struct draw_pt, 0);
		cairo_move_to(cr, p0->x, p0->y);
		for (guint j = 1; j < st->pts->len; j++) {
			struct draw_pt *pj = &g_array_index(st->pts, struct draw_pt, j);
			cairo_line_to(cr, pj->x, pj->y);
		}
		if (st->pts->len == 1) cairo_line_to(cr, p0->x + 0.1, p0->y + 0.1);
		cairo_stroke(cr);
	}
}

static void on_draw_drag_begin(GtkGestureDrag *g, double x, double y, gpointer user_data) {
	(void)g;
	struct bar_app *app = user_data;
	if (!app->draw_strokes) return;
	struct draw_stroke st = {
		.pts = g_array_new(FALSE, FALSE, sizeof(struct draw_pt)),
		.r = app->draw_color[0], .g = app->draw_color[1], .b = app->draw_color[2],
		.width = app->draw_eraser ? (app->draw_brush_w * 3.0) : app->draw_brush_w,
		.eraser = app->draw_eraser,
	};
	struct draw_pt pt = { x, y };
	g_array_append_val(st.pts, pt);
	g_array_append_val(app->draw_strokes, st);
	app->draw_cur_stroke = (int)app->draw_strokes->len - 1;
	gtk_widget_queue_draw(app->draw_canvas);
}

static void on_draw_drag_update(GtkGestureDrag *g, double ox, double oy, gpointer user_data) {
	(void)g;
	struct bar_app *app = user_data;
	if (!app->draw_strokes || app->draw_cur_stroke < 0 ||
			app->draw_cur_stroke >= (int)app->draw_strokes->len) return;
	struct draw_stroke *st = &g_array_index(app->draw_strokes, struct draw_stroke, app->draw_cur_stroke);
	struct draw_pt *p0 = &g_array_index(st->pts, struct draw_pt, 0);
	struct draw_pt pt = { p0->x + ox, p0->y + oy };
	g_array_append_val(st->pts, pt);
	gtk_widget_queue_draw(app->draw_canvas);
}

static void on_draw_undo(GtkButton *b, gpointer d) {
	(void)b;
	struct bar_app *app = d;
	if (app->draw_strokes && app->draw_strokes->len > 0) {
		guint idx = app->draw_strokes->len - 1;
		struct draw_stroke *st = &g_array_index(app->draw_strokes, struct draw_stroke, idx);
		if (st->pts) g_array_free(st->pts, TRUE);
		g_array_remove_index(app->draw_strokes, idx);
		gtk_widget_queue_draw(app->draw_canvas);
	}
}

static void on_draw_clear(GtkButton *b, gpointer d) {
	(void)b;
	struct bar_app *app = d;
	if (app->draw_strokes) {
		for (guint i = 0; i < app->draw_strokes->len; i++) {
			struct draw_stroke *st = &g_array_index(app->draw_strokes, struct draw_stroke, i);
			if (st->pts) g_array_free(st->pts, TRUE);
		}
		g_array_set_size(app->draw_strokes, 0);
		gtk_widget_queue_draw(app->draw_canvas);
	}
}

static void on_draw_eraser_toggle(GtkButton *b, gpointer d) {
	struct bar_app *app = d;
	app->draw_eraser = !app->draw_eraser;
	if (app->draw_eraser) gtk_widget_add_css_class(GTK_WIDGET(b), "di-chip-active");
	else gtk_widget_remove_css_class(GTK_WIDGET(b), "di-chip-active");
}

static void on_draw_color_pick(GtkButton *b, gpointer d) {
	struct bar_app *app = d;
	int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "cidx"));
	static const double cols[6][3] = {
		{0.82, 0.74, 1.00}, {0.96, 0.62, 0.72}, {0.64, 0.90, 0.78},
		{0.58, 0.87, 0.96}, {0.98, 0.80, 0.52}, {0.95, 0.96, 0.98}
	};
	if (idx >= 0 && idx < 6) {
		app->draw_color[0] = cols[idx][0];
		app->draw_color[1] = cols[idx][1];
		app->draw_color[2] = cols[idx][2];
		app->draw_eraser = false;
		if (app->draw_color_dot) gtk_widget_queue_draw(app->draw_color_dot);
	}
}

static void on_left_tab_switch(GtkButton *b, gpointer d) {
	struct bar_app *app = d;
	GtkWidget *sub = g_object_get_data(G_OBJECT(b), "sub-stack");
	const char *name = g_object_get_data(G_OBJECT(b), "tab-name");
	if (sub && name) {
		gtk_stack_set_visible_child_name(GTK_STACK(sub), name);
		if (app && app->draw_size_lbl) {
			gtk_widget_set_visible(app->draw_size_lbl, strcmp(name, "canvas") == 0);
		}
	}
}

static void draw_hsv_to_rgb(double h, double s, double v, double *r, double *g, double *b) {
	double c = v * s;
	double x = c * (1.0 - fabs(fmod(h / 60.0, 2.0) - 1.0));
	double m = v - c;
	double r1 = 0, g1 = 0, b1 = 0;
	if (h < 60) { r1 = c; g1 = x; }
	else if (h < 120) { r1 = x; g1 = c; }
	else if (h < 180) { g1 = c; b1 = x; }
	else if (h < 240) { g1 = x; b1 = c; }
	else if (h < 300) { r1 = x; b1 = c; }
	else { r1 = c; b1 = x; }
	*r = r1 + m; *g = g1 + m; *b = b1 + m;
}

static void sync_draw_color_from_hsv(struct bar_app *app) {
	draw_hsv_to_rgb(app->draw_hue, app->draw_sat, app->draw_val,
		&app->draw_color[0], &app->draw_color[1], &app->draw_color[2]);
	app->draw_eraser = false;
	if (app->draw_color_dot) gtk_widget_queue_draw(app->draw_color_dot);
	if (app->draw_sv_area) gtk_widget_queue_draw(app->draw_sv_area);
	if (app->draw_hue_area) gtk_widget_queue_draw(app->draw_hue_area);
}

static void on_draw_sv_draw(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d) {
	(void)a;
	struct bar_app *app = d;
	double hr, hg, hb;
	draw_hsv_to_rgb(app->draw_hue, 1.0, 1.0, &hr, &hg, &hb);
	cairo_rounded_rect(cr, 0, 0, (double)w, (double)h, 8.0);
	cairo_clip(cr);

	cairo_pattern_t *pg_h = cairo_pattern_create_linear(0, 0, (double)w, 0);
	cairo_pattern_add_color_stop_rgb(pg_h, 0.0, 1.0, 1.0, 1.0);
	cairo_pattern_add_color_stop_rgb(pg_h, 1.0, hr, hg, hb);
	cairo_set_source(cr, pg_h);
	cairo_paint(cr);
	cairo_pattern_destroy(pg_h);

	cairo_pattern_t *pg_v = cairo_pattern_create_linear(0, 0, 0, (double)h);
	cairo_pattern_add_color_stop_rgba(pg_v, 0.0, 0.0, 0.0, 0.0, 0.0);
	cairo_pattern_add_color_stop_rgba(pg_v, 1.0, 0.0, 0.0, 0.0, 1.0);
	cairo_set_source(cr, pg_v);
	cairo_paint(cr);
	cairo_pattern_destroy(pg_v);

	double cx = app->draw_sat * (double)w;
	double cy = (1.0 - app->draw_val) * (double)h;
	cairo_arc(cr, cx, cy, 5.0, 0, 2.0 * G_PI);
	cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
	cairo_set_line_width(cr, 2.0);
	cairo_stroke(cr);
}

static void on_draw_hue_draw(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d) {
	(void)a;
	struct bar_app *app = d;
	cairo_rounded_rect(cr, 0, 0, (double)w, (double)h, 6.0);
	cairo_clip(cr);
	cairo_pattern_t *pg = cairo_pattern_create_linear(0, 0, 0, (double)h);
	for (int i = 0; i <= 6; i++) {
		double r, g, b;
		draw_hsv_to_rgb((double)i * 60.0, 1.0, 1.0, &r, &g, &b);
		cairo_pattern_add_color_stop_rgb(pg, (double)i / 6.0, r, g, b);
	}
	cairo_set_source(cr, pg);
	cairo_paint(cr);
	cairo_pattern_destroy(pg);

	double hy = (app->draw_hue / 360.0) * (double)h;
	cairo_rectangle(cr, 0, hy - 2.0, (double)w, 4.0);
	cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
	cairo_fill(cr);
}

static void on_draw_sv_drag(GtkGestureDrag *g, double ox, double oy, gpointer d) {
	struct bar_app *app = d;
	double sx, sy;
	gtk_gesture_drag_get_start_point(g, &sx, &sy);
	int w = gtk_widget_get_width(app->draw_sv_area);
	int h = gtk_widget_get_height(app->draw_sv_area);
	if (w > 1 && h > 1) {
		app->draw_sat = clamp_d((sx + ox) / (double)w, 0.0, 1.0);
		app->draw_val = clamp_d(1.0 - (sy + oy) / (double)h, 0.0, 1.0);
		sync_draw_color_from_hsv(app);
	}
}

static void on_draw_sv_begin(GtkGestureDrag *g, double x, double y, gpointer d) {
	(void)g;
	struct bar_app *app = d;
	int w = gtk_widget_get_width(app->draw_sv_area);
	int h = gtk_widget_get_height(app->draw_sv_area);
	if (w > 1 && h > 1) {
		app->draw_sat = clamp_d(x / (double)w, 0.0, 1.0);
		app->draw_val = clamp_d(1.0 - y / (double)h, 0.0, 1.0);
		sync_draw_color_from_hsv(app);
	}
}

static void on_draw_hue_drag(GtkGestureDrag *g, double ox, double oy, gpointer d) {
	(void)ox;
	struct bar_app *app = d;
	double sx, sy;
	gtk_gesture_drag_get_start_point(g, &sx, &sy);
	int h = gtk_widget_get_height(app->draw_hue_area);
	if (h > 1) {
		app->draw_hue = clamp_d((sy + oy) / (double)h, 0.0, 0.999) * 360.0;
		sync_draw_color_from_hsv(app);
	}
}

static void on_draw_hue_begin(GtkGestureDrag *g, double x, double y, gpointer d) {
	(void)g; (void)x;
	struct bar_app *app = d;
	int h = gtk_widget_get_height(app->draw_hue_area);
	if (h > 1) {
		app->draw_hue = clamp_d(y / (double)h, 0.0, 0.999) * 360.0;
		sync_draw_color_from_hsv(app);
	}
}

static void on_draw_color_dot_draw(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d) {
	(void)a;
	struct bar_app *app = d;
	double r = fmin((double)w, (double)h) * 0.42;
	cairo_arc(cr, (double)w * 0.5, (double)h * 0.5, r, 0, 2.0 * G_PI);
	cairo_set_source_rgb(cr, app->draw_color[0], app->draw_color[1], app->draw_color[2]);
	cairo_fill_preserve(cr);
	cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.7);
	cairo_set_line_width(cr, 1.4);
	cairo_stroke(cr);
}

static void on_draw_toggle_size_pop(GtkButton *b, gpointer d) {
	(void)b;
	struct bar_app *app = d;
	bool v = !gtk_widget_get_visible(app->draw_size_pop);
	gtk_widget_set_visible(app->draw_size_pop, v);
	if (v) gtk_widget_set_visible(app->draw_color_pop, FALSE);
}

static void on_draw_toggle_color_pop(GtkButton *b, gpointer d) {
	(void)b;
	struct bar_app *app = d;
	bool v = !gtk_widget_get_visible(app->draw_color_pop);
	gtk_widget_set_visible(app->draw_color_pop, v);
	if (v) gtk_widget_set_visible(app->draw_size_pop, FALSE);
}

static void on_draw_scale_changed(GtkRange *r, gpointer d) {
	struct bar_app *app = d;
	app->draw_brush_w = gtk_range_get_value(r);
	if (app->draw_size_lbl) {
		char sb[16];
		snprintf(sb, sizeof(sb), "%.0fpx", app->draw_brush_w);
		gtk_label_set_text(GTK_LABEL(app->draw_size_lbl), sb);
	}
}

static void on_draw_swatch_draw(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d) {
	(void)d;
	int idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(a), "cidx"));
	static const double cols[6][3] = {
		{0.82, 0.74, 1.00}, {0.96, 0.62, 0.72}, {0.64, 0.90, 0.78},
		{0.58, 0.87, 0.96}, {0.98, 0.80, 0.52}, {0.95, 0.96, 0.98}
	};
	if (idx < 0 || idx >= 6) idx = 0;
	double r = fmin((double)w, (double)h) * 0.38;
	cairo_arc(cr, (double)w * 0.5, (double)h * 0.5, r, 0, 2.0 * G_PI);
	cairo_set_source_rgb(cr, cols[idx][0], cols[idx][1], cols[idx][2]);
	cairo_fill(cr);
}

static GtkWidget *build_draw_card(struct bar_app *app) {
	app->draw_strokes = g_array_new(FALSE, FALSE, sizeof(struct draw_stroke));
	app->draw_hue = 265.0; app->draw_sat = 0.26; app->draw_val = 1.0;
	app->draw_color[0] = 0.82; app->draw_color[1] = 0.74; app->draw_color[2] = 1.00;
	app->draw_brush_w = 3.0;
	app->draw_cur_stroke = -1;

	app->draw_stack = gtk_stack_new();
	gtk_stack_set_hhomogeneous(GTK_STACK(app->draw_stack), FALSE);
	gtk_stack_set_vhomogeneous(GTK_STACK(app->draw_stack), FALSE);

	GtkWidget *tab_btn = gtk_button_new_with_label("›");
	gtk_widget_add_css_class(tab_btn, "di-icon-btn");
	g_signal_connect(tab_btn, "clicked", G_CALLBACK(on_draw_toggle_clicked), app);
	GtkGesture *tab_dg = gtk_gesture_drag_new();
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(tab_dg), GTK_PHASE_CAPTURE);
	g_signal_connect(tab_dg, "drag-begin", G_CALLBACK(on_draw_tab_drag_begin), app);
	g_signal_connect(tab_dg, "drag-update", G_CALLBACK(on_draw_tab_drag_update), app);
	g_signal_connect(tab_dg, "drag-end", G_CALLBACK(on_draw_tab_drag_end), app);
	gtk_widget_add_controller(tab_btn, GTK_EVENT_CONTROLLER(tab_dg));
	gtk_stack_add_named(GTK_STACK(app->draw_stack), tab_btn, "tab");

	GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_add_css_class(outer, "di-page");

	GtkWidget *sub_stack = gtk_stack_new();
	gtk_stack_set_transition_type(GTK_STACK(sub_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
	gtk_stack_set_transition_duration(GTK_STACK(sub_stack), 150);
	gtk_widget_set_vexpand(sub_stack, TRUE);

	GtkWidget *top_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *col_btn = gtk_button_new_with_label("‹");
	gtk_widget_add_css_class(col_btn, "di-icon-btn");
	g_signal_connect(col_btn, "clicked", G_CALLBACK(on_draw_toggle_clicked), app);

	GtkWidget *t_draw = gtk_button_new();
	gtk_widget_add_css_class(t_draw, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(t_draw), make_vector_icon(app, NULL, SVG_PEN, 15, ICON_ON_SURFACE));
	g_object_set_data(G_OBJECT(t_draw), "sub-stack", sub_stack);
	g_object_set_data(G_OBJECT(t_draw), "tab-name", "canvas");
	g_signal_connect(t_draw, "clicked", G_CALLBACK(on_left_tab_switch), app);

	GtkWidget *t_ctrl = gtk_button_new();
	gtk_widget_add_css_class(t_ctrl, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(t_ctrl), make_vector_icon(app, NULL, SVG_APPS, 15, ICON_ON_SURFACE));
	g_object_set_data(G_OBJECT(t_ctrl), "sub-stack", sub_stack);
	g_object_set_data(G_OBJECT(t_ctrl), "tab-name", "control");
	g_signal_connect(t_ctrl, "clicked", G_CALLBACK(on_left_tab_switch), app);

	GtkWidget *t_wins = gtk_button_new();
	gtk_widget_add_css_class(t_wins, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(t_wins), make_vector_icon(app, NULL, SVG_WINDOWS, 15, ICON_ON_SURFACE));
	g_object_set_data(G_OBJECT(t_wins), "sub-stack", sub_stack);
	g_object_set_data(G_OBJECT(t_wins), "tab-name", "apps");
	g_signal_connect(t_wins, "clicked", G_CALLBACK(on_left_tab_switch), app);

	GtkWidget *sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_set_hexpand(sp, TRUE);
	app->draw_size_lbl = gtk_label_new("3px");
	gtk_widget_add_css_class(app->draw_size_lbl, "di-subtitle");

	gtk_widget_set_visible(app->draw_size_lbl, FALSE);
	gtk_box_append(GTK_BOX(top_bar), col_btn);
	gtk_box_append(GTK_BOX(top_bar), t_wins);
	gtk_box_append(GTK_BOX(top_bar), t_ctrl);
	gtk_box_append(GTK_BOX(top_bar), t_draw);
	gtk_box_append(GTK_BOX(top_bar), sp);
	gtk_box_append(GTK_BOX(top_bar), app->draw_size_lbl);

	GtkGesture *top_dg = gtk_gesture_drag_new();
	g_signal_connect(top_dg, "drag-begin", G_CALLBACK(on_draw_tab_drag_begin), app);
	g_signal_connect(top_dg, "drag-update", G_CALLBACK(on_draw_tab_drag_update), app);
	g_signal_connect(top_dg, "drag-end", G_CALLBACK(on_draw_tab_drag_end), app);
	gtk_widget_add_controller(top_bar, GTK_EVENT_CONTROLLER(top_dg));

	GtkWidget *cov = gtk_overlay_new();
	gtk_widget_set_hexpand(cov, TRUE);
	gtk_widget_set_vexpand(cov, TRUE);

	app->draw_canvas = gtk_drawing_area_new();
	gtk_widget_set_hexpand(app->draw_canvas, TRUE);
	gtk_widget_set_vexpand(app->draw_canvas, TRUE);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->draw_canvas),
		on_draw_canvas_draw, app, NULL);
	GtkGesture *dg = gtk_gesture_drag_new();
	g_signal_connect(dg, "drag-begin", G_CALLBACK(on_draw_drag_begin), app);
	g_signal_connect(dg, "drag-update", G_CALLBACK(on_draw_drag_update), app);
	gtk_widget_add_controller(app->draw_canvas, GTK_EVENT_CONTROLLER(dg));
	gtk_overlay_set_child(GTK_OVERLAY(cov), app->draw_canvas);

	app->draw_color_pop = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_add_css_class(app->draw_color_pop, "di-tonal-card");
	gtk_widget_set_halign(app->draw_color_pop, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(app->draw_color_pop, GTK_ALIGN_END);
	gtk_widget_set_margin_bottom(app->draw_color_pop, 54);
	gtk_widget_set_visible(app->draw_color_pop, FALSE);

	GtkWidget *cp_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	app->draw_sv_area = gtk_drawing_area_new();
	gtk_widget_set_size_request(app->draw_sv_area, 150, 120);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->draw_sv_area), on_draw_sv_draw, app, NULL);
	GtkGesture *svg = gtk_gesture_drag_new();
	g_signal_connect(svg, "drag-begin", G_CALLBACK(on_draw_sv_begin), app);
	g_signal_connect(svg, "drag-update", G_CALLBACK(on_draw_sv_drag), app);
	gtk_widget_add_controller(app->draw_sv_area, GTK_EVENT_CONTROLLER(svg));

	app->draw_hue_area = gtk_drawing_area_new();
	gtk_widget_set_size_request(app->draw_hue_area, 18, 120);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->draw_hue_area), on_draw_hue_draw, app, NULL);
	GtkGesture *hg = gtk_gesture_drag_new();
	g_signal_connect(hg, "drag-begin", G_CALLBACK(on_draw_hue_begin), app);
	g_signal_connect(hg, "drag-update", G_CALLBACK(on_draw_hue_drag), app);
	gtk_widget_add_controller(app->draw_hue_area, GTK_EVENT_CONTROLLER(hg));

	gtk_box_append(GTK_BOX(cp_top), app->draw_sv_area);
	gtk_box_append(GTK_BOX(cp_top), app->draw_hue_area);
	gtk_box_append(GTK_BOX(app->draw_color_pop), cp_top);

	GtkWidget *sw_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	for (int i = 0; i < 6; i++) {
		GtkWidget *cb = gtk_button_new();
		gtk_widget_add_css_class(cb, "di-icon-btn");
		GtkWidget *sw_dot = gtk_drawing_area_new();
		gtk_widget_set_size_request(sw_dot, 20, 20);
		g_object_set_data(G_OBJECT(sw_dot), "cidx", GINT_TO_POINTER(i));
		gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(sw_dot), on_draw_swatch_draw, NULL, NULL);
		gtk_button_set_child(GTK_BUTTON(cb), sw_dot);
		g_object_set_data(G_OBJECT(cb), "cidx", GINT_TO_POINTER(i));
		g_signal_connect(cb, "clicked", G_CALLBACK(on_draw_color_pick), app);
		gtk_box_append(GTK_BOX(sw_row), cb);
	}
	gtk_box_append(GTK_BOX(app->draw_color_pop), sw_row);
	gtk_overlay_add_overlay(GTK_OVERLAY(cov), app->draw_color_pop);

	app->draw_size_pop = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_add_css_class(app->draw_size_pop, "di-tonal-card");
	gtk_widget_set_halign(app->draw_size_pop, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(app->draw_size_pop, GTK_ALIGN_END);
	gtk_widget_set_margin_bottom(app->draw_size_pop, 54);
	gtk_widget_set_visible(app->draw_size_pop, FALSE);
	GtkWidget *sc = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 1.0, 20.0, 1.0);
	gtk_widget_set_size_request(sc, 160, -1);
	gtk_range_set_value(GTK_RANGE(sc), 3.0);
	gtk_scale_set_draw_value(GTK_SCALE(sc), FALSE);
	g_signal_connect(sc, "value-changed", G_CALLBACK(on_draw_scale_changed), app);
	gtk_box_append(GTK_BOX(app->draw_size_pop),
		make_vector_icon(app, NULL, SVG_PEN, 14, ICON_ON_SURFACE));
	gtk_box_append(GTK_BOX(app->draw_size_pop), sc);
	gtk_overlay_add_overlay(GTK_OVERLAY(cov), app->draw_size_pop);

	GtkWidget *tools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_add_css_class(tools, "di-tonal-card");
	gtk_widget_set_halign(tools, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(tools, GTK_ALIGN_END);
	gtk_widget_set_margin_bottom(tools, 10);

	GtkWidget *undo_b = gtk_button_new_with_label("↶");
	gtk_widget_add_css_class(undo_b, "di-icon-btn");
	g_signal_connect(undo_b, "clicked", G_CALLBACK(on_draw_undo), app);
	GtkWidget *sz_b = gtk_button_new();
	gtk_widget_add_css_class(sz_b, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(sz_b), make_vector_icon(app, NULL, SVG_PEN, 15, ICON_ON_SURFACE));
	g_signal_connect(sz_b, "clicked", G_CALLBACK(on_draw_toggle_size_pop), app);
	GtkWidget *era_b = gtk_button_new_with_label("⌫");
	gtk_widget_add_css_class(era_b, "di-icon-btn");
	g_signal_connect(era_b, "clicked", G_CALLBACK(on_draw_eraser_toggle), app);
	GtkWidget *col_pop_b = gtk_button_new();
	gtk_widget_add_css_class(col_pop_b, "di-icon-btn");
	app->draw_color_dot = gtk_drawing_area_new();
	gtk_widget_set_size_request(app->draw_color_dot, 22, 22);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->draw_color_dot),
		on_draw_color_dot_draw, app, NULL);
	gtk_button_set_child(GTK_BUTTON(col_pop_b), app->draw_color_dot);
	g_signal_connect(col_pop_b, "clicked", G_CALLBACK(on_draw_toggle_color_pop), app);
	GtkWidget *clr_b = gtk_button_new_with_label("✕");
	gtk_widget_add_css_class(clr_b, "di-icon-btn");
	g_signal_connect(clr_b, "clicked", G_CALLBACK(on_draw_clear), app);

	gtk_box_append(GTK_BOX(tools), undo_b);
	gtk_box_append(GTK_BOX(tools), sz_b);
	gtk_box_append(GTK_BOX(tools), era_b);
	gtk_box_append(GTK_BOX(tools), col_pop_b);
	gtk_box_append(GTK_BOX(tools), clr_b);
	gtk_overlay_add_overlay(GTK_OVERLAY(cov), tools);

	app->draw_apps_flow = gtk_flow_box_new();
	gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app->draw_apps_flow), 6);
	gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app->draw_apps_flow), GTK_SELECTION_NONE);
	gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app->draw_apps_flow), 10);
	gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app->draw_apps_flow), 10);
	gtk_widget_set_halign(app->draw_apps_flow, GTK_ALIGN_START);
	gtk_widget_set_valign(app->draw_apps_flow, GTK_ALIGN_START);

	GtkWidget *apps_scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(apps_scroll),
		GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_widget_set_hexpand(apps_scroll, TRUE);
	gtk_widget_set_vexpand(apps_scroll, TRUE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(apps_scroll), app->draw_apps_flow);

	gtk_stack_add_named(GTK_STACK(sub_stack), apps_scroll, "apps");
	gtk_stack_add_named(GTK_STACK(sub_stack), build_home_page(app), "control");
	gtk_stack_add_named(GTK_STACK(sub_stack), cov, "canvas");
	gtk_stack_set_visible_child_name(GTK_STACK(sub_stack), "apps");

	g_free(app->last_wins_sig);
	app->last_wins_sig = NULL;
	rebuild_running_pills(app);

	gtk_box_append(GTK_BOX(outer), top_bar);
	gtk_box_append(GTK_BOX(outer), sub_stack);
	gtk_stack_add_named(GTK_STACK(app->draw_stack), outer, "pad");
	gtk_stack_set_visible_child_name(GTK_STACK(app->draw_stack), "tab");

	return tiny_morph_bin_new(app->draw_stack);
}

static GtkWidget *make_w11_row(struct bar_app *app, const char *svg,
		const char *label_txt, bool has_chevron, GCallback cb) {
	GtkWidget *btn = gtk_button_new();
	gtk_widget_add_css_class(btn, "w11-item");
	gtk_widget_set_focus_on_click(btn, FALSE);
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	GtkWidget *ico = make_vector_icon(app, NULL, svg, 15, ICON_ON_SURFACE);
	GtkWidget *lbl = gtk_label_new(label_txt);
	gtk_widget_set_hexpand(lbl, TRUE);
	gtk_widget_set_halign(lbl, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(row), ico);
	gtk_box_append(GTK_BOX(row), lbl);
	if (has_chevron) {
		GtkWidget *chev = make_vector_icon(app, NULL, SVG_CHEVRON_R, 14, ICON_ON_SURFACE_VAR);
		gtk_box_append(GTK_BOX(row), chev);
	}
	gtk_button_set_child(GTK_BUTTON(btn), row);
	g_signal_connect(btn, "clicked", cb, app);
	return btn;
}

static GtkWidget *make_w11_sep(void) {
	GtkWidget *sep = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(sep, "w11-sep");
	return sep;
}

static GtkWidget *build_desktop_menu_card(struct bar_app *app) {
	app->menu_stack = gtk_stack_new();
	gtk_stack_set_hhomogeneous(GTK_STACK(app->menu_stack), FALSE);
	gtk_stack_set_vhomogeneous(GTK_STACK(app->menu_stack), FALSE);
	gtk_stack_set_transition_type(GTK_STACK(app->menu_stack),
		GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
	gtk_stack_set_transition_duration(GTK_STACK(app->menu_stack), 160);

	/* Main Win11-style streamlined context list */
	GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_add_css_class(main_box, "w11-menu-box");
	gtk_box_append(GTK_BOX(main_box), make_w11_row(app, SVG_DISPLAY, TR("显示设置", "Display"), true,
		G_CALLBACK(on_w11_display_sub_clicked)));
	gtk_box_append(GTK_BOX(main_box), make_w11_row(app, SVG_WALLPAPER, TR("更换壁纸", "Wallpaper"), false,
		G_CALLBACK(on_w11_wallpaper_clicked)));
	gtk_box_append(GTK_BOX(main_box), make_w11_sep());
	gtk_box_append(GTK_BOX(main_box), make_w11_row(app, SVG_FOLDER, TR("文件管理", "Files"), false,
		G_CALLBACK(on_w11_files_clicked)));
	gtk_box_append(GTK_BOX(main_box), make_w11_row(app, SVG_TERMINAL, TR("终端", "Terminal"), false,
		G_CALLBACK(on_w11_terminal_clicked)));
	gtk_box_append(GTK_BOX(main_box), make_w11_row(app, SVG_APPS, TR("应用列表", "Apps"), false,
		G_CALLBACK(on_w11_apps_clicked)));

	/* Display Settings Drilldown Subpage (Symbol-only Compact Controls) */
	GtkWidget *disp_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_add_css_class(disp_box, "w11-menu-box");
	GtkWidget *dhdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *back = gtk_button_new();
	gtk_widget_add_css_class(back, "di-icon-btn");
	gtk_button_set_child(GTK_BUTTON(back),
		make_vector_icon(app, NULL, SVG_CHEVRON_L, 14, ICON_ON_SURFACE));
	g_signal_connect(back, "clicked", G_CALLBACK(on_w11_display_back_clicked), app);
	GtkWidget *d_ico = make_vector_icon(app, NULL, SVG_DISPLAY, 16, ICON_ON_SURFACE);
	GtkWidget *dsp_spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_set_hexpand(dsp_spacer, TRUE);
	app->menu_out_badge = gtk_label_new("1280×720");
	gtk_widget_add_css_class(app->menu_out_badge, "di-subtitle");
	gtk_box_append(GTK_BOX(dhdr), back);
	gtk_box_append(GTK_BOX(dhdr), d_ico);
	gtk_box_append(GTK_BOX(dhdr), dsp_spacer);
	gtk_box_append(GTK_BOX(dhdr), app->menu_out_badge);

	GtkWidget *res_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_add_css_class(res_card, "di-tonal-card");
	gtk_widget_set_valign(res_card, GTK_ALIGN_CENTER);
	GtkWidget *res_ico = make_vector_icon(app, NULL, SVG_DISPLAY, 15, ICON_ON_SURFACE_VAR);
	app->menu_w_spin = gtk_spin_button_new_with_range(DISP_MIN_W, DISP_MAX_W, 10);
	gtk_spin_button_set_increments(GTK_SPIN_BUTTON(app->menu_w_spin), 10, 100);
	gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(app->menu_w_spin), TRUE);
	gtk_editable_set_width_chars(GTK_EDITABLE(app->menu_w_spin), 4);
	gtk_widget_add_css_class(app->menu_w_spin, "di-spin");
	gtk_widget_set_hexpand(app->menu_w_spin, TRUE);
	g_signal_connect(app->menu_w_spin, "activate", G_CALLBACK(on_disp_spin_activate), app);

	GtkWidget *xsep = gtk_label_new("×");
	gtk_widget_add_css_class(xsep, "di-subtitle");

	app->menu_h_spin = gtk_spin_button_new_with_range(DISP_MIN_H, DISP_MAX_H, 10);
	gtk_spin_button_set_increments(GTK_SPIN_BUTTON(app->menu_h_spin), 10, 100);
	gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(app->menu_h_spin), TRUE);
	gtk_editable_set_width_chars(GTK_EDITABLE(app->menu_h_spin), 4);
	gtk_widget_add_css_class(app->menu_h_spin, "di-spin");
	gtk_widget_set_hexpand(app->menu_h_spin, TRUE);
	g_signal_connect(app->menu_h_spin, "activate", G_CALLBACK(on_disp_spin_activate), app);

	gtk_box_append(GTK_BOX(res_card), res_ico);
	gtk_box_append(GTK_BOX(res_card), app->menu_w_spin);
	gtk_box_append(GTK_BOX(res_card), xsep);
	gtk_box_append(GTK_BOX(res_card), app->menu_h_spin);

	GtkWidget *hz_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_add_css_class(hz_card, "di-tonal-card");
	gtk_widget_set_valign(hz_card, GTK_ALIGN_CENTER);
	GtkWidget *hz_ico = make_vector_icon(app, NULL, SVG_REFRESH, 15, ICON_ON_SURFACE_VAR);
	app->menu_hz_spin = gtk_spin_button_new_with_range(DISP_MIN_HZ, DISP_MAX_HZ, 1);
	gtk_spin_button_set_increments(GTK_SPIN_BUTTON(app->menu_hz_spin), 1, 15);
	gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(app->menu_hz_spin), TRUE);
	gtk_editable_set_width_chars(GTK_EDITABLE(app->menu_hz_spin), 3);
	gtk_widget_add_css_class(app->menu_hz_spin, "di-spin");
	gtk_widget_set_hexpand(app->menu_hz_spin, TRUE);
	g_signal_connect(app->menu_hz_spin, "activate",
		G_CALLBACK(on_disp_spin_activate), app);

	gtk_box_append(GTK_BOX(hz_card), hz_ico);
	gtk_box_append(GTK_BOX(hz_card), app->menu_hz_spin);

	GtkWidget *action_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *theme_seg = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_widget_add_css_class(theme_seg, "di-seg-wrap");

	app->menu_moon_btn = gtk_button_new();
	gtk_widget_add_css_class(app->menu_moon_btn, "di-chip");
	gtk_widget_add_css_class(app->menu_moon_btn, "di-theme-btn");
	gtk_widget_add_css_class(app->menu_moon_btn, "di-chip-active");
	app->menu_moon_img = make_vector_icon(app, NULL, NULL, 16, ICON_MOON);
	gtk_button_set_child(GTK_BUTTON(app->menu_moon_btn), app->menu_moon_img);
	g_signal_connect(app->menu_moon_btn, "clicked", G_CALLBACK(on_theme_moon_clicked), app);

	app->menu_sun_btn = gtk_button_new();
	gtk_widget_add_css_class(app->menu_sun_btn, "di-chip");
	gtk_widget_add_css_class(app->menu_sun_btn, "di-theme-btn");
	app->menu_sun_img = make_vector_icon(app, NULL, NULL, 16, ICON_SUN);
	gtk_button_set_child(GTK_BUTTON(app->menu_sun_btn), app->menu_sun_img);
	g_signal_connect(app->menu_sun_btn, "clicked", G_CALLBACK(on_theme_sun_clicked), app);

	gtk_box_append(GTK_BOX(theme_seg), app->menu_moon_btn);
	gtk_box_append(GTK_BOX(theme_seg), app->menu_sun_btn);

	GtkWidget *apply_btn = gtk_button_new();
	gtk_widget_add_css_class(apply_btn, "di-chip");
	gtk_widget_add_css_class(apply_btn, "di-chip-active");
	gtk_widget_set_hexpand(apply_btn, TRUE);
	gtk_button_set_child(GTK_BUTTON(apply_btn),
		make_vector_icon(app, NULL, SVG_CHECK, 16, ICON_ON_PRIMARY));
	g_signal_connect(apply_btn, "clicked", G_CALLBACK(on_disp_apply_clicked), app);

	gtk_box_append(GTK_BOX(action_row), theme_seg);
	gtk_box_append(GTK_BOX(action_row), apply_btn);

	gtk_box_append(GTK_BOX(disp_box), dhdr);
	gtk_box_append(GTK_BOX(disp_box), res_card);
	gtk_box_append(GTK_BOX(disp_box), hz_card);
	gtk_box_append(GTK_BOX(disp_box), action_row);

	gtk_stack_add_named(GTK_STACK(app->menu_stack), main_box, "main");
	gtk_stack_add_named(GTK_STACK(app->menu_stack), disp_box, "display");

	return tiny_morph_bin_new(app->menu_stack);
}

static void position_hotkeys_card(struct bar_app *app) {
	if (!app->hotkeys_fixed || !app->hotkeys_card) return;
	int ow = (app->out_w > 0) ? app->out_w : 1280;
	int oh = (app->out_h > 50) ? (app->out_h - 50) : 670;
	int nat_w = 540, nat_h = 540, min_w = 0, min_h = 0;
	gtk_widget_measure(app->hotkeys_card, GTK_ORIENTATION_HORIZONTAL, -1, &min_w, &nat_w, NULL, NULL);
	if (nat_w < 540) nat_w = 540;
	gtk_widget_measure(app->hotkeys_card, GTK_ORIENTATION_VERTICAL, nat_w, &min_h, &nat_h, NULL, NULL);
	int x = (ow - nat_w) / 2;
	int y = (oh - nat_h) / 2;
	if (x < 12) x = 12;
	if (y < 12) y = 12;
	gtk_fixed_move(GTK_FIXED(app->hotkeys_fixed), app->hotkeys_card, (double)x, (double)y);
}

static void show_hotkeys_modal(struct bar_app *app, bool show) {
	if (!app->hotkeys_win) return;
	app->hotkeys_open = show;
	if (show) {
		position_hotkeys_card(app);
		gtk_widget_set_visible(app->hotkeys_win, TRUE);
		gtk_window_present(GTK_WINDOW(app->hotkeys_win));
	} else {
		gtk_widget_set_visible(app->hotkeys_win, FALSE);
	}
}

void toggle_hotkeys_modal(struct bar_app *app) {
	show_hotkeys_modal(app, !app->hotkeys_open);
}

static void on_hotkeys_bg_pressed(GtkGestureClick *g, int n_press, double x, double y, gpointer d) {
	(void)g; (void)n_press;
	struct bar_app *app = d;
	if (!app->hotkeys_card || !app->hotkeys_win) return;
	graphene_rect_t bounds;
	if (gtk_widget_compute_bounds(app->hotkeys_card, app->hotkeys_win, &bounds)) {
		graphene_point_t pt = GRAPHENE_POINT_INIT((float)x, (float)y);
		if (!graphene_rect_contains_point(&bounds, &pt)) {
			show_hotkeys_modal(app, false);
		}
	} else {
		show_hotkeys_modal(app, false);
	}
}

static gboolean on_hotkeys_key_pressed(GtkEventControllerKey *c, guint keyval,
		guint keycode, GdkModifierType state, gpointer d) {
	(void)c; (void)keycode; (void)state;
	struct bar_app *app = d;
	if (keyval == GDK_KEY_Escape || keyval == GDK_KEY_Return) {
		show_hotkeys_modal(app, false);
		return TRUE;
	}
	return FALSE;
}

static gboolean show_hotkeys_startup_cb(gpointer d) {
	struct bar_app *app = d;
	show_hotkeys_modal(app, true);
	return G_SOURCE_REMOVE;
}

static GtkWidget *build_hotkeys_card(struct bar_app *app) {
	(void)app;
	GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_add_css_class(card, "hk-card");
	gtk_widget_set_size_request(card, 540, -1);

	GtkWidget *title = gtk_label_new("Important Hotkeys");
	gtk_widget_add_css_class(title, "hk-title");
	gtk_widget_set_halign(title, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(card), title);

	static const struct {
		const char *key;
		const char *zh;
		const char *en;
	} rows[] = {
		{ "Super + Shift + /", "显示 / 隐藏快捷键提示", "Show Important Hotkeys" },
		{ "Super + Shift + E", "退出 tiny-niri", "Exit tiny-niri" },
		{ "Super + Q", "关闭当前聚焦窗口", "Close Focused Window" },
		{ "Super + ← / → / ↑ / ↓", "跨列 / 同列上下切换窗口聚焦", "Focus Column / Stack Up & Down" },
		{ "Super + Shift + 方向键", "左右移列 / 同列上下调整顺序", "Move Column / Reorder in Stack" },
		{ "Super + [ / ]", "并入左/右侧列堆叠或拆出独立列", "Consume / Expel Window Column" },
		{ "Super + 鼠标左键拖动", "拖拽窗口合并堆叠 / 拆列（蓝框预览）", "Drag Window to Stack / Split" },
		{ "Super + 1 .. 9", "切换工作区", "Switch Workspace" },
		{ "Super + Shift + 1 .. 9", "移动窗口到指定工作区", "Move Window to Workspace" },
		{ "Super + R / Shift + R", "切换预设列宽 / 高度", "Switch Preset Width / Height" },
		{ "Super + - / +", "微调列宽", "Adjust Column Width" },
		{ "Super + F / Shift + F", "最大化列 / 全屏切换", "Maximize Column / Fullscreen" },
		{ "Super + V", "切换浮动 / 平铺模式", "Toggle Floating / Tiling" },
		{ "Super + C", "居中当前列", "Center Column" },
		{ "Super + O / Tab", "打开工作区总览", "Open the Overview" },
		{ "PrtScr", "屏幕截图", "Take a Screenshot" },
		{ "Super + T", "打开终端", "Open a Terminal" },
		{ "Super + D", "打开应用启动器", "Run an Application" },
		{ "Super + L", "锁定屏幕", "Lock the Screen" },
	};

	for (size_t i = 0; i < G_N_ELEMENTS(rows); i++) {
		GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
		GtkWidget *klbl = gtk_label_new(rows[i].key);
		gtk_widget_add_css_class(klbl, "hk-key");
		gtk_widget_set_halign(klbl, GTK_ALIGN_START);
		GtkWidget *dlbl = gtk_label_new(TR(rows[i].zh, rows[i].en));
		gtk_widget_add_css_class(dlbl, "hk-desc");
		gtk_widget_set_halign(dlbl, GTK_ALIGN_START);
		gtk_widget_set_hexpand(dlbl, TRUE);
		gtk_box_append(GTK_BOX(row), klbl);
		gtk_box_append(GTK_BOX(row), dlbl);
		gtk_box_append(GTK_BOX(card), row);
	}
	return card;
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data) {
	struct bar_app *app = user_data;
	app->gtk_app = gtk_app;

	GtkSettings *settings = gtk_settings_get_default();
	if (settings) {
		g_object_set(settings, "gtk-interface-color-scheme",
			GTK_INTERFACE_COLOR_SCHEME_DARK, NULL);
	}

	app->seed_r = 0.816;
	app->seed_g = 0.737;
	app->seed_b = 1.000;
	app->is_light_theme = false;
	compute_m3_palette(&app->m3, app->seed_r, app->seed_g, app->seed_b, false);
	app->m3_to = app->m3;
	app->css_provider = gtk_css_provider_new();
	apply_m3_theme_css_pal(app, &app->m3);
	gtk_style_context_add_provider_for_display(
		gdk_display_get_default(),
		GTK_STYLE_PROVIDER(app->css_provider),
		GTK_STYLE_PROVIDER_PRIORITY_USER);

	/* Preload RsvgHandles cleanly (zero runtime texture-atlas churn) */
	app->h_arch = load_svg_file_handle(app, detect_distro_logo_filename());
	if (!app->h_arch) app->h_arch = load_svg_file_handle(app, "linux_icon.svg");
	app->h_bt = load_svg_file_handle(app, "bluetooth.svg");
	app->h_wifi = load_svg_file_handle(app, "wifi_logo.svg");
	app->h_bat = load_svg_file_handle(app, "battery_charge.svg");
	app->h_search = load_svg_file_handle(app, "searchmag.svg");
	app->h_hp = load_svg_mem_handle(SVG_HEADPHONES);
	app->h_power = load_svg_mem_handle(SVG_POWER);
	app->h_play = load_svg_mem_handle(SVG_PLAY);
	app->h_pause = load_svg_mem_handle(SVG_PAUSE);
	app->h_vol = load_svg_mem_handle(SVG_VOL);
	app->h_mute = load_svg_mem_handle(SVG_MUTE);
	app->h_moon = load_svg_mem_handle(SVG_MOON);
	app->h_sun = load_svg_mem_handle(SVG_SUN);

	rebuild_ws_surfaces(app);
	init_ws_layout_state(app);

	/* 1. Top borderless Material You capsule bar */
	app->bar_win = gtk_application_window_new(gtk_app);
	gtk_window_set_decorated(GTK_WINDOW(app->bar_win), FALSE);
	gtk_window_set_title(GTK_WINDOW(app->bar_win), "__tiny_niri_bar__");
	gtk_window_set_default_size(GTK_WINDOW(app->bar_win), 1260, 52);
	gtk_widget_add_css_class(app->bar_win, "sb-window");

	app->bar_root = gtk_center_box_new();
	gtk_widget_add_css_class(app->bar_root, "sb-root");
	gtk_widget_set_valign(app->bar_root, GTK_ALIGN_CENTER);

	GtkWidget *left_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_valign(left_box, GTK_ALIGN_CENTER);

	app->arch_btn = make_pill_button();
	gtk_widget_add_css_class(app->arch_btn, "sb-pill-round");
	gtk_widget_set_size_request(app->arch_btn, PILL_H, PILL_H);
	app->arch_img = make_vector_icon(app, NULL, NULL, 18, ICON_ARCH);
	gtk_button_set_child(GTK_BUTTON(app->arch_btn), app->arch_img);
	g_signal_connect(app->arch_btn, "clicked", G_CALLBACK(on_arch_clicked), app);
	GtkEventController *hover = gtk_event_controller_motion_new();
	g_signal_connect(hover, "enter", G_CALLBACK(on_arch_hover_enter), app);
	g_signal_connect(hover, "leave", G_CALLBACK(on_arch_hover_leave), app);
	gtk_widget_add_controller(app->arch_btn, hover);

	app->bt_btn = make_pill_button();
	gtk_widget_add_css_class(app->bt_btn, "sb-pill-round");
	gtk_widget_set_size_request(app->bt_btn, PILL_H, PILL_H);
	app->bt_img = make_vector_icon(app, app->h_bt, NULL, 16, ICON_PRIMARY);
	gtk_button_set_child(GTK_BUTTON(app->bt_btn), app->bt_img);
	g_signal_connect(app->bt_btn, "clicked", G_CALLBACK(on_bt_clicked), app);

	app->media_btn = make_pill_button();
	GtkWidget *media_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_valign(media_box, GTK_ALIGN_CENTER);
	app->media_cover_bar = gtk_image_new();
	gtk_image_set_pixel_size(GTK_IMAGE(app->media_cover_bar), 22);
	gtk_widget_set_size_request(app->media_cover_bar, 22, 22);
	gtk_widget_set_halign(app->media_cover_bar, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(app->media_cover_bar, GTK_ALIGN_CENTER);
	gtk_widget_set_hexpand(app->media_cover_bar, FALSE);
	gtk_widget_set_vexpand(app->media_cover_bar, FALSE);
	gtk_widget_set_overflow(app->media_cover_bar, GTK_OVERFLOW_HIDDEN);
	gtk_widget_add_css_class(app->media_cover_bar, "media-cover-bar");
	gtk_widget_set_visible(app->media_cover_bar, FALSE);
	app->media_img = make_vector_icon(app, NULL, NULL, 14, ICON_MEDIA_BAR);
	app->media_lbl = gtk_label_new("--");
	gtk_label_set_ellipsize(GTK_LABEL(app->media_lbl), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(app->media_lbl), 18);
	gtk_widget_add_css_class(app->media_lbl, "sb-lbl-muted");
	gtk_box_append(GTK_BOX(media_box), app->media_cover_bar);
	gtk_box_append(GTK_BOX(media_box), app->media_img);
	gtk_box_append(GTK_BOX(media_box), app->media_lbl);
	gtk_button_set_child(GTK_BUTTON(app->media_btn), media_box);
	g_signal_connect(app->media_btn, "clicked", G_CALLBACK(on_media_clicked), app);

	gtk_box_append(GTK_BOX(left_box), app->arch_btn);
	gtk_box_append(GTK_BOX(left_box), app->bt_btn);
	gtk_box_append(GTK_BOX(left_box), app->media_btn);

	/* Center group */
	GtkWidget *center_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_widget_set_valign(center_box, GTK_ALIGN_CENTER);

	app->clock_btn = make_pill_button();
	gtk_widget_add_css_class(app->clock_btn, "sb-clock");
	gtk_button_set_label(GTK_BUTTON(app->clock_btn), "-- : --");
	g_signal_connect(app->clock_btn, "clicked", G_CALLBACK(on_clock_clicked), app);

	app->ws_area = gtk_drawing_area_new();
	gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(app->ws_area),
		ws_area_w(app->num_workspaces));
	gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->ws_area), WS_AREA_H);
	gtk_widget_set_valign(app->ws_area, GTK_ALIGN_CENTER);
	gtk_widget_set_cursor_from_name(app->ws_area, "pointer");
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->ws_area), on_ws_draw, app, NULL);

	GtkGesture *ws_click = gtk_gesture_click_new();
	g_signal_connect(ws_click, "pressed", G_CALLBACK(on_ws_pressed), app);
	gtk_widget_add_controller(app->ws_area, GTK_EVENT_CONTROLLER(ws_click));

	GtkEventController *ws_motion = gtk_event_controller_motion_new();
	g_signal_connect(ws_motion, "motion", G_CALLBACK(on_ws_motion), app);
	g_signal_connect(ws_motion, "leave", G_CALLBACK(on_ws_leave), app);
	gtk_widget_add_controller(app->ws_area, ws_motion);

	gtk_box_append(GTK_BOX(center_box), app->clock_btn);
	gtk_box_append(GTK_BOX(center_box), app->ws_area);

	/* Right group */
	GtkWidget *right_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_valign(right_box, GTK_ALIGN_CENTER);

	app->wifi_btn = make_pill_button();
	GtkWidget *wifi_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_valign(wifi_box, GTK_ALIGN_CENTER);
	app->wifi_img = make_vector_icon(app, app->h_wifi, NULL, 16, ICON_ON_SURFACE);
	app->wifi_lbl = gtk_label_new("--");
	gtk_label_set_ellipsize(GTK_LABEL(app->wifi_lbl), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(app->wifi_lbl), 14);
	gtk_widget_add_css_class(app->wifi_lbl, "sb-lbl");
	gtk_box_append(GTK_BOX(wifi_box), app->wifi_img);
	gtk_box_append(GTK_BOX(wifi_box), app->wifi_lbl);
	gtk_button_set_child(GTK_BUTTON(app->wifi_btn), wifi_box);
	g_signal_connect(app->wifi_btn, "clicked", G_CALLBACK(on_wifi_clicked), app);

	app->vol_btn = make_pill_button();
	GtkWidget *vol_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_valign(vol_box, GTK_ALIGN_CENTER);
	app->vol_lbl = gtk_label_new("--%");
	gtk_widget_add_css_class(app->vol_lbl, "sb-num");
	app->vol_img = make_vector_icon(app, NULL, NULL, 16, ICON_VOL_BAR);
	gtk_box_append(GTK_BOX(vol_box), app->vol_lbl);
	gtk_box_append(GTK_BOX(vol_box), app->vol_img);
	gtk_button_set_child(GTK_BUTTON(app->vol_btn), vol_box);
	g_signal_connect(app->vol_btn, "clicked", G_CALLBACK(on_vol_clicked), app);
	GtkEventController *scroll = gtk_event_controller_scroll_new(
		GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
	g_signal_connect(scroll, "scroll", G_CALLBACK(on_vol_scroll), app);
	gtk_widget_add_controller(app->vol_btn, scroll);

	app->bat_btn = make_pill_button();
	GtkWidget *bat_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_valign(bat_box, GTK_ALIGN_CENTER);
	app->bat_img = make_vector_icon(app, app->h_bat, NULL, 16, ICON_ON_SURFACE);
	app->bat_lbl = gtk_label_new("100%");
	gtk_widget_add_css_class(app->bat_lbl, "sb-num");
	gtk_box_append(GTK_BOX(bat_box), app->bat_img);
	gtk_box_append(GTK_BOX(bat_box), app->bat_lbl);
	gtk_button_set_child(GTK_BUTTON(app->bat_btn), bat_box);
	gtk_widget_set_visible(app->bat_btn, FALSE);

	app->power_btn = make_pill_button();
	gtk_widget_add_css_class(app->power_btn, "sb-pill-round");
	gtk_widget_set_size_request(app->power_btn, PILL_H, PILL_H);
	app->pwr_img = make_vector_icon(app, app->h_power, NULL, 18, ICON_ERR);
	gtk_button_set_child(GTK_BUTTON(app->power_btn), app->pwr_img);
	g_signal_connect(app->power_btn, "clicked", G_CALLBACK(on_power_clicked), app);

	gtk_box_append(GTK_BOX(right_box), app->wifi_btn);
	gtk_box_append(GTK_BOX(right_box), app->vol_btn);
	gtk_box_append(GTK_BOX(right_box), app->bat_btn);
	gtk_box_append(GTK_BOX(right_box), app->power_btn);

	gtk_center_box_set_start_widget(GTK_CENTER_BOX(app->bar_root), left_box);
	gtk_center_box_set_center_widget(GTK_CENTER_BOX(app->bar_root), center_box);
	gtk_center_box_set_end_widget(GTK_CENTER_BOX(app->bar_root), right_box);
	gtk_window_set_child(GTK_WINDOW(app->bar_win), app->bar_root);

	/* 2. Dynamic Island overlay (non-homogeneous GtkStack prevents horizontal clipping!) */
	app->island_win = gtk_application_window_new(gtk_app);
	gtk_window_set_decorated(GTK_WINDOW(app->island_win), FALSE);
	gtk_window_set_hide_on_close(GTK_WINDOW(app->island_win), TRUE);
	gtk_window_set_title(GTK_WINDOW(app->island_win), "__tiny_niri_island__");
	gtk_window_set_default_size(GTK_WINDOW(app->island_win), 1280, 670);
	gtk_widget_add_css_class(app->island_win, "di-overlay-win");

	app->island_fixed = gtk_fixed_new();
	app->island_bg_area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->island_bg_area),
		on_island_bg_draw, app, NULL);

	app->island_stack = gtk_stack_new();
	gtk_stack_set_hhomogeneous(GTK_STACK(app->island_stack), FALSE);
	gtk_stack_set_vhomogeneous(GTK_STACK(app->island_stack), FALSE);
	gtk_stack_set_transition_type(GTK_STACK(app->island_stack),
		GTK_STACK_TRANSITION_TYPE_CROSSFADE);
	gtk_stack_set_transition_duration(GTK_STACK(app->island_stack), 170);
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_launcher_page(app), "launcher");
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_connect_page(app), "connect");
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_audio_page(app), "audio");
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_media_page(app), "media");
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_clock_page(app), "clock");
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_power_page(app), "power");
	gtk_stack_add_named(GTK_STACK(app->island_stack), build_wallpaper_page(app), "wallpaper");

	app->island_card = tiny_morph_bin_new(app->island_stack);
	gtk_widget_add_css_class(app->island_card, "di-card-shell");

	gtk_fixed_put(GTK_FIXED(app->island_fixed), app->island_bg_area, 0, 0);
	gtk_fixed_put(GTK_FIXED(app->island_fixed), app->island_card, 0, 0);
	gtk_window_set_child(GTK_WINDOW(app->island_win), app->island_fixed);

	GtkEventController *isl_key = gtk_event_controller_key_new();
	g_signal_connect(isl_key, "key-pressed", G_CALLBACK(on_island_key_pressed), app);
	gtk_widget_add_controller(app->island_win, isl_key);

	/* 3. Desktop Right-Click Win11 Menu */
	app->menu_win = gtk_application_window_new(gtk_app);
	gtk_window_set_decorated(GTK_WINDOW(app->menu_win), FALSE);
	gtk_window_set_hide_on_close(GTK_WINDOW(app->menu_win), TRUE);
	gtk_window_set_title(GTK_WINDOW(app->menu_win), "__tiny_niri_menu__");
	gtk_window_set_default_size(GTK_WINDOW(app->menu_win), 1280, 670);
	gtk_widget_add_css_class(app->menu_win, "di-overlay-win");

	app->menu_fixed = gtk_fixed_new();
	app->menu_bg_area = gtk_drawing_area_new();
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->menu_bg_area),
		on_menu_bg_draw, app, NULL);

	app->menu_card = build_desktop_menu_card(app);
	gtk_widget_add_css_class(app->menu_card, "di-card-shell");
	gtk_widget_set_overflow(app->menu_card, GTK_OVERFLOW_HIDDEN);

	gtk_fixed_put(GTK_FIXED(app->menu_fixed), app->menu_bg_area, 0, 0);
	gtk_fixed_put(GTK_FIXED(app->menu_fixed), app->menu_card, 0, 0);
	gtk_window_set_child(GTK_WINDOW(app->menu_win), app->menu_fixed);

	GtkEventController *menu_key = gtk_event_controller_key_new();
	g_signal_connect(menu_key, "key-pressed", G_CALLBACK(on_menu_key_pressed), app);
	gtk_widget_add_controller(app->menu_win, menu_key);

	app->draw_win = gtk_application_window_new(gtk_app);
	gtk_window_set_decorated(GTK_WINDOW(app->draw_win), FALSE);
	gtk_window_set_hide_on_close(GTK_WINDOW(app->draw_win), TRUE);
	gtk_window_set_title(GTK_WINDOW(app->draw_win), "__tiny_niri_draw__");
	gtk_window_set_default_size(GTK_WINDOW(app->draw_win), 1280, 670);
	gtk_widget_add_css_class(app->draw_win, "di-overlay-win");
	app->draw_fixed = gtk_fixed_new();
	app->draw_card = build_draw_card(app);
	gtk_widget_add_css_class(app->draw_card, "di-card-shell");
	gtk_fixed_put(GTK_FIXED(app->draw_fixed), app->draw_card, 6, 280);
	gtk_window_set_child(GTK_WINDOW(app->draw_win), app->draw_fixed);
	app->draw_x = app->draw_tx = 6.0;
	app->draw_y = app->draw_ty = 280.0;
	app->draw_w = app->draw_tw = 24.0;
	app->draw_h = app->draw_th = 96.0;
	gtk_widget_set_visible(app->draw_win, TRUE);
	gtk_window_present(GTK_WINDOW(app->draw_win));
	sync_draw_widgets(app);

	app->hotkeys_win = gtk_application_window_new(gtk_app);
	gtk_window_set_decorated(GTK_WINDOW(app->hotkeys_win), FALSE);
	gtk_window_set_hide_on_close(GTK_WINDOW(app->hotkeys_win), TRUE);
	gtk_window_set_title(GTK_WINDOW(app->hotkeys_win), "__tiny_niri_hotkeys__");
	gtk_window_set_default_size(GTK_WINDOW(app->hotkeys_win), 1280, 670);
	gtk_widget_add_css_class(app->hotkeys_win, "di-overlay-win");
	app->hotkeys_fixed = gtk_fixed_new();
	app->hotkeys_card = build_hotkeys_card(app);
	gtk_fixed_put(GTK_FIXED(app->hotkeys_fixed), app->hotkeys_card, 370, 65);
	gtk_window_set_child(GTK_WINDOW(app->hotkeys_win), app->hotkeys_fixed);

	GtkGesture *hk_click = gtk_gesture_click_new();
	g_signal_connect(hk_click, "pressed", G_CALLBACK(on_hotkeys_bg_pressed), app);
	gtk_widget_add_controller(app->hotkeys_win, GTK_EVENT_CONTROLLER(hk_click));

	GtkEventController *hk_key = gtk_event_controller_key_new();
	g_signal_connect(hk_key, "key-pressed", G_CALLBACK(on_hotkeys_key_pressed), app);
	gtk_widget_add_controller(app->hotkeys_win, hk_key);

	g_timeout_add(350, show_hotkeys_startup_cb, app);

	connect_ipc(app);
	ipc_send(app, "GET_OUT\n");
	update_network_fallback(app);
	on_status_tick(app);
	g_timeout_add_seconds(1, on_status_tick, app);

	gtk_window_present(GTK_WINDOW(app->bar_win));
	if (app->prewarm_id == 0) {
		app->prewarm_id = g_idle_add(prewarm_launcher_icons_idle, app);
	}
}

static void on_shutdown(GtkApplication *gtk_app, gpointer user_data) {
	(void)gtk_app;
	struct bar_app *app = user_data;
	if (app->prewarm_id) {
		g_source_remove(app->prewarm_id);
		app->prewarm_id = 0;
	}
	g_clear_object(&app->css_provider);
	g_clear_object(&app->h_arch);
	g_clear_object(&app->h_bt);
	g_clear_object(&app->h_wifi);
	g_clear_object(&app->h_bat);
	g_clear_object(&app->h_search);
	g_clear_object(&app->h_hp);
	stop_media_eq_capture(app);
	g_clear_object(&app->h_power);
	g_clear_object(&app->h_play);
	g_clear_object(&app->h_pause);
	g_clear_object(&app->h_vol);
	g_clear_object(&app->h_mute);
	g_clear_object(&app->h_moon);
	g_clear_object(&app->h_sun);
	for (int i = 0; i < MAX_WORKSPACES; i++) {
		if (app->surf_ws_inactive[i]) {
			cairo_surface_destroy(app->surf_ws_inactive[i]);
			app->surf_ws_inactive[i] = NULL;
		}
		if (app->surf_ws_active[i]) {
			cairo_surface_destroy(app->surf_ws_active[i]);
			app->surf_ws_active[i] = NULL;
		}
	}
}

int main(int argc, char *argv[]) {
	signal(SIGPIPE, SIG_IGN);
	setenv("GDK_BACKEND", "wayland", 1);
	g_set_prgname("org.tinyniri.shell");

	struct bar_app app = {
		.num_workspaces = 1,
		.active_ws = 0,
		.hover_ws = -1,
		.bt_connected = true,
		.ipc_fd = -1,
		.eq_fd = -1,
	};
	for (int i = 0; i < EQ_BARS; i++) {
		app.eq_bars[i] = 0.16;
		app.eq_target[i] = 0.16;
	}
	resolve_assets_dir(&app);

	GtkApplication *gtk_app = gtk_application_new(
		"org.tinyniri.shell", G_APPLICATION_NON_UNIQUE);
	g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), &app);
	g_signal_connect(gtk_app, "shutdown", G_CALLBACK(on_shutdown), &app);

	int status = g_application_run(G_APPLICATION(gtk_app), argc, argv);

	if (app.ipc_chan) g_io_channel_unref(app.ipc_chan);
	if (app.ipc_fd >= 0) close(app.ipc_fd);
	if (app.ipc_buf) g_string_free(app.ipc_buf, TRUE);
	if (app.pending_wins) g_ptr_array_free(app.pending_wins, TRUE);
	g_free(app.last_wins_sig);
	g_object_unref(gtk_app);
	return status;
}
