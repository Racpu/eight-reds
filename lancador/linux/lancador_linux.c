#define _POSIX_C_SOURCE 200809L

#include <gtk/gtk.h>
#include <openssl/evp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <libgen.h>

#define EXPECTED_ROM_SIZE (8 * 1024 * 1024)
#define EXPECTED_SHA1_US  "9bef1128717f958171a4afac3ed78ee2bb4e86ce"

typedef struct {
    GtkWidget *window;
    GtkWidget *lbl_status;
    GtkWidget *progress_bar;
    GtkWidget *btn_select;
    GtkWidget *btn_cancel;
    GtkWidget *btn_play;
    GtkWidget *btn_log;

    GPid child_pid;
    guint stdout_watch_id;
    guint child_watch_id;
    FILE *log_file;
    char log_path[512];
    char built_exe_path[512];
    gboolean build_succeeded;
} AppState;

/* -------------------------------------------------------------------------
 * Utilitários de ficheiros e diretórios
 * ------------------------------------------------------------------------- */
static void ensure_dir_exists(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void show_dialog(GtkWindow *parent, GtkMessageType type, const char *title, const char *msg) {
    GtkWidget *dlg = gtk_message_dialog_new(parent, GTK_DIALOG_MODAL, type, GTK_BUTTONS_OK, "%s", msg);
    gtk_window_set_title(GTK_WINDOW(dlg), title);
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
}

static void set_busy_state(AppState *app, gboolean busy) {
    gtk_widget_set_sensitive(app->btn_select, !busy);
    gtk_widget_set_sensitive(app->btn_cancel, busy);
}

/* -------------------------------------------------------------------------
 * Validação, byte-swap (.v64 / .n64 -> .z64) e SHA-1 da ROM
 * ------------------------------------------------------------------------- */
static gboolean validate_and_normalize_rom(const char *in_path, const char *out_path, char *err_buf, size_t err_len) {
    struct stat st;
    if (stat(in_path, &st) != 0) {
        snprintf(err_buf, err_len, "O ficheiro selecionado não existe.");
        return FALSE;
    }
    if (st.st_size != EXPECTED_ROM_SIZE) {
        snprintf(err_buf, err_len, "Tamanho inválido (%lld bytes). A ROM tem de ter exatamente 8 MB.", (long long)st.st_size);
        return FALSE;
    }

    FILE *f = fopen(in_path, "rb");
    if (!f) {
        snprintf(err_buf, err_len, "Não foi possível abrir o ficheiro da ROM.");
        return FALSE;
    }

    unsigned char *data = malloc(EXPECTED_ROM_SIZE);
    if (!data) {
        fclose(f);
        snprintf(err_buf, err_len, "Sem memória suficiente para ler a ROM.");
        return FALSE;
    }

    if (fread(data, 1, EXPECTED_ROM_SIZE, f) != EXPECTED_ROM_SIZE) {
        free(data);
        fclose(f);
        snprintf(err_buf, err_len, "Erro ao ler os dados da ROM.");
        return FALSE;
    }
    fclose(f);

    guint32 magic = ((guint32)data[0] << 24) | ((guint32)data[1] << 16) |
                    ((guint32)data[2] << 8)  | (guint32)data[3];

    if (magic == 0x37804012) { /* .v64 (byte-swapped 16-bit) */
        for (size_t i = 0; i < EXPECTED_ROM_SIZE; i += 2) {
            unsigned char t = data[i];
            data[i] = data[i + 1];
            data[i + 1] = t;
        }
    } else if (magic == 0x40123780) { /* .n64 (little-endian 32-bit) */
        for (size_t i = 0; i < EXPECTED_ROM_SIZE; i += 4) {
            unsigned char t0 = data[i], t1 = data[i + 1];
            data[i]     = data[i + 3];
            data[i + 1] = data[i + 2];
            data[i + 2] = t1;
            data[i + 3] = t0;
        }
    } else if (magic != 0x80371240) { /* .z64 (big-endian) */
        free(data);
        snprintf(err_buf, err_len, "Cabeçalho inválido. Não parece ser uma ROM de Nintendo 64.");
        return FALSE;
    }

    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int hash_len = 0;
    if (!EVP_Digest(data, EXPECTED_ROM_SIZE, hash, &hash_len, EVP_sha1(), NULL)) {
        free(data);
        snprintf(err_buf, err_len, "Erro ao calcular o SHA-1 da ROM.");
        return FALSE;
    }

    char sha1_hex[41];
    for (unsigned int i = 0; i < 20; i++) {
        snprintf(sha1_hex + (i * 2), 3, "%02x", hash[i]);
    }
    sha1_hex[40] = '\0';

    if (strcmp(sha1_hex, EXPECTED_SHA1_US) != 0) {
        free(data);
        snprintf(err_buf, err_len, "SHA-1 não corresponde à ROM US esperada.\nObtido: %s", sha1_hex);
        return FALSE;
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        free(data);
        snprintf(err_buf, err_len, "Não foi possível gravar a ROM normalizada em %s.", out_path);
        return FALSE;
    }
    fwrite(data, 1, EXPECTED_ROM_SIZE, out);
    fclose(out);
    free(data);
    return TRUE;
}

/* -------------------------------------------------------------------------
 * Criação do atalho .desktop em ~/.local/share/applications/
 * ------------------------------------------------------------------------- */
static void create_desktop_entry(const char *exe_path) {
    const char *home = g_get_home_dir();
    if (!home) return;

    char apps_dir[512];
    snprintf(apps_dir, sizeof(apps_dir), "%s/.local/share/applications", home);
    ensure_dir_exists(apps_dir);

    char desktop_path[512];
    snprintf(desktop_path, sizeof(desktop_path), "%s/eight-reds.desktop", apps_dir);

    char work_dir[512];
    snprintf(work_dir, sizeof(work_dir), "%s", exe_path);
    char *dir = dirname(work_dir);

    FILE *f = fopen(desktop_path, "w");
    if (!f) return;

    fprintf(f,
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Eight Reds\n"
            "Comment=Super Mario 64 PC Port (Eight Reds)\n"
            "Exec=\"%s\"\n"
            "Path=%s\n"
            "Terminal=false\n"
            "Categories=Game;\n",
            exe_path, dir);
    fclose(f);
    chmod(desktop_path, 0755);
}

/* -------------------------------------------------------------------------
 * Execução do construir_linux.sh e leitura do protocolo @etapa/@parte/@erro
 * ------------------------------------------------------------------------- */
static void child_setup_new_pgroup(gpointer user_data) {
    (void)user_data;
    setpgid(0, 0);
}

static void handle_output_line(AppState *app, const char *line) {
    if (app->log_file) {
        fprintf(app->log_file, "%s\n", line);
        fflush(app->log_file);
    }

    if (g_str_has_prefix(line, "@etapa ")) {
        int n = 0, total = 0;
        char msg[256] = {0};
        if (sscanf(line + 7, "%d %d %255[^\n]", &n, &total, msg) == 3) {
            char buf[320];
            snprintf(buf, sizeof(buf), "[%d/%d] %s", n, total, msg);
            gtk_label_set_text(GTK_LABEL(app->lbl_status), buf);
        }
    } else if (g_str_has_prefix(line, "@parte ")) {
        int pct = atoi(line + 7);
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), pct / 100.0);
    } else if (g_str_has_prefix(line, "@erro ")) {
        const char *err = line + 6;
        gtk_label_set_text(GTK_LABEL(app->lbl_status), err);
        show_dialog(GTK_WINDOW(app->window), GTK_MESSAGE_ERROR, "Erro de Compilação", err);
    } else if (g_str_has_prefix(line, "@pronto ")) {
        snprintf(app->built_exe_path, sizeof(app->built_exe_path), "%s", line + 8);
        g_strstrip(app->built_exe_path);
        app->build_succeeded = TRUE;
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), 1.0);
        gtk_label_set_text(GTK_LABEL(app->lbl_status), "Eight Reds compilado com sucesso! Atalho criado no menu.");
        gtk_widget_set_visible(app->btn_play, TRUE);
        create_desktop_entry(app->built_exe_path);
    }
}

