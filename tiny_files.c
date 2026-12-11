#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <cairo.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <librsvg/rsvg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static bool is_zh_locale(void) {
	static int cached = -1;
	if (cached >= 0) return cached != 0;
	const char *l = getenv("LC_ALL");
	if (!l || !l[0]) l = getenv("LC_MESSAGES");
	if (!l || !l[0]) l = getenv("LANG");
	cached = (l && strncmp(l, "zh", 2) == 0) ? 1 : 0;
	return cached != 0;
}
#define TR(zh, en) (is_zh_locale() ? (zh) : (en))

struct file_entry {
	char *name;
	char *full_path;
	bool is_dir;
	bool is_hidden;
	off_t size;
	time_t mtime;
};

struct thumb_job {
	GtkWidget *slot;
	char *path;
};

static void free_thumb_job(gpointer data) {
	struct thumb_job *j = data;
	g_clear_object(&j->slot);
	g_free(j->path);
	g_free(j);
}

struct files_app {
	GtkApplication *gtk_app;
	GtkWidget *win;
	GtkWidget *path_entry;
	GtkWidget *search_entry;
	GtkWidget *back_btn;
	GtkWidget *fwd_btn;
	GtkWidget *up_btn;
	GtkWidget *hidden_btn;
	GtkWidget *listbox;
	GtkWidget *status_lbl;
	GtkWidget *clip_lbl;
	GtkWidget *ctx_popover;
	GtkWidget *ctx_stack;
	GtkCssProvider *css_prov;
	GtkWidget *sidebar_box;
	GtkWidget *pick_apply_btn;
	GtkWidget *pick_clear_btn;
	GtkWidget *list_scroll;
	GtkWidget *rb_area;
	bool rb_active;
	double rb_x0, rb_y0, rb_x1, rb_y1;

	char *cwd;
	GPtrArray *history;
	int hist_idx;
	bool show_hidden;
	bool pick_image;

	GPtrArray *entries;
	GPtrArray *clipboard_paths;
	bool clipboard_cut;
	GPtrArray *thumb_jobs;
	guint thumb_idx;
	guint thumb_idle_id;

	char *context_target_path;
};

static const char *SVG_BACK =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M15 18l-6-6 6-6'/></svg>";
static const char *SVG_FWD =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M9 18l6-6-6-6'/></svg>";
static const char *SVG_UP =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M12 19V5M5 12l7-7 7 7'/></svg>";
static const char *SVG_REFRESH =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.1' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M21 12a9 9 0 1 1-2.64-6.36'/><polyline points='21 3 21 9 15 9'/></svg>";
static const char *SVG_FOLDER =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='#000'>"
	"<path d='M3 6a2 2 0 0 1 2-2h4.6a2 2 0 0 1 1.6.8l1.2 1.6H19a2 2 0 0 1 2 2v9.6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6z'/></svg>";
static const char *SVG_FILE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z'/>"
	"<polyline points='14 3 14 8 19 8'/></svg>";
static const char *SVG_HOME =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M3 10.5L12 3l9 7.5V20a1 1 0 0 1-1 1h-5.5v-6h-5v6H4a1 1 0 0 1-1-1z'/></svg>";
static const char *SVG_NEW_DIR =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z'/>"
	"<path d='M12 10v6M9 13h6'/></svg>";
static const char *SVG_NEW_FILE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z'/>"
	"<path d='M14 3v5h5M12 11v6M9 14h6'/></svg>";
static const char *SVG_EYE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M2 12s3.8-6.5 10-6.5S22 12 22 12s-3.8 6.5-10 6.5S2 12 2 12z'/>"
	"<circle cx='12' cy='12' r='2.8'/></svg>";
static const char *SVG_TERM =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<polyline points='5 8 10 12 5 16'/><line x1='12' y1='16' x2='19' y2='16'/></svg>";
static const char *SVG_PASTE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'>"
	"<rect x='8' y='2' width='8' height='4' rx='1'/>"
	"<path d='M16 4h2a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h2'/></svg>";
static const char *SVG_CLOSE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
	"stroke='#000' stroke-width='2.2' stroke-linecap='round'>"
	"<path d='M6 6l12 12M18 6L6 18'/></svg>";

static void free_file_entry(gpointer data) {
	struct file_entry *e = data;
	g_free(e->name);
	g_free(e->full_path);
	g_free(e);
}

static bool is_image_filename(const char *name) {
	if (!name) return false;
	const char *dot = strrchr(name, '.');
	if (!dot || !dot[1]) return false;
	return g_ascii_strcasecmp(dot, ".png") == 0 ||
		g_ascii_strcasecmp(dot, ".jpg") == 0 ||
		g_ascii_strcasecmp(dot, ".jpeg") == 0 ||
		g_ascii_strcasecmp(dot, ".webp") == 0 ||
		g_ascii_strcasecmp(dot, ".bmp") == 0 ||
		g_ascii_strcasecmp(dot, ".gif") == 0;
}

static void on_svg_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
		gpointer user_data) {
	(void)user_data;
	RsvgHandle *h = g_object_get_data(G_OBJECT(area), "svg-handle");
	const double *rgb = g_object_get_data(G_OBJECT(area), "svg-rgb");
	if (!h || !rgb || width <= 0 || height <= 0) return;
	RsvgRectangle vp = {0.0, 0.0, (double)width, (double)height};
	cairo_push_group(cr);
	GError *err = NULL;
	if (rsvg_handle_render_document(h, cr, &vp, &err)) {
		cairo_set_operator(cr, CAIRO_OPERATOR_IN);
		cairo_set_source_rgba(cr, rgb[0], rgb[1], rgb[2], 1.0);
		cairo_paint(cr);
	} else if (err) {
		g_error_free(err);
	}
	cairo_pop_group_to_source(cr);
	cairo_paint(cr);
}

static const double RGB_FG[3] = {0.90, 0.93, 0.96};
static const double RGB_MUTED[3] = {0.60, 0.66, 0.71};
static const double RGB_PRIMARY[3] = {0.58, 0.87, 0.96};

static GtkWidget *make_svg_icon(const char *svg_txt, int size, const double rgb[3]) {
	GtkWidget *da = gtk_drawing_area_new();
	gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(da), size);
	gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(da), size);
	gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
	gtk_widget_set_halign(da, GTK_ALIGN_CENTER);
	GError *err = NULL;
	RsvgHandle *h = rsvg_handle_new_from_data((const guint8 *)svg_txt, strlen(svg_txt), &err);
	if (err) g_error_free(err);
	if (h) g_object_set_data_full(G_OBJECT(da), "svg-handle", h, g_object_unref);
	g_object_set_data(G_OBJECT(da), "svg-rgb", (gpointer)rgb);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), on_svg_draw, NULL, NULL);
	return da;
}

static void navigate_to(struct files_app *app, const char *path, bool record_history);
static void reload_directory(struct files_app *app);

static char *expand_path(const char *raw) {
	if (!raw || !raw[0]) return g_strdup(g_get_home_dir());
	if (raw[0] == '~' && (raw[1] == '\0' || raw[1] == '/')) {
		return g_build_filename(g_get_home_dir(), raw + 1, NULL);
	}
	return g_strdup(raw);
}