static gboolean on_stdout_data(GIOChannel *source, GIOCondition cond, gpointer user_data) {
    AppState *app = (AppState *)user_data;

    if (cond & G_IO_IN) {
        gchar *line = NULL;
        gsize len = 0;
        while (g_io_channel_read_line(source, &line, &len, NULL, NULL) == G_IO_STATUS_NORMAL) {
            if (line) {
                g_strchomp(line);
                handle_output_line(app, line);
                g_free(line);
            }
        }
    }

    if (cond & (G_IO_HUP | G_IO_ERR)) {
        app->stdout_watch_id = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void on_child_exit(GPid pid, gint status, gpointer user_data) {
    AppState *app = (AppState *)user_data;
    g_spawn_close_pid(pid);
    app->child_pid = 0;
    app->child_watch_id = 0;

    if (app->log_file) {
        fclose(app->log_file);
        app->log_file = NULL;
    }

    if (!app->build_succeeded && status != 0) {
        gtk_label_set_text(GTK_LABEL(app->lbl_status), "Compilação interrompida. Consulta o log.");
    }
    set_busy_state(app, FALSE);
}

static gboolean find_build_script(char *out_path, size_t out_len) {
    char exe_link[512];
    ssize_t n = readlink("/proc/self/exe", exe_link, sizeof(exe_link) - 1);
    if (n > 0) {
        exe_link[n] = '\0';
        char *dir = dirname(exe_link);

        snprintf(out_path, out_len, "%s/scripts/construir_linux.sh", dir);
        if (access(out_path, R_OK) == 0) return TRUE;

        snprintf(out_path, out_len, "%s/construir_linux.sh", dir);
        if (access(out_path, R_OK) == 0) return TRUE;
    }

    snprintf(out_path, out_len, "lancador/scripts/construir_linux.sh");
    if (access(out_path, R_OK) == 0) return TRUE;

    snprintf(out_path, out_len, "lancador/construir_linux.sh");
    return access(out_path, R_OK) == 0;
}

static void start_pipeline(AppState *app, const char *rom_path) {
    set_busy_state(app, TRUE);
    app->build_succeeded = FALSE;
    gtk_widget_set_visible(app->btn_play, FALSE);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), 0.05);
    gtk_label_set_text(GTK_LABEL(app->lbl_status), "A validar e normalizar a ROM...");
    while (gtk_events_pending()) gtk_main_iteration();

    const char *work_dir = "/tmp/eight_reds_build";
    ensure_dir_exists(work_dir);
    char normalized_rom[512];
    snprintf(normalized_rom, sizeof(normalized_rom), "%s/baserom.us.z64", work_dir);

    char err_buf[256];
    if (!validate_and_normalize_rom(rom_path, normalized_rom, err_buf, sizeof(err_buf))) {
        set_busy_state(app, FALSE);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), 0.0);
        gtk_label_set_text(GTK_LABEL(app->lbl_status), "Falha na validação da ROM.");
        show_dialog(GTK_WINDOW(app->window), GTK_MESSAGE_WARNING, "ROM Inválida", err_buf);
        return;
    }

    char script_path[512];
    if (!find_build_script(script_path, sizeof(script_path))) {
        set_busy_state(app, FALSE);
        show_dialog(GTK_WINDOW(app->window), GTK_MESSAGE_ERROR, "Erro", "Script construir_linux.sh não encontrado.");
        return;
    }

    app->log_file = fopen(app->log_path, "w");
    gchar *argv[] = { "/bin/bash", script_path, normalized_rom, NULL };
    gint out_fd = -1;
    GError *error = NULL;

    if (!g_spawn_async_with_pipes(
            NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD,
            child_setup_new_pgroup, NULL,
            &app->child_pid, NULL, &out_fd, NULL, &error)) {
        set_busy_state(app, FALSE);
        show_dialog(GTK_WINDOW(app->window), GTK_MESSAGE_ERROR, "Erro ao iniciar build", error->message);
        g_error_free(error);
        return;
    }

    GIOChannel *channel = g_io_channel_unix_new(out_fd);
    g_io_channel_set_flags(channel, G_IO_FLAG_NONBLOCK, NULL);
    g_io_channel_set_close_on_unref(channel, TRUE);
    app->stdout_watch_id = g_io_add_watch(channel, G_IO_IN | G_IO_HUP | G_IO_ERR, on_stdout_data, app);
    g_io_channel_unref(channel);

    app->child_watch_id = g_child_watch_add(app->child_pid, on_child_exit, app);
}

/* -------------------------------------------------------------------------
 * Callbacks de UI (Botões e Drag & Drop)
 * ------------------------------------------------------------------------- */
static void on_select_rom_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;

    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        "Selecionar ROM de Super Mario 64 (US)",
        GTK_WINDOW(app->window), GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Abrir", GTK_RESPONSE_ACCEPT, NULL);

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "ROMs N64 (*.z64, *.v64, *.n64)");
    gtk_file_filter_add_pattern(filter, "*.z64");
    gtk_file_filter_add_pattern(filter, "*.v64");
    gtk_file_filter_add_pattern(filter, "*.n64");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), filter);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        gtk_widget_destroy(dlg);
        start_pipeline(app, filename);
        g_free(filename);
    } else {
        gtk_widget_destroy(dlg);
    }
}

static void on_cancel_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;
    if (app->child_pid > 0) {
        kill(-app->child_pid, SIGTERM);
        gtk_label_set_text(GTK_LABEL(app->lbl_status), "Compilação cancelada pelo utilizador.");
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(app->progress_bar), 0.0);
    }
}

static void on_play_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;
    if (app->built_exe_path[0] == '\0' || access(app->built_exe_path, X_OK) != 0) {
        show_dialog(GTK_WINDOW(app->window), GTK_MESSAGE_WARNING, "Erro", "Executável do jogo não encontrado.");
        return;
    }

    char work_dir[512];
    snprintf(work_dir, sizeof(work_dir), "%s", app->built_exe_path);
    gchar *argv[] = { app->built_exe_path, NULL };
    g_spawn_async(dirname(work_dir), argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL);
}