static int compare_entries(gconstpointer a, gconstpointer b) {
	const struct file_entry *ea = *(const struct file_entry *const *)a;
	const struct file_entry *eb = *(const struct file_entry *const *)b;
	if (ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
	return g_utf8_collate(ea->name, eb->name);
}

static void format_size(off_t sz, char *buf, size_t len) {
	if (sz < 1024) {
		snprintf(buf, len, "%ld B", (long)sz);
	} else if (sz < 1024 * 1024) {
		snprintf(buf, len, "%.1f KB", (double)sz / 1024.0);
	} else if (sz < 1024L * 1024L * 1024L) {
		snprintf(buf, len, "%.1f MB", (double)sz / (1024.0 * 1024.0));
	} else {
		snprintf(buf, len, "%.2f GB", (double)sz / (1024.0 * 1024.0 * 1024.0));
	}
}

static GPtrArray *collect_selected_paths(struct files_app *app) {
	GPtrArray *out = g_ptr_array_new_with_free_func(g_free);
	GList *sel = gtk_list_box_get_selected_rows(GTK_LIST_BOX(app->listbox));
	for (GList *l = sel; l; l = l->next) {
		GtkListBoxRow *row = GTK_LIST_BOX_ROW(l->data);
		const char *p = g_object_get_data(G_OBJECT(row), "entry-path");
		if (p) g_ptr_array_add(out, g_strdup(p));
	}
	g_list_free(sel);
	if (out->len == 0 && app->context_target_path) {
		g_ptr_array_add(out, g_strdup(app->context_target_path));
	}
	return out;
}

static void update_status_bar(struct files_app *app) {
	GList *sel = gtk_list_box_get_selected_rows(GTK_LIST_BOX(app->listbox));
	guint nsel = g_list_length(sel);
	bool sel_is_img = false;
	if (app->pick_image && sel) {
		GtkListBoxRow *r = GTK_LIST_BOX_ROW(sel->data);
		const char *p = g_object_get_data(G_OBJECT(r), "entry-path");
		if (p && !g_file_test(p, G_FILE_TEST_IS_DIR) && is_image_filename(p)) {
			sel_is_img = true;
		}
	}
	g_list_free(sel);

	    char sbuf[128];
    if (app->pick_image) {
        snprintf(sbuf, sizeof(sbuf),
                 "%u items · Double-click image or click \"Set Wallpaper\"",
                 app->entries->len);
    } else if (nsel > 0) {
        snprintf(sbuf, sizeof(sbuf),
                 "%u items · %u selected",
                 app->entries->len, nsel);
    } else {
        snprintf(sbuf, sizeof(sbuf),
                 "%u items",
                 app->entries->len);
    }
    gtk_label_set_text(GTK_LABEL(app->status_lbl), sbuf);

    if (app->pick_apply_btn) {
        gtk_widget_set_sensitive(app->pick_apply_btn, sel_is_img);
    }

    if (app->clipboard_paths->len > 0) {
        char cbuf[128];
        snprintf(cbuf, sizeof(cbuf),
                 "%s %u items (Ctrl+V to paste)",
                 app->clipboard_cut ? "Cut" : "Copied",
                 app->clipboard_paths->len);
        gtk_label_set_text(GTK_LABEL(app->clip_lbl), cbuf);
    } else {
        gtk_label_set_text(GTK_LABEL(app->clip_lbl),
                           "Ctrl+C/X/V · F2 Rename · Del Trash");
    }
}

static void set_clipboard_items(struct files_app *app, bool is_cut) {
	GPtrArray *sel = collect_selected_paths(app);
	if (sel->len == 0) {
		g_ptr_array_free(sel, TRUE);
		return;
	}
	g_ptr_array_set_size(app->clipboard_paths, 0);
	GString *txt = g_string_new("");
	for (guint i = 0; i < sel->len; i++) {
		const char *p = g_ptr_array_index(sel, i);
		g_ptr_array_add(app->clipboard_paths, g_strdup(p));
		if (i > 0) g_string_append_c(txt, '\n');
		g_string_append(txt, p);
	}
	app->clipboard_cut = is_cut;

	GdkClipboard *cb = gdk_display_get_clipboard(gdk_display_get_default());
	if (cb) gdk_clipboard_set_text(cb, txt->str);
	g_string_free(txt, TRUE);
	g_ptr_array_free(sel, TRUE);
	update_status_bar(app);
}

static char *make_unique_dest_path(const char *dir, const char *base_name) {
	char *candidate = g_build_filename(dir, base_name, NULL);
	if (!g_file_test(candidate, G_FILE_TEST_EXISTS)) return candidate;
	g_free(candidate);

	const char *dot = strrchr(base_name, '.');
	char *stem = NULL;
	const char *ext = "";
	if (dot && dot != base_name) {
		stem = g_strndup(base_name, (gsize)(dot - base_name));
		ext = dot;
	} else {
		stem = g_strdup(base_name);
	}

	for (int n = 1; n < 999; n++) {
		char *alt_name = (n == 1)
			? g_strdup_printf("%s (副本)%s", stem, ext)
			: g_strdup_printf("%s (副本 %d)%s", stem, n, ext);
		candidate = g_build_filename(dir, alt_name, NULL);
		g_free(alt_name);
		if (!g_file_test(candidate, G_FILE_TEST_EXISTS)) {
			g_free(stem);
			return candidate;
		}
		g_free(candidate);
	}
	g_free(stem);
	return g_build_filename(dir, base_name, NULL);
}

static void paste_clipboard_items(struct files_app *app) {
	if (app->clipboard_paths->len == 0) return;

	for (guint i = 0; i < app->clipboard_paths->len; i++) {
		const char *src = g_ptr_array_index(app->clipboard_paths, i);
		if (!g_file_test(src, G_FILE_TEST_EXISTS)) continue;

		char *base = g_path_get_basename(src);
		char *dst = make_unique_dest_path(app->cwd, base);
		g_free(base);

		if (app->clipboard_cut) {
			/* Avoid moving a folder into itself */
			size_t slen = strlen(src);
			if (strncmp(dst, src, slen) == 0 && (dst[slen] == '/' || dst[slen] == '\0')) {
				g_free(dst);
				continue;
			}
			const char *argv[] = {"mv", "-n", "--", src, dst, NULL};
			g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
		} else {
			const char *argv[] = {"cp", "-a", "--", src, dst, NULL};
			g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
		}
		g_free(dst);
	}

	if (app->clipboard_cut) {
		g_ptr_array_set_size(app->clipboard_paths, 0);
		app->clipboard_cut = false;
	}
	reload_directory(app);
}

static void delete_selected_items(struct files_app *app, bool permanent) {
	GPtrArray *sel = collect_selected_paths(app);
	if (sel->len == 0) {
		g_ptr_array_free(sel, TRUE);
		return;
	}
	for (guint i = 0; i < sel->len; i++) {
		const char *p = g_ptr_array_index(sel, i);
		if (!permanent) {
			GFile *gf = g_file_new_for_path(p);
			GError *err = NULL;
			if (!g_file_trash(gf, NULL, &err)) {
				g_clear_error(&err);
				const char *argv[] = {"rm", "-rf", "--", p, NULL};
				g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
			}
			g_object_unref(gf);
		} else {
			const char *argv[] = {"rm", "-rf", "--", p, NULL};
			g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
		}
	}
	g_ptr_array_free(sel, TRUE);
	reload_directory(app);
}

struct prompt_ctx {
	struct files_app *app;
	GtkWidget *dialog;
	GtkWidget *entry;
	int mode; /* 0 = rename, 1 = mkdir, 2 = touch */
	char *target_path;
};

static void free_prompt_ctx(struct prompt_ctx *ctx) {
	g_free(ctx->target_path);
	g_free(ctx);
}

static void on_prompt_confirm(GtkWidget *w, gpointer user_data) {
	(void)w;
	struct prompt_ctx *ctx = user_data;
	const char *txt = gtk_editable_get_text(GTK_EDITABLE(ctx->entry));
	if (txt && txt[0] && strchr(txt, '/') == NULL && strcmp(txt, ".") != 0 && strcmp(txt, "..") != 0) {
		if (ctx->mode == 0 && ctx->target_path) {
			char *dir = g_path_get_dirname(ctx->target_path);
			char *new_path = g_build_filename(dir, txt, NULL);
			if (strcmp(ctx->target_path, new_path) != 0 &&
					!g_file_test(new_path, G_FILE_TEST_EXISTS)) {
				rename(ctx->target_path, new_path);
			}
			g_free(new_path);
			g_free(dir);
		} else if (ctx->mode == 1) {
			char *p = g_build_filename(ctx->app->cwd, txt, NULL);
			mkdir(p, 0755);
			g_free(p);
		} else if (ctx->mode == 2) {
			char *p = g_build_filename(ctx->app->cwd, txt, NULL);
			if (!g_file_test(p, G_FILE_TEST_EXISTS)) {
				FILE *fp = fopen(p, "w");
				if (fp) fclose(fp);
			}
			g_free(p);
		}
	}
	struct files_app *app = ctx->app;
	gtk_window_destroy(GTK_WINDOW(ctx->dialog));
	free_prompt_ctx(ctx);
	reload_directory(app);
}

static void on_prompt_cancel(GtkWidget *w, gpointer user_data) {
	(void)w;
	struct prompt_ctx *ctx = user_data;
	gtk_window_destroy(GTK_WINDOW(ctx->dialog));
	free_prompt_ctx(ctx);
}

static gboolean on_prompt_key(GtkEventControllerKey *ctrl, guint keyval, guint keycode,
		GdkModifierType state, gpointer user_data) {
	(void)ctrl; (void)keycode; (void)state;
	if (keyval == GDK_KEY_Escape) {
		on_prompt_cancel(NULL, user_data);
		return TRUE;
	}
	return FALSE;
}

static void show_name_prompt(struct files_app *app, const char *title,
		const char *initial_txt, int mode, const char *target_path) {
	struct prompt_ctx *ctx = g_new0(struct prompt_ctx, 1);
	ctx->app = app;
	ctx->mode = mode;
	ctx->target_path = g_strdup(target_path);

	ctx->dialog = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(ctx->dialog), title);
	gtk_window_set_transient_for(GTK_WINDOW(ctx->dialog), GTK_WINDOW(app->win));
	gtk_window_set_modal(GTK_WINDOW(ctx->dialog), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(ctx->dialog), 340, 125);
	gtk_widget_add_css_class(ctx->dialog, "tf-win");

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(box, 16);
	gtk_widget_set_margin_end(box, 16);
	gtk_widget_set_margin_top(box, 14);
	gtk_widget_set_margin_bottom(box, 14);

	GtkWidget *lbl = gtk_label_new(title);
	gtk_widget_set_halign(lbl, GTK_ALIGN_START);
	gtk_widget_add_css_class(lbl, "tf-title");

	ctx->entry = gtk_entry_new();
	gtk_widget_add_css_class(ctx->entry, "tf-entry");
	if (initial_txt) gtk_editable_set_text(GTK_EDITABLE(ctx->entry), initial_txt);
	g_signal_connect(ctx->entry, "activate", G_CALLBACK(on_prompt_confirm), ctx);

	GtkWidget *btns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(btns, GTK_ALIGN_END);
	GtkWidget *cancel_b = gtk_button_new_with_label("取消");
	gtk_widget_add_css_class(cancel_b, "tf-chip");
	g_signal_connect(cancel_b, "clicked", G_CALLBACK(on_prompt_cancel), ctx);
	GtkWidget *ok_b = gtk_button_new_with_label("确定");
	gtk_widget_add_css_class(ok_b, "tf-chip-primary");
	g_signal_connect(ok_b, "clicked", G_CALLBACK(on_prompt_confirm), ctx);

	gtk_box_append(GTK_BOX(btns), cancel_b);
	gtk_box_append(GTK_BOX(btns), ok_b);
	gtk_box_append(GTK_BOX(box), lbl);
	gtk_box_append(GTK_BOX(box), ctx->entry);
	gtk_box_append(GTK_BOX(box), btns);
	gtk_window_set_child(GTK_WINDOW(ctx->dialog), box);

	GtkEventController *kc = gtk_event_controller_key_new();
	g_signal_connect(kc, "key-pressed", G_CALLBACK(on_prompt_key), ctx);
	gtk_widget_add_controller(ctx->dialog, kc);

	gtk_window_present(GTK_WINDOW(ctx->dialog));
	gtk_widget_grab_focus(ctx->entry);
}

static void rename_selected_item(struct files_app *app) {
	GPtrArray *sel = collect_selected_paths(app);
	if (sel->len == 0) {
		g_ptr_array_free(sel, TRUE);
		return;
	}
	const char *p = g_ptr_array_index(sel, 0);
	char *base = g_path_get_basename(p);
	show_name_prompt(app, TR("重命名", "Rename"), base, 0, p);
	g_free(base);
	g_ptr_array_free(sel, TRUE);
}

static void emit_picked_wallpaper(struct files_app *app, const char *path) {
	if (path && path[0]) {
		printf("SELECTED:%s\n", path);
	} else {
		printf("CLEAR\n");
	}
	fflush(stdout);
	if (app->win) gtk_window_close(GTK_WINDOW(app->win));
}

static void on_pick_apply_clicked(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	GList *sel = gtk_list_box_get_selected_rows(GTK_LIST_BOX(app->listbox));
	if (sel) {
		GtkListBoxRow *r = GTK_LIST_BOX_ROW(sel->data);
		const char *p = g_object_get_data(G_OBJECT(r), "entry-path");
		if (p && !g_file_test(p, G_FILE_TEST_IS_DIR) && is_image_filename(p)) {
			emit_picked_wallpaper(app, p);
		}
	}
	g_list_free(sel);
}

static void on_pick_clear_clicked(GtkButton *b, gpointer d) {
	(void)b;
	emit_picked_wallpaper(d, NULL);
}

static void open_entry(struct files_app *app, const char *path) {
	if (!path) return;
	if (g_file_test(path, G_FILE_TEST_IS_DIR)) {
		navigate_to(app, path, true);
		return;
	}
	if (app->pick_image) {
		if (is_image_filename(path)) {
			emit_picked_wallpaper(app, path);
		}
		return;
	}
	const char *argv[] = {"xdg-open", path, NULL};
	g_spawn_async(app->cwd, (char **)argv, NULL,
		G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL, NULL, NULL, NULL);
}

static void on_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer user_data) {
	(void)box;
	struct files_app *app = user_data;
	const char *p = g_object_get_data(G_OBJECT(row), "entry-path");
	if (p) open_entry(app, p);
}

static void on_list_selected_changed(GtkListBox *box, gpointer user_data) {
	(void)box;
	update_status_bar(user_data);
}

static void on_row_right_click(GtkGestureClick *gesture, int n_press, double x, double y,
		gpointer user_data) {
	(void)n_press;
	struct files_app *app = user_data;
	GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
	GtkListBoxRow *row = gtk_list_box_get_row_at_y(GTK_LIST_BOX(app->listbox), (int)y);
	g_free(app->context_target_path);
	app->context_target_path = NULL;
	if (row) {
		const char *p = g_object_get_data(G_OBJECT(row), "entry-path");
		if (p) app->context_target_path = g_strdup(p);
		if (!gtk_list_box_row_is_selected(row)) {
			gtk_list_box_unselect_all(GTK_LIST_BOX(app->listbox));
			gtk_list_box_select_row(GTK_LIST_BOX(app->listbox), row);
		}
	} else {
		gtk_list_box_unselect_all(GTK_LIST_BOX(app->listbox));
	}
	if (app->ctx_stack) {
		gtk_stack_set_visible_child_name(GTK_STACK(app->ctx_stack), row ? "item" : "empty");
	}
	graphene_point_t pt = GRAPHENE_POINT_INIT((float)x, (float)y);
	graphene_point_t dst_pt = GRAPHENE_POINT_INIT(0.0f, 0.0f);
	GtkWidget *parent = gtk_widget_get_parent(app->ctx_popover);
	if (parent && gtk_widget_compute_point(w, parent, &pt, &dst_pt)) {
		GdkRectangle rect = {(int)dst_pt.x, (int)dst_pt.y, 1, 1};
		gtk_popover_set_pointing_to(GTK_POPOVER(app->ctx_popover), &rect);
	} else {
		GdkRectangle rect = {(int)x, (int)y, 1, 1};
		gtk_popover_set_pointing_to(GTK_POPOVER(app->ctx_popover), &rect);
	}
	gtk_popover_popup(GTK_POPOVER(app->ctx_popover));
	gtk_widget_add_css_class(app->ctx_popover, "tf-pop-open");
}

static gboolean filter_list_row(GtkListBoxRow *row, gpointer user_data) {
	struct files_app *app = user_data;
	const char *q = gtk_editable_get_text(GTK_EDITABLE(app->search_entry));
	if (!q || !q[0]) return TRUE;
	const char *name = g_object_get_data(G_OBJECT(row), "entry-name");
	if (!name) return FALSE;
	char *nlo = g_utf8_strdown(name, -1);
	char *qlo = g_utf8_strdown(q, -1);
	bool match = (strstr(nlo, qlo) != NULL);
	g_free(nlo);
	g_free(qlo);
	return match;
}

static gboolean load_thumb_idle(gpointer user_data) {
	struct files_app *app = user_data;
	if (!app->thumb_jobs || app->thumb_idx >= app->thumb_jobs->len) {
		app->thumb_idle_id = 0;
		return G_SOURCE_REMOVE;
	}
	int batch = 0;
	while (batch < 2 && app->thumb_idx < app->thumb_jobs->len) {
		struct thumb_job *job = g_ptr_array_index(app->thumb_jobs, app->thumb_idx++);
		if (!job || !job->slot || !job->path || !gtk_widget_get_parent(job->slot)) continue;
		GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(job->path, 44, 28, TRUE, NULL);
		if (pb) {
			GdkPixbuf *rot = gdk_pixbuf_apply_embedded_orientation(pb);
			GdkPixbuf *use = rot ? rot : pb;
			int pw = gdk_pixbuf_get_width(use);
			int ph = gdk_pixbuf_get_height(use);
			int n_ch = gdk_pixbuf_get_n_channels(use);
			int rstr = gdk_pixbuf_get_rowstride(use);
			GdkTexture *tex = NULL;
			if (pw > 0 && ph > 0 && (n_ch == 3 || n_ch == 4)) {
				GBytes *bytes = g_bytes_new(gdk_pixbuf_read_pixels(use), (gsize)rstr * (gsize)ph);
				tex = gdk_memory_texture_new(pw, ph,
					(n_ch == 4) ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8,
					bytes, (gsize)rstr);
				g_bytes_unref(bytes);
			}
			if (tex) {
				GtkWidget *old = gtk_widget_get_first_child(job->slot);
				while (old) {
					GtkWidget *nxt = gtk_widget_get_next_sibling(old);
					gtk_box_remove(GTK_BOX(job->slot), old);
					old = nxt;
				}
				GtkWidget *pic = gtk_picture_new_for_paintable(GDK_PAINTABLE(tex));
				gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
				gtk_widget_set_size_request(pic, 40, 28);
				gtk_widget_add_css_class(pic, "tf-thumb");
				gtk_widget_set_overflow(pic, GTK_OVERFLOW_HIDDEN);
				gtk_box_append(GTK_BOX(job->slot), pic);
				g_object_unref(tex);
			}
			if (rot) g_object_unref(rot);
			g_object_unref(pb);
		}
		batch++;
	}
	if (app->thumb_idx >= app->thumb_jobs->len) {
		app->thumb_idle_id = 0;
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

static void populate_list(struct files_app *app) {
	if (app->thumb_idle_id) {
		g_source_remove(app->thumb_idle_id);
		app->thumb_idle_id = 0;
	}
	g_ptr_array_set_size(app->thumb_jobs, 0);
	app->thumb_idx = 0;
	gtk_list_box_remove_all(GTK_LIST_BOX(app->listbox));

	for (guint i = 0; i < app->entries->len; i++) {
		struct file_entry *e = g_ptr_array_index(app->entries, i);
		GtkWidget *row_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		gtk_widget_add_css_class(row_box, "tf-row");

		bool is_img = (!e->is_dir && is_image_filename(e->name));
		GtkWidget *ico_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_widget_set_size_request(ico_slot, is_img ? 40 : 22, is_img ? 28 : 20);
		gtk_widget_set_valign(ico_slot, GTK_ALIGN_CENTER);
		gtk_widget_set_halign(ico_slot, GTK_ALIGN_CENTER);
		GtkWidget *ico = make_svg_icon(e->is_dir ? SVG_FOLDER : SVG_FILE, 17,
			e->is_dir ? RGB_PRIMARY : RGB_MUTED);
		gtk_widget_set_halign(ico, GTK_ALIGN_CENTER);
		gtk_box_append(GTK_BOX(ico_slot), ico);
		if (is_img) {
			struct thumb_job *job = g_new0(struct thumb_job, 1);
			job->slot = g_object_ref(ico_slot);
			job->path = g_strdup(e->full_path);
			g_ptr_array_add(app->thumb_jobs, job);
		}

		GtkWidget *name_lbl = gtk_label_new(e->name);
		gtk_widget_set_hexpand(name_lbl, TRUE);
		gtk_widget_set_halign(name_lbl, GTK_ALIGN_START);
		gtk_label_set_ellipsize(GTK_LABEL(name_lbl), PANGO_ELLIPSIZE_MIDDLE);
		gtk_widget_add_css_class(name_lbl, "tf-row-name");

		char sz_buf[32] = "--";
		if (!e->is_dir) format_size(e->size, sz_buf, sizeof(sz_buf));
		GtkWidget *sz_lbl = gtk_label_new(sz_buf);
		gtk_widget_set_size_request(sz_lbl, 76, -1);
		gtk_widget_set_halign(sz_lbl, GTK_ALIGN_END);
		gtk_widget_add_css_class(sz_lbl, "tf-row-meta");

		char dt_buf[32] = "";
		struct tm tm_m;
		if (localtime_r(&e->mtime, &tm_m)) {
			strftime(dt_buf, sizeof(dt_buf), "%m-%d %H:%M", &tm_m);
		}
		GtkWidget *dt_lbl = gtk_label_new(dt_buf);
		gtk_widget_set_size_request(dt_lbl, 92, -1);
		gtk_widget_set_halign(dt_lbl, GTK_ALIGN_END);
		gtk_widget_add_css_class(dt_lbl, "tf-row-meta");

		gtk_box_append(GTK_BOX(row_box), ico_slot);
		gtk_box_append(GTK_BOX(row_box), name_lbl);
		gtk_box_append(GTK_BOX(row_box), sz_lbl);
		gtk_box_append(GTK_BOX(row_box), dt_lbl);

		GtkWidget *row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), row_box);
		g_object_set_data_full(G_OBJECT(row), "entry-path", g_strdup(e->full_path), g_free);
		g_object_set_data_full(G_OBJECT(row), "entry-name", g_strdup(e->name), g_free);
		gtk_list_box_append(GTK_LIST_BOX(app->listbox), row);
	}
	if (app->thumb_jobs->len > 0) {
		app->thumb_idle_id = g_idle_add(load_thumb_idle, app);
	}
	update_status_bar(app);
}

static void reload_directory(struct files_app *app) {
	g_ptr_array_set_size(app->entries, 0);
	DIR *dp = opendir(app->cwd);
	if (dp) {
		struct dirent *de;
		while ((de = readdir(dp)) != NULL) {
			if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
			bool hidden = (de->d_name[0] == '.');
			if (hidden && !app->show_hidden) continue;

			char *full = g_build_filename(app->cwd, de->d_name, NULL);
			struct stat st;
			if (lstat(full, &st) != 0) {
				g_free(full);
				continue;
			}
			bool is_dir = S_ISDIR(st.st_mode);
			if (S_ISLNK(st.st_mode)) {
				struct stat st2;
				if (stat(full, &st2) == 0 && S_ISDIR(st2.st_mode)) is_dir = true;
			}
			if (app->pick_image && !is_dir && !is_image_filename(de->d_name)) {
				g_free(full);
				continue;
			}
			struct file_entry *e = g_new0(struct file_entry, 1);
			e->name = g_strdup(de->d_name);
			e->full_path = full;
			e->is_dir = is_dir;
			e->is_hidden = hidden;
			e->size = st.st_size;
			e->mtime = st.st_mtime;
			g_ptr_array_add(app->entries, e);
		}
		closedir(dp);
	}
	g_ptr_array_sort(app->entries, compare_entries);
	populate_list(app);
}

static void update_nav_buttons(struct files_app *app) {
	gtk_widget_set_sensitive(app->back_btn, app->hist_idx > 0);
	gtk_widget_set_sensitive(app->fwd_btn,
		app->hist_idx >= 0 && app->hist_idx < (int)app->history->len - 1);
	gtk_widget_set_sensitive(app->up_btn, strcmp(app->cwd, "/") != 0);
}

static void navigate_to(struct files_app *app, const char *path, bool record_history) {
	char *raw = expand_path(path);
	char *norm = g_canonicalize_filename(raw, NULL);
	g_free(raw);
	if (!g_file_test(norm, G_FILE_TEST_IS_DIR)) {
		g_free(norm);
		return;
	}
	g_free(app->cwd);
	app->cwd = norm;
	gtk_editable_set_text(GTK_EDITABLE(app->path_entry), app->cwd);
	gtk_editable_set_text(GTK_EDITABLE(app->search_entry), "");

	if (record_history) {
		if (app->hist_idx >= 0 && app->hist_idx < (int)app->history->len - 1) {
			g_ptr_array_set_size(app->history, (guint)(app->hist_idx + 1));
		}
		if (app->history->len == 0 ||
				strcmp(g_ptr_array_index(app->history, app->history->len - 1), app->cwd) != 0) {
			g_ptr_array_add(app->history, g_strdup(app->cwd));
			app->hist_idx = (int)app->history->len - 1;
		}
	}
	update_nav_buttons(app);
	reload_directory(app);
}

static void on_back_clicked(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	if (app->hist_idx > 0) {
		app->hist_idx--;
		navigate_to(app, g_ptr_array_index(app->history, app->hist_idx), false);
	}
}
static void on_fwd_clicked(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	if (app->hist_idx + 1 < (int)app->history->len) {
		app->hist_idx++;
		navigate_to(app, g_ptr_array_index(app->history, app->hist_idx), false);
	}
}
static void on_up_clicked(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	char *parent = g_path_get_dirname(app->cwd);
	if (parent && strcmp(parent, app->cwd) != 0) navigate_to(app, parent, true);
	g_free(parent);
}
static void on_refresh_clicked(GtkButton *b, gpointer d) {
	(void)b;
	reload_directory(d);
}
static void on_hidden_toggled(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	app->show_hidden = !app->show_hidden;
	if (app->show_hidden) gtk_widget_add_css_class(app->hidden_btn, "tf-btn-active");
	else gtk_widget_remove_css_class(app->hidden_btn, "tf-btn-active");
	reload_directory(app);
}
static void on_mkdir_clicked(GtkButton *b, gpointer d) {
	(void)b;
	show_name_prompt(d, "New Folder", "New Folder", 1, NULL);
}
static void on_newfile_clicked(GtkButton *b, gpointer d) {
	(void)b;
	show_name_prompt(d, "New File", "untitled.txt", 2, NULL);
}
static void on_open_term_clicked(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	const char *argv[] = {"/bin/sh", "-c",
		"if command -v kitty >/dev/null 2>&1; then exec kitty; "
		"elif command -v alacritty >/dev/null 2>&1; then exec alacritty; "
		"elif command -v foot >/dev/null 2>&1; then exec foot; "
		"else exec weston-terminal; fi", NULL};
	g_spawn_async(app->cwd, (char **)argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}
static void on_close_win_clicked(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_window_close(GTK_WINDOW(app->win));
}
static void on_path_activate(GtkEntry *e, gpointer d) {
	navigate_to(d, gtk_editable_get_text(GTK_EDITABLE(e)), true);
}
static void on_search_changed(GtkEditable *e, gpointer d) {
	(void)e;
	struct files_app *app = d;
	gtk_list_box_invalidate_filter(GTK_LIST_BOX(app->listbox));
}

static void on_place_clicked(GtkButton *b, gpointer d) {
	const char *p = g_object_get_data(G_OBJECT(b), "place-path");
	if (p) navigate_to(d, p, true);
}

static void on_ctx_open(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	GPtrArray *sel = collect_selected_paths(app);
	if (sel->len > 0) open_entry(app, g_ptr_array_index(sel, 0));
	g_ptr_array_free(sel, TRUE);
}
static void on_ctx_paste(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	paste_clipboard_items(app);
}

static gboolean on_win_key(GtkEventControllerKey *ctrl, guint keyval, guint keycode,
		GdkModifierType state, gpointer user_data) {
	(void)ctrl; (void)keycode;
	struct files_app *app = user_data;
	GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(app->win));
	bool in_entry = focus && GTK_IS_EDITABLE(focus);
	bool ctrl_mod = (state & GDK_CONTROL_MASK) != 0;
	bool shift_mod = (state & GDK_SHIFT_MASK) != 0;
	bool alt_mod = (state & GDK_ALT_MASK) != 0;

	if (ctrl_mod && (keyval == GDK_KEY_l || keyval == GDK_KEY_L)) {
		gtk_widget_grab_focus(app->path_entry);
		gtk_editable_select_region(GTK_EDITABLE(app->path_entry), 0, -1);
		return TRUE;
	}
	if (ctrl_mod && (keyval == GDK_KEY_f || keyval == GDK_KEY_F)) {
		gtk_widget_grab_focus(app->search_entry);
		return TRUE;
	}
	if (keyval == GDK_KEY_F5) {
		reload_directory(app);
		return TRUE;
	}
	if (ctrl_mod && (keyval == GDK_KEY_h || keyval == GDK_KEY_H)) {
		on_hidden_toggled(NULL, app);
		return TRUE;
	}
	if (ctrl_mod && shift_mod && (keyval == GDK_KEY_N || keyval == GDK_KEY_n)) {
		on_mkdir_clicked(NULL, app);
		return TRUE;
	}
	if (in_entry) {
		if (keyval == GDK_KEY_Escape) {
			gtk_widget_grab_focus(app->listbox);
			return TRUE;
		}
		return FALSE;
	}
	if (app->pick_image && keyval == GDK_KEY_Escape) {
		if (app->win) gtk_window_close(GTK_WINDOW(app->win));
		return TRUE;
	}

	if (ctrl_mod && (keyval == GDK_KEY_c || keyval == GDK_KEY_C)) {
		set_clipboard_items(app, false);
		return TRUE;
	}
	if (ctrl_mod && (keyval == GDK_KEY_x || keyval == GDK_KEY_X)) {
		set_clipboard_items(app, true);
		return TRUE;
	}
	if (ctrl_mod && (keyval == GDK_KEY_v || keyval == GDK_KEY_V)) {
		paste_clipboard_items(app);
		return TRUE;
	}
	if (ctrl_mod && (keyval == GDK_KEY_a || keyval == GDK_KEY_A)) {
		gtk_list_box_select_all(GTK_LIST_BOX(app->listbox));
		return TRUE;
	}
	if (keyval == GDK_KEY_F2) {
		rename_selected_item(app);
		return TRUE;
	}
	if (keyval == GDK_KEY_Delete) {
		delete_selected_items(app, shift_mod);
		return TRUE;
	}
	if (keyval == GDK_KEY_BackSpace) {
		on_up_clicked(NULL, app);
		return TRUE;
	}
	if (alt_mod && keyval == GDK_KEY_Left) {
		on_back_clicked(NULL, app);
		return TRUE;
	}
	if (alt_mod && keyval == GDK_KEY_Right) {
		on_fwd_clicked(NULL, app);
		return TRUE;
	}
	return FALSE;
}

static void on_ctx_select_all(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	gtk_list_box_select_all(GTK_LIST_BOX(app->listbox));
}

static void on_ctx_newdir(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	on_mkdir_clicked(NULL, app);
}

static void on_ctx_newfile(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	on_newfile_clicked(NULL, app);
}

static void on_props_close_clicked(GtkButton *b, gpointer d) {
	(void)b;
	gtk_window_destroy(GTK_WINDOW(d));
}

static void on_ctx_cut(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	set_clipboard_items(app, true);
}

static void on_ctx_copy(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	set_clipboard_items(app, false);
}

static void on_ctx_rename(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	rename_selected_item(app);
}

static void on_ctx_delete(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	delete_selected_items(app, false);
}

static void on_ctx_props(GtkButton *b, gpointer d) {
	(void)b;
	struct files_app *app = d;
	gtk_popover_popdown(GTK_POPOVER(app->ctx_popover));
	const char *target = (app->context_target_path && app->context_target_path[0])
		? app->context_target_path : app->cwd;
	if (!target || !target[0]) return;

	struct stat st;
	if (lstat(target, &st) != 0) return;

	bool is_dir = S_ISDIR(st.st_mode);
	char *bname = g_path_get_basename(target);
	char *dname = g_path_get_dirname(target);

	char size_str[128] = "--";
	if (is_dir) {
		int cnt = 0;
		GDir *gd = g_dir_open(target, 0, NULL);
		if (gd) {
			while (g_dir_read_name(gd)) cnt++;
			g_dir_close(gd);
		}
		snprintf(size_str, sizeof(size_str), "%d 项", cnt);
	} else {
		format_size((uint64_t)st.st_size, size_str, sizeof(size_str));
	}

	struct tm tm_m;
	localtime_r(&st.st_mtime, &tm_m);
	char mtime_str[64];
	strftime(mtime_str, sizeof(mtime_str), "%Y/%m/%d %H:%M:%S", &tm_m);

	char perm_str[16];
	snprintf(perm_str, sizeof(perm_str), "%c%c%c%c%c%c%c%c%c",
		(st.st_mode & S_IRUSR) ? 'r' : '-', (st.st_mode & S_IWUSR) ? 'w' : '-', (st.st_mode & S_IXUSR) ? 'x' : '-',
		(st.st_mode & S_IRGRP) ? 'r' : '-', (st.st_mode & S_IWGRP) ? 'w' : '-', (st.st_mode & S_IXGRP) ? 'x' : '-',
		(st.st_mode & S_IROTH) ? 'r' : '-', (st.st_mode & S_IWOTH) ? 'w' : '-', (st.st_mode & S_IXOTH) ? 'x' : '-');

	GtkWidget *dlg = gtk_window_new();
	gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(app->win));
	gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
	gtk_window_set_decorated(GTK_WINDOW(dlg), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(dlg), 340, -1);
	gtk_widget_add_css_class(dlg, "tf-win");

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_add_css_class(box, "tf-shell");
	gtk_widget_set_margin_start(box, 18);
	gtk_widget_set_margin_end(box, 18);
	gtk_widget_set_margin_top(box, 16);
	gtk_widget_set_margin_bottom(box, 16);

	GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *title = gtk_label_new("属性");
	gtk_widget_set_hexpand(title, TRUE);
	gtk_widget_set_halign(title, GTK_ALIGN_START);
	gtk_widget_add_css_class(title, "tf-title");
	GtkWidget *close_btn = gtk_button_new_with_label("×");
	gtk_widget_add_css_class(close_btn, "tf-chip");
	g_signal_connect(close_btn, "clicked", G_CALLBACK(on_props_close_clicked), dlg);
	gtk_box_append(GTK_BOX(hdr), title);
	gtk_box_append(GTK_BOX(hdr), close_btn);

	GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_set_halign(hero, GTK_ALIGN_CENTER);
	GtkWidget *ico = make_svg_icon(is_dir ? SVG_FOLDER : SVG_FILE, 42, is_dir ? RGB_PRIMARY : RGB_FG);
	GtkWidget *nlbl = gtk_label_new(bname);
	gtk_widget_add_css_class(nlbl, "tf-title");
	GtkWidget *slbl = gtk_label_new(size_str);
	gtk_widget_add_css_class(slbl, "tf-row-meta");
	gtk_box_append(GTK_BOX(hero), ico);
	gtk_box_append(GTK_BOX(hero), nlbl);
	gtk_box_append(GTK_BOX(hero), slbl);

	GtkWidget *info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	char line1[600], line2[128], line3[64];
	snprintf(line1, sizeof(line1), "上级位置:  %s", dname);
	snprintf(line2, sizeof(line2), "修改时间:  %s", mtime_str);
	snprintf(line3, sizeof(line3), "权限模式:  %s", perm_str);
	const char *rows[3] = { line1, line2, line3 };
	for (int i = 0; i < 3; i++) {
		GtkWidget *l = gtk_label_new(rows[i]);
		gtk_widget_set_halign(l, GTK_ALIGN_START);
		gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_MIDDLE);
		gtk_widget_add_css_class(l, "tf-row-meta");
		gtk_box_append(GTK_BOX(info), l);
	}

	gtk_box_append(GTK_BOX(box), hdr);
	gtk_box_append(GTK_BOX(box), hero);
	gtk_box_append(GTK_BOX(box), info);
	gtk_window_set_child(GTK_WINDOW(dlg), box);
	gtk_window_present(GTK_WINDOW(dlg));

	g_free(bname);
	g_free(dname);
}

static GtkWidget *make_icon_btn(const char *svg, const char *tip, GCallback cb, gpointer data) {
	GtkWidget *b = gtk_button_new();
	gtk_widget_add_css_class(b, "tf-icon-btn");
	gtk_widget_set_focus_on_click(b, FALSE);
	gtk_widget_set_tooltip_text(b, tip);
	gtk_button_set_child(GTK_BUTTON(b), make_svg_icon(svg, 16, RGB_FG));
	g_signal_connect(b, "clicked", cb, data);
	return b;
}

static GtkWidget *make_ctx_btn(const char *label, GCallback cb, gpointer data) {
	GtkWidget *b = gtk_button_new_with_label(label);
	gtk_widget_add_css_class(b, "tf-ctx-item");
	gtk_widget_set_halign(b, GTK_ALIGN_FILL);
	g_signal_connect(b, "clicked", cb, data);
	return b;
}

static void add_sidebar_place(struct files_app *app, const char *label, const char *path) {
	if (!g_file_test(path, G_FILE_TEST_IS_DIR)) return;
	GtkWidget *b = gtk_button_new();
	gtk_widget_add_css_class(b, "tf-place");
	gtk_widget_set_focus_on_click(b, FALSE);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_box_append(GTK_BOX(box),
		make_svg_icon(strcmp(path, g_get_home_dir()) == 0 ? SVG_HOME : SVG_FOLDER, 14, RGB_PRIMARY));
	GtkWidget *l = gtk_label_new(label);
	gtk_widget_set_halign(l, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(box), l);
	gtk_button_set_child(GTK_BUTTON(b), box);
	g_object_set_data_full(G_OBJECT(b), "place-path", g_strdup(path), g_free);
	g_signal_connect(b, "clicked", G_CALLBACK(on_place_clicked), app);
	gtk_box_append(GTK_BOX(app->sidebar_box), b);
}

static void on_rb_draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer user_data) {
	(void)area;
	(void)w;
	(void)h;
	struct files_app *app = user_data;
	if (!app->rb_active) return;
	double x = fmin(app->rb_x0, app->rb_x1);
	double y = fmin(app->rb_y0, app->rb_y1);
	double rw = fabs(app->rb_x1 - app->rb_x0);
	double rh = fabs(app->rb_y1 - app->rb_y0);
	if (rw < 2.0 || rh < 2.0) return;

	double r = 6.0;
	if (r > rw * 0.5) r = rw * 0.5;
	if (r > rh * 0.5) r = rh * 0.5;
	cairo_new_sub_path(cr);
	cairo_arc(cr, x + rw - r, y + r, r, -G_PI_2, 0);
	cairo_arc(cr, x + rw - r, y + rh - r, r, 0, G_PI_2);
	cairo_arc(cr, x + r, y + rh - r, r, G_PI_2, G_PI);
	cairo_arc(cr, x + r, y + r, r, G_PI, 1.5 * G_PI);
	cairo_close_path(cr);
	cairo_set_source_rgba(cr, 0.58, 0.87, 0.96, 0.22);
	cairo_fill_preserve(cr);
	cairo_set_source_rgba(cr, 0.58, 0.87, 0.96, 0.72);
	cairo_set_line_width(cr, 1.2);
	cairo_stroke(cr);
}

static void on_rb_drag_begin(GtkGestureDrag *g, double x, double y, gpointer user_data) {
	(void)g;
	struct files_app *app = user_data;
	app->rb_x0 = app->rb_x1 = x;
	app->rb_y0 = app->rb_y1 = y;
	app->rb_active = false;
}

static void on_rb_drag_update(GtkGestureDrag *g, double ox, double oy, gpointer user_data) {
	(void)g;
	struct files_app *app = user_data;
	if (app->pick_image) return;
	if (!app->rb_active && (fabs(ox) > 6.0 || fabs(oy) > 6.0)) {
		app->rb_active = true;
	}
	if (!app->rb_active) return;

	app->rb_x1 = app->rb_x0 + ox;
	app->rb_y1 = app->rb_y0 + oy;

	double x0 = fmin(app->rb_x0, app->rb_x1);
	double y0 = fmin(app->rb_y0, app->rb_y1);
	double x1 = fmax(app->rb_x0, app->rb_x1);
	double y1 = fmax(app->rb_y0, app->rb_y1);

	graphene_point_t p0 = GRAPHENE_POINT_INIT((float)x0, (float)y0);
	graphene_point_t p1 = GRAPHENE_POINT_INIT((float)x1, (float)y1);
	graphene_point_t lp0, lp1;
	if (gtk_widget_compute_point(app->list_scroll, app->listbox, &p0, &lp0) &&
			gtk_widget_compute_point(app->list_scroll, app->listbox, &p1, &lp1)) {
		double sy0 = fmin(lp0.y, lp1.y);
		double sy1 = fmax(lp0.y, lp1.y);
		for (GtkWidget *c = gtk_widget_get_first_child(app->listbox); c;
				c = gtk_widget_get_next_sibling(c)) {
			if (!GTK_IS_LIST_BOX_ROW(c) || !gtk_widget_get_child_visible(c)) continue;
			graphene_rect_t b;
			if (!gtk_widget_compute_bounds(c, app->listbox, &b)) continue;
			bool hit = ((double)b.origin.y + (double)b.size.height >= sy0 &&
				(double)b.origin.y <= sy1);
			if (hit) {
				gtk_list_box_select_row(GTK_LIST_BOX(app->listbox), GTK_LIST_BOX_ROW(c));
			} else {
				gtk_list_box_unselect_row(GTK_LIST_BOX(app->listbox), GTK_LIST_BOX_ROW(c));
			}
		}
	}
	if (app->rb_area) gtk_widget_queue_draw(app->rb_area);
}

static void on_rb_drag_end(GtkGestureDrag *g, double ox, double oy, gpointer user_data) {
	(void)g;
	struct files_app *app = user_data;
	if (app->rb_active) {
		app->rb_active = false;
		if (app->rb_area) gtk_widget_queue_draw(app->rb_area);
	} else if (fabs(ox) <= 6.0 && fabs(oy) <= 6.0 && !app->pick_image) {
		graphene_point_t pt = GRAPHENE_POINT_INIT((float)app->rb_x0, (float)app->rb_y0);
		graphene_point_t lpt;
		if (gtk_widget_compute_point(app->list_scroll, app->listbox, &pt, &lpt)) {
			if (!gtk_list_box_get_row_at_y(GTK_LIST_BOX(app->listbox), (int)lpt.y)) {
				gtk_list_box_unselect_all(GTK_LIST_BOX(app->listbox));
			}
		}
	}
}

static void apply_files_theme_css(struct files_app *app) {
	if (!app->css_prov) return;
	GtkSettings *st = gtk_settings_get_default();
	GtkInterfaceColorScheme cs = GTK_INTERFACE_COLOR_SCHEME_DARK;
	if (st) g_object_get(st, "gtk-interface-color-scheme", &cs, NULL);
	bool light = (cs == GTK_INTERFACE_COLOR_SCHEME_LIGHT);

	char css_buf[4096];
	snprintf(css_buf, sizeof(css_buf),
		"window.tf-win { background: transparent; box-shadow: none; outline: none; border: none; }\n"
		".tf-shell { background-color: %s; color: %s; border-radius: 12px; font-family: 'Source Han Sans CN', 'Adwaita Sans', sans-serif; transition: background-color 220ms ease, color 220ms ease; }\n"
		".tf-toolbar { background-color: %s; padding: 8px 10px; }\n"
		".tf-sidebar { background-color: %s; padding: 10px 8px; min-width: 128px; }\n"
		".tf-icon-btn { background: transparent; border: none; border-radius: 9999px; min-width: 28px; min-height: 28px; padding: 0; transition: background-color 150ms ease; }\n"
		".tf-icon-btn:hover { background-color: %s; }\n"
		".tf-btn-active { background-color: rgba(148,222,245,0.24); }\n"
		".tf-entry { background-color: %s; color: %s; border: none; border-radius: 9999px; padding: 6px 12px; font-size: 13px; box-shadow: none; }\n"
		".tf-place { background: transparent; color: %s; border: none; border-radius: 12px; padding: 7px 10px; font-size: 13px; }\n"
		".tf-place:hover { background-color: %s; }\n"
		".tf-list { background-color: transparent; padding: 6px 10px; }\n"
		".tf-list row { border-radius: 10px; padding: 4px 10px; margin: 1px 0; }\n"
		".tf-list row:hover { background-color: %s; }\n"
		".tf-list row:selected { background-color: rgba(148,222,245,0.28); color: %s; }\n"
		".tf-thumb { border-radius: 6px; }\n"
		".tf-row-name { font-size: 13.5px; color: %s; }\n"
		".tf-row-meta { font-size: 12px; color: %s; font-family: 'JetBrainsMono Nerd Font', monospace; }\n"
		".tf-status { background-color: %s; padding: 6px 14px; font-size: 12px; color: %s; }\n"
		".tf-title { font-size: 14px; font-weight: 700; color: %s; }\n"
		"button.tf-chip { background-image: none; background-color: %s; color: %s; border: none; border-radius: 9999px; padding: 6px 14px; font-size: 12.5px; box-shadow: none; }\n"
		"button.tf-chip:hover { background-color: %s; }\n"
		"button.tf-chip-primary { background-image: none; background-color: #94def5; color: #0b2630; font-weight: 700; border: none; border-radius: 9999px; padding: 6px 14px; font-size: 12.5px; box-shadow: none; }\n"
		"button.tf-chip-primary:hover { background-color: #ade7fa; }\n"
		"button.tf-chip-primary:disabled { opacity: 0.42; }\n"
		"popover.tf-pop > contents { background-color: %s; border-radius: 14px; padding: 6px; border: none; opacity: 0; transform: scale(0.92); transform-origin: 0 0; transition: transform 160ms cubic-bezier(0.2, 0.9, 0.3, 1), opacity 140ms ease; }\n"
		"popover.tf-pop.tf-pop-open > contents { opacity: 1; transform: scale(1.0); }\n"
		".tf-ctx-item { background: transparent; color: %s; border: none; border-radius: 8px; padding: 6px 12px; font-size: 13px; }\n"
		".tf-ctx-item:hover { background-color: %s; }\n",
		light ? "rgba(240, 244, 248, 0.62)" : "rgba(24, 30, 38, 0.50)",
		light ? "#182028" : "#e6edf3",
		light ? "rgba(232, 237, 242, 0.52)" : "rgba(18, 23, 30, 0.42)",
		light ? "rgba(230, 235, 240, 0.44)" : "rgba(18, 23, 30, 0.36)",
		light ? "rgba(0,0,0,0.08)" : "rgba(255,255,255,0.09)",
		light ? "rgba(0,0,0,0.07)" : "rgba(255,255,255,0.08)",
		light ? "#182028" : "#e6edf3",
		light ? "#25303b" : "#cdd6df",
		light ? "rgba(0,0,0,0.06)" : "rgba(255,255,255,0.07)",
		light ? "rgba(0,0,0,0.05)" : "rgba(255,255,255,0.06)",
		light ? "#0f1720" : "#ffffff",
		light ? "#182028" : "#e6edf3",
		light ? "#52606d" : "#8c98a3",
		light ? "rgba(232, 237, 242, 0.52)" : "rgba(18, 23, 30, 0.42)",
		light ? "#52606d" : "#95a1ac",
		light ? "#182028" : "#e6edf3",
		light ? "rgba(0,0,0,0.08)" : "#262e34",
		light ? "#182028" : "#e6edf3",
		light ? "rgba(0,0,0,0.14)" : "#303a42",
		light ? "rgba(245, 248, 252, 0.92)" : "#1d2328",
		light ? "#182028" : "#e6edf3",
		light ? "rgba(0,0,0,0.08)" : "rgba(255,255,255,0.09)");
	gtk_css_provider_load_from_string(app->css_prov, css_buf);
}

static void on_files_color_scheme_changed(GObject *obj, GParamSpec *pspec, gpointer user_data) {
	(void)obj;
	(void)pspec;
	apply_files_theme_css(user_data);
}

static void on_ctx_closed(GtkPopover *pop, gpointer user_data) {
	(void)user_data;
	gtk_widget_remove_css_class(GTK_WIDGET(pop), "tf-pop-open");
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data) {
	struct files_app *app = user_data;

	app->css_prov = gtk_css_provider_new();
	apply_files_theme_css(app);
	GtkSettings *st = gtk_settings_get_default();
	if (st) {
		g_signal_connect(st, "notify::gtk-interface-color-scheme",
			G_CALLBACK(on_files_color_scheme_changed), app);
	}
	gtk_style_context_add_provider_for_display(gdk_display_get_default(),
		GTK_STYLE_PROVIDER(app->css_prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

	app->win = gtk_application_window_new(gtk_app);
	gtk_window_set_decorated(GTK_WINDOW(app->win), FALSE);
	gtk_window_set_title(GTK_WINDOW(app->win), app->pick_image ? "选择桌面壁纸" : "文件管理器");
	gtk_window_set_default_size(GTK_WINDOW(app->win), 620, 560);
	gtk_widget_add_css_class(app->win, "tf-win");

	GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_add_css_class(root, "tf-shell");
	gtk_widget_set_overflow(root, GTK_OVERFLOW_HIDDEN);

	/* Toolbar */
	GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_widget_add_css_class(tb, "tf-toolbar");
	app->back_btn = make_icon_btn(SVG_BACK, "后退 (Alt+Left)", G_CALLBACK(on_back_clicked), app);
	app->fwd_btn = make_icon_btn(SVG_FWD, "前进 (Alt+Right)", G_CALLBACK(on_fwd_clicked), app);
	app->up_btn = make_icon_btn(SVG_UP, "上级目录 (Backspace)", G_CALLBACK(on_up_clicked), app);
	GtkWidget *ref_btn = make_icon_btn(SVG_REFRESH, "刷新 (F5)", G_CALLBACK(on_refresh_clicked), app);

	app->path_entry = gtk_entry_new();
	gtk_editable_set_width_chars(GTK_EDITABLE(app->path_entry), 6);
	gtk_widget_set_size_request(app->path_entry, 70, -1);
	gtk_widget_set_hexpand(app->path_entry, TRUE);
	gtk_widget_add_css_class(app->path_entry, "tf-entry");
	g_signal_connect(app->path_entry, "activate", G_CALLBACK(on_path_activate), app);

	app->search_entry = gtk_search_entry_new();
	gtk_widget_set_size_request(app->search_entry, 88, -1);
	gtk_widget_add_css_class(app->search_entry, "tf-entry");
	g_signal_connect(app->search_entry, "search-changed", G_CALLBACK(on_search_changed), app);

	app->hidden_btn = make_icon_btn(SVG_EYE, "Show Hidden Files (Ctrl+H)", G_CALLBACK(on_hidden_toggled), app);
    GtkWidget *paste_btn = make_icon_btn(SVG_PASTE, "Paste (Ctrl+V)", G_CALLBACK(on_ctx_paste), app);
    GtkWidget *mkdir_btn = make_icon_btn(SVG_NEW_DIR, "New Folder (Ctrl+Shift+N)", G_CALLBACK(on_mkdir_clicked), app);
    GtkWidget *newf_btn = make_icon_btn(SVG_NEW_FILE, "New File", G_CALLBACK(on_newfile_clicked), app);
    GtkWidget *term_btn = make_icon_btn(SVG_TERM, "Open Terminal Here", G_CALLBACK(on_open_term_clicked), app);
    GtkWidget *close_btn = make_icon_btn(SVG_CLOSE, "Close Window", G_CALLBACK(on_close_win_clicked), app);

	gtk_box_append(GTK_BOX(tb), app->back_btn);
	gtk_box_append(GTK_BOX(tb), app->fwd_btn);
	gtk_box_append(GTK_BOX(tb), app->up_btn);
	gtk_box_append(GTK_BOX(tb), ref_btn);
	gtk_box_append(GTK_BOX(tb), app->path_entry);
	gtk_box_append(GTK_BOX(tb), app->search_entry);
	gtk_box_append(GTK_BOX(tb), app->hidden_btn);
	gtk_box_append(GTK_BOX(tb), paste_btn);
	gtk_box_append(GTK_BOX(tb), mkdir_btn);
	gtk_box_append(GTK_BOX(tb), newf_btn);
	gtk_box_append(GTK_BOX(tb), term_btn);
	gtk_box_append(GTK_BOX(tb), close_btn);

	GtkWidget *tb_handle = gtk_window_handle_new();
	gtk_window_handle_set_child(GTK_WINDOW_HANDLE(tb_handle), tb);

	/* Body: sidebar + scrolled file list */
	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_set_vexpand(body, TRUE);

	app->sidebar_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_widget_add_css_class(app->sidebar_box, "tf-sidebar");
	const char *home = g_get_home_dir();
	char *p_dl = g_build_filename(home, "Downloads", NULL);
	char *p_pic = g_build_filename(home, "Pictures", NULL);
	char *p_doc = g_build_filename(home, "Documents", NULL);
	char *p_desk = g_build_filename(home, "Desktop", NULL);
	char *p_mus = g_build_filename(home, "Music", NULL);
	char *p_vid = g_build_filename(home, "Videos", NULL);
	add_sidebar_place(app, "主目录", home);
	add_sidebar_place(app, "桌面", p_desk);
	add_sidebar_place(app, "下载", p_dl);
	add_sidebar_place(app, "文档", p_doc);
	add_sidebar_place(app, "图片", p_pic);
	add_sidebar_place(app, "音乐", p_mus);
	add_sidebar_place(app, "视频", p_vid);
	add_sidebar_place(app, TR("根目录 /", "Root /"), "/");
	g_free(p_dl); g_free(p_pic); g_free(p_doc); g_free(p_desk); g_free(p_mus); g_free(p_vid);

	app->listbox = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->listbox),
		app->pick_image ? GTK_SELECTION_SINGLE : GTK_SELECTION_MULTIPLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(app->listbox), FALSE);
	gtk_list_box_set_filter_func(GTK_LIST_BOX(app->listbox), filter_list_row, app, NULL);
	gtk_widget_add_css_class(app->listbox, "tf-list");
	g_signal_connect(app->listbox, "row-activated", G_CALLBACK(on_row_activated), app);
	g_signal_connect(app->listbox, "selected-rows-changed", G_CALLBACK(on_list_selected_changed), app);

	GtkGesture *rclick = gtk_gesture_click_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rclick), GDK_BUTTON_SECONDARY);
	g_signal_connect(rclick, "pressed", G_CALLBACK(on_row_right_click), app);
	gtk_widget_add_controller(app->listbox, GTK_EVENT_CONTROLLER(rclick));

	GtkWidget *scroll = gtk_scrolled_window_new();
	app->list_scroll = scroll;
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->listbox);

	GtkGesture *rb_drag = gtk_gesture_drag_new();
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rb_drag), GDK_BUTTON_PRIMARY);
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(rb_drag), GTK_PHASE_CAPTURE);
	g_signal_connect(rb_drag, "drag-begin", G_CALLBACK(on_rb_drag_begin), app);
	g_signal_connect(rb_drag, "drag-update", G_CALLBACK(on_rb_drag_update), app);
	g_signal_connect(rb_drag, "drag-end", G_CALLBACK(on_rb_drag_end), app);
	gtk_widget_add_controller(scroll, GTK_EVENT_CONTROLLER(rb_drag));

	GtkWidget *list_overlay = gtk_overlay_new();
	gtk_widget_set_hexpand(list_overlay, TRUE);
	gtk_widget_set_vexpand(list_overlay, TRUE);
	gtk_overlay_set_child(GTK_OVERLAY(list_overlay), scroll);
	app->rb_area = gtk_drawing_area_new();
	gtk_widget_set_can_target(app->rb_area, FALSE);
	gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->rb_area), on_rb_draw, app, NULL);
	gtk_overlay_add_overlay(GTK_OVERLAY(list_overlay), app->rb_area);

	app->ctx_popover = gtk_popover_new();
	gtk_widget_set_parent(app->ctx_popover, scroll);
	gtk_popover_set_has_arrow(GTK_POPOVER(app->ctx_popover), FALSE);
	gtk_popover_set_position(GTK_POPOVER(app->ctx_popover), GTK_POS_BOTTOM);
	gtk_widget_set_halign(app->ctx_popover, GTK_ALIGN_START);
	gtk_widget_add_css_class(app->ctx_popover, "tf-pop");
	g_signal_connect(app->ctx_popover, "closed", G_CALLBACK(on_ctx_closed), app);
	app->ctx_stack = gtk_stack_new();
	gtk_stack_set_hhomogeneous(GTK_STACK(app->ctx_stack), FALSE);
	gtk_stack_set_vhomogeneous(GTK_STACK(app->ctx_stack), FALSE);

	GtkWidget *cbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_box_append(GTK_BOX(cbox), make_ctx_btn("New Folder (Ctrl+Shift+N)", G_CALLBACK(on_ctx_newdir), app));
    gtk_box_append(GTK_BOX(cbox), make_ctx_btn("New Document", G_CALLBACK(on_ctx_newfile), app));
    gtk_box_append(GTK_BOX(cbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(cbox), make_ctx_btn("Paste (Ctrl+V)", G_CALLBACK(on_ctx_paste), app));
    gtk_box_append(GTK_BOX(cbox), make_ctx_btn("Select All (Ctrl+A)", G_CALLBACK(on_ctx_select_all), app));
    gtk_box_append(GTK_BOX(cbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(cbox), make_ctx_btn("Properties", G_CALLBACK(on_ctx_props), app));
    gtk_stack_add_named(GTK_STACK(app->ctx_stack), cbox, "empty");

    GtkWidget *ibox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_box_append(GTK_BOX(ibox), make_ctx_btn("Open (Enter)", G_CALLBACK(on_ctx_open), app));
    gtk_box_append(GTK_BOX(ibox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(ibox), make_ctx_btn("Cut (Ctrl+X)", G_CALLBACK(on_ctx_cut), app));
    gtk_box_append(GTK_BOX(ibox), make_ctx_btn("Copy (Ctrl+C)", G_CALLBACK(on_ctx_copy), app));
    gtk_box_append(GTK_BOX(ibox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(ibox), make_ctx_btn("Rename (F2)", G_CALLBACK(on_ctx_rename), app));
    gtk_box_append(GTK_BOX(ibox), make_ctx_btn("Move to Trash (Delete)", G_CALLBACK(on_ctx_delete), app));
    gtk_box_append(GTK_BOX(ibox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(ibox), make_ctx_btn("Properties", G_CALLBACK(on_ctx_props), app));
    gtk_stack_add_named(GTK_STACK(app->ctx_stack), ibox, "item");

	gtk_popover_set_child(GTK_POPOVER(app->ctx_popover), app->ctx_stack);

	gtk_box_append(GTK_BOX(body), app->sidebar_box);
	gtk_box_append(GTK_BOX(body), list_overlay);

	/* Bottom Status Bar */
	GtkWidget *sb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(sb, "tf-status");
	app->status_lbl = gtk_label_new("");
	gtk_widget_set_hexpand(app->status_lbl, TRUE);
	gtk_widget_set_halign(app->status_lbl, GTK_ALIGN_START);
	app->clip_lbl = gtk_label_new("");
	gtk_box_append(GTK_BOX(sb), app->status_lbl);
	gtk_box_append(GTK_BOX(sb), app->clip_lbl);
	if (app->pick_image) {
		gtk_widget_set_visible(app->clip_lbl, FALSE);
		app->pick_clear_btn = gtk_button_new_with_label("清除壁纸");
		gtk_widget_add_css_class(app->pick_clear_btn, "tf-chip");
		g_signal_connect(app->pick_clear_btn, "clicked", G_CALLBACK(on_pick_clear_clicked), app);
		app->pick_apply_btn = gtk_button_new_with_label("设为壁纸");
		gtk_widget_add_css_class(app->pick_apply_btn, "tf-chip-primary");
		gtk_widget_set_sensitive(app->pick_apply_btn, FALSE);
		g_signal_connect(app->pick_apply_btn, "clicked", G_CALLBACK(on_pick_apply_clicked), app);
		gtk_box_append(GTK_BOX(sb), app->pick_clear_btn);
		gtk_box_append(GTK_BOX(sb), app->pick_apply_btn);
	}

	gtk_box_append(GTK_BOX(root), tb_handle);
	gtk_box_append(GTK_BOX(root), body);
	gtk_box_append(GTK_BOX(root), sb);
	gtk_window_set_child(GTK_WINDOW(app->win), root);

	GtkEventController *kc = gtk_event_controller_key_new();
	g_signal_connect(kc, "key-pressed", G_CALLBACK(on_win_key), app);
	gtk_widget_add_controller(app->win, kc);

	navigate_to(app, app->cwd ? app->cwd : home, true);
	gtk_window_present(GTK_WINDOW(app->win));
}

int main(int argc, char *argv[]) {
	setenv("GDK_BACKEND", "wayland,x11", 1);
	struct files_app app = {
		.hist_idx = -1,
		.history = g_ptr_array_new_with_free_func(g_free),
		.entries = g_ptr_array_new_with_free_func(free_file_entry),
		.clipboard_paths = g_ptr_array_new_with_free_func(g_free),
		.thumb_jobs = g_ptr_array_new_with_free_func(free_thumb_job),
	};
	const char *start_arg = NULL;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--pick-image") == 0) {
			app.pick_image = true;
		} else if (!start_arg && argv[i][0]) {
			start_arg = argv[i];
		}
	}
	if (start_arg) {
		app.cwd = g_strdup(start_arg);
	} else if (app.pick_image) {
		char *pic = g_build_filename(g_get_home_dir(), "Pictures", NULL);
		app.cwd = g_file_test(pic, G_FILE_TEST_IS_DIR) ? pic : (g_free(pic), g_strdup(g_get_home_dir()));
	} else {
		app.cwd = g_strdup(g_get_home_dir());
	}

	app.gtk_app = gtk_application_new("org.tinyniri.files", G_APPLICATION_NON_UNIQUE);
	g_signal_connect(app.gtk_app, "activate", G_CALLBACK(on_activate), &app);
	int r = g_application_run(G_APPLICATION(app.gtk_app), 1, argv);

	if (app.thumb_idle_id) {
		g_source_remove(app.thumb_idle_id);
		app.thumb_idle_id = 0;
	}
	g_free(app.cwd);
	g_free(app.context_target_path);
	g_ptr_array_free(app.history, TRUE);
	g_ptr_array_free(app.entries, TRUE);
	g_ptr_array_free(app.clipboard_paths, TRUE);
	g_ptr_array_free(app.thumb_jobs, TRUE);
	g_object_unref(app.gtk_app);
	return r;
}