static void on_log_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppState *app = (AppState *)user_data;
    if (access(app->log_path, R_OK) == 0) {
        gchar *argv[] = { "xdg-open", app->log_path, NULL };
        g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
    }
}

static void on_drag_data_received(GtkWidget *w, GdkDragContext *ctx, gint x, gint y,
                                  GtkSelectionData *sel, guint info, guint time, gpointer user_data) {
    (void)w; (void)x; (void)y; (void)info;
    AppState *app = (AppState *)user_data;

    if (app->child_pid == 0) {
        gchar **uris = gtk_selection_data_get_uris(sel);
        if (uris && uris[0]) {
            gchar *path = g_filename_from_uri(uris[0], NULL, NULL);
            if (path) {
                start_pipeline(app, path);
                g_free(path);
            }
            g_strfreev(uris);
        }
    }
    gtk_drag_finish(ctx, TRUE, FALSE, time);
}

static gboolean on_window_delete(GtkWidget *w, GdkEvent *e, gpointer user_data) {
    (void)w; (void)e;
    AppState *app = (AppState *)user_data;
    if (app->child_pid > 0) {
        kill(-app->child_pid, SIGTERM);
    }
    gtk_main_quit();
    return FALSE;
}

/* -------------------------------------------------------------------------
 * main
 * ------------------------------------------------------------------------- */
int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    AppState app = {0};
    const char *home = g_get_home_dir();
    char data_dir[512];
    snprintf(data_dir, sizeof(data_dir), "%s/.local/share/eight-reds", home ? home : "/tmp");
    ensure_dir_exists(data_dir);
    snprintf(app.log_path, sizeof(app.log_path), "%s/launcher.log", data_dir);

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "Eight Reds Launcher");
    gtk_window_set_default_size(GTK_WINDOW(app.window), 520, 230);
    gtk_window_set_resizable(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_position(GTK_WINDOW(app.window), GTK_WIN_POS_CENTER);
    gtk_container_set_border_width(GTK_CONTAINER(app.window), 20);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_add(GTK_CONTAINER(app.window), vbox);

    GtkWidget *lbl_title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(lbl_title), "<span size='large' weight='bold'>Eight Reds — Super Mario 64 PC Port</span>");
    gtk_widget_set_halign(lbl_title, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vbox), lbl_title, FALSE, FALSE, 0);

    app.lbl_status = gtk_label_new("Arrasta a tua ROM (.z64 / .v64 / .n64) para aqui ou clica em Selecionar ROM.");
    gtk_label_set_line_wrap(GTK_LABEL(app.lbl_status), TRUE);
    gtk_widget_set_halign(app.lbl_status, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vbox), app.lbl_status, FALSE, FALSE, 0);

    app.progress_bar = gtk_progress_bar_new();
    gtk_box_pack_start(GTK_BOX(vbox), app.progress_bar, FALSE, FALSE, 4);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 4);

    app.btn_select = gtk_button_new_with_label("Selecionar ROM...");
    app.btn_cancel = gtk_button_new_with_label("Cancelar");
    app.btn_play   = gtk_button_new_with_label("Jogar Eight Reds");
    app.btn_log    = gtk_button_new_with_label("Abrir Log");

    gtk_widget_set_sensitive(app.btn_cancel, FALSE);
    gtk_box_pack_start(GTK_BOX(hbox), app.btn_select, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), app.btn_cancel, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), app.btn_play, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(hbox), app.btn_log, FALSE, FALSE, 0);

    g_signal_connect(app.btn_select, "clicked", G_CALLBACK(on_select_rom_clicked), &app);
    g_signal_connect(app.btn_cancel, "clicked", G_CALLBACK(on_cancel_clicked), &app);
    g_signal_connect(app.btn_play,   "clicked", G_CALLBACK(on_play_clicked), &app);
    g_signal_connect(app.btn_log,    "clicked", G_CALLBACK(on_log_clicked), &app);
    g_signal_connect(app.window,     "delete-event", G_CALLBACK(on_window_delete), &app);

    GtkTargetEntry targets[] = { { "text/uri-list", 0, 0 } };
    gtk_drag_dest_set(app.window, GTK_DEST_DEFAULT_ALL, targets, 1, GDK_ACTION_COPY);
    g_signal_connect(app.window, "drag-data-received", G_CALLBACK(on_drag_data_received), &app);

    gtk_widget_show_all(app.window);
    gtk_widget_set_visible(app.btn_play, FALSE);

    gtk_main();
    return 0;
}