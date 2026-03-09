// gui/gtk_window.cpp — GTK3 native GUI for SmartFS
// SmartFS v1.0 | C++17 | Requires libgtk-3-dev
// ─────────────────────────────────────────────────────────────────────────── //

#ifndef SMARTFS_CLI_ONLY
#ifdef __linux__

#include "fs_engine.hpp"

#include <gtk/gtk.h>
#include <gdk/gdk.h>

#include <cstring>
#include <sstream>
#include <string>
#include <vector>

// ─────────────────────────────────────────────────────────────────────────── //
//  Global app state                                                            //
// ─────────────────────────────────────────────────────────────────────────── //
static FSEngine* g_engine = nullptr;

// GTK widgets referenced across callbacks
struct AppWidgets {
    GtkWidget* window;
    GtkWidget* dir_list;        // GtkListBox — directory panel
    GtkWidget* file_list;       // GtkListBox — file list
    GtkWidget* meta_view;       // GtkTextView — metadata panel
    GtkWidget* tree_view;       // GtkTextView — B+ tree visualisation
    GtkWidget* status_label;    // bottom status bar
};
static AppWidgets* g_ui = nullptr;

// ─────────────────────────────────────────────────────────────────────────── //
//  Helpers                                                                     //
// ─────────────────────────────────────────────────────────────────────────── //
static void set_status(const std::string& msg) {
    gtk_label_set_text(GTK_LABEL(g_ui->status_label), msg.c_str());
}

static void set_textview(GtkWidget* tv, const std::string& text) {
    GtkTextBuffer* buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    gtk_text_buffer_set_text(buf, text.c_str(), static_cast<gint>(text.size()));
}

static void refresh_dir_list();
static void refresh_file_list();
static void refresh_tree_view();

static void refresh_all() {
    refresh_dir_list();
    refresh_file_list();
    refresh_tree_view();
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Refresh panels                                                              //
// ─────────────────────────────────────────────────────────────────────────── //
static void refresh_dir_list() {
    // Remove all rows
    GList* children = gtk_container_get_children(GTK_CONTAINER(g_ui->dir_list));
    for (GList* l = children; l; l = l->next)
        gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(children);

    auto dirs = g_engine->list_dirs();
    for (auto& d : dirs) {
        std::string label = (d == g_engine->active_dir() ? "> " : "  ") + d;
        GtkWidget* row = gtk_list_box_row_new();
        GtkWidget* lbl = gtk_label_new(label.c_str());
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_widget_set_margin_start(lbl, 6);
        gtk_container_add(GTK_CONTAINER(row), lbl);
        gtk_list_box_insert(GTK_LIST_BOX(g_ui->dir_list), row, -1);
        g_object_set_data_full(G_OBJECT(row), "dirname", g_strdup(d.c_str()), g_free);
    }
    gtk_widget_show_all(g_ui->dir_list);
}

static void refresh_file_list() {
    GList* children = gtk_container_get_children(GTK_CONTAINER(g_ui->file_list));
    for (GList* l = children; l; l = l->next)
        gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(children);

    auto files = g_engine->list_files();
    for (auto& f : files) {
        GtkWidget* row = gtk_list_box_row_new();
        std::string label = f.name + "  (" + std::to_string(f.size_bytes) + " B)";
        GtkWidget* lbl = gtk_label_new(label.c_str());
        gtk_label_set_xalign(GTK_LABEL(lbl), 0.0f);
        gtk_widget_set_margin_start(lbl, 6);
        gtk_container_add(GTK_CONTAINER(row), lbl);
        gtk_list_box_insert(GTK_LIST_BOX(g_ui->file_list), row, -1);
        g_object_set_data_full(G_OBJECT(row), "filename", g_strdup(f.name.c_str()), g_free);
    }
    gtk_widget_show_all(g_ui->file_list);

    // Clear metadata view
    set_textview(g_ui->meta_view, "(select a file)");
}

static void refresh_tree_view() {
    std::ostringstream ss;
    g_engine->show_tree(ss);
    set_textview(g_ui->tree_view, ss.str());
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Dialog helpers                                                              //
// ─────────────────────────────────────────────────────────────────────────── //
static std::string ask_input(const char* title, const char* prompt_text,
                              const char* default_val = "") {
    GtkWidget* dialog = gtk_dialog_new_with_buttons(
        title, GTK_WINDOW(g_ui->window),
        static_cast<GtkDialogFlags>(GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT),
        "_OK", GTK_RESPONSE_OK,
        "_Cancel", GTK_RESPONSE_CANCEL,
        nullptr);

    GtkWidget* content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget* lbl     = gtk_label_new(prompt_text);
    GtkWidget* entry   = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(entry), default_val);
    gtk_box_pack_start(GTK_BOX(content), lbl,   FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(content), entry, FALSE, FALSE, 6);
    gtk_widget_show_all(dialog);

    // Allow Enter key to confirm
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_OK);

    std::string result;
    gint resp = gtk_dialog_run(GTK_DIALOG(dialog));
    if (resp == GTK_RESPONSE_OK) {
        result = gtk_entry_get_text(GTK_ENTRY(entry));
    }
    gtk_widget_destroy(dialog);
    return result;
}

static void show_error(const std::string& msg) {
    GtkWidget* d = gtk_message_dialog_new(GTK_WINDOW(g_ui->window),
        GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, "%s", msg.c_str());
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Button callbacks                                                            //
// ─────────────────────────────────────────────────────────────────────────── //
static void on_create_dir(GtkWidget* /*w*/, gpointer /*data*/) {
    std::string name = ask_input("Create Directory", "Directory name:");
    if (name.empty()) return;
    if (g_engine->mkdir(name)) {
        set_status("Directory '" + name + "' created.");
        refresh_all();
    } else {
        show_error("Directory '" + name + "' already exists.");
    }
}

static void on_add_file(GtkWidget* /*w*/, gpointer /*data*/) {
    std::string name = ask_input("Add File", "File name:");
    if (name.empty()) return;
    std::string sz_str = ask_input("Add File", "Size in bytes (leave blank for 0):", "0");
    uint64_t sz = 0;
    if (!sz_str.empty()) {
        try { sz = std::stoull(sz_str); } catch (...) { sz = 0; }
    }
    FileEntry e = g_engine->add_file(name, sz);
    if (e.uid != 0) {
        set_status("File '" + name + "' inserted [uid=" + std::to_string(e.uid) + "].");
        refresh_all();
    }
}

static void on_del_file(GtkWidget* /*w*/, gpointer /*data*/) {
    // Get selected file from list
    GtkListBoxRow* row = gtk_list_box_get_selected_row(GTK_LIST_BOX(g_ui->file_list));
    std::string name;
    if (row) {
        const char* fn = static_cast<const char*>(g_object_get_data(G_OBJECT(row), "filename"));
        if (fn) name = fn;
    }
    if (name.empty()) {
        name = ask_input("Delete File", "File name to delete:");
    }
    if (name.empty()) return;
    if (g_engine->del_file(name)) {
        set_status("File '" + name + "' deleted.");
        refresh_all();
    } else {
        show_error("File '" + name + "' not found.");
    }
}

static void on_search(GtkWidget* /*w*/, gpointer /*data*/) {
    std::string name = ask_input("Search", "File name to search:");
    if (name.empty()) return;
    FileEntry* fe = g_engine->search(name);
    if (fe) {
        std::ostringstream ss;
        ss << "FOUND\n\n"
           << "Name:     " << fe->name     << "\n"
           << "Path:     " << fe->path     << "\n"
           << "UID:      " << fe->uid      << "\n"
           << "Size:     " << fe->size_bytes << " bytes\n"
           << "Created:  " << fe->created_at  << "\n"
           << "Modified: " << fe->modified_at << "\n";
        set_textview(g_ui->meta_view, ss.str());
        set_status("Found: " + name);
    } else {
        set_textview(g_ui->meta_view, "NOT FOUND: " + name);
        set_status("Not found: " + name);
    }
}

static void on_range(GtkWidget* /*w*/, gpointer /*data*/) {
    std::string lo = ask_input("Range Query", "Lower bound (inclusive):");
    if (lo.empty()) return;
    std::string hi = ask_input("Range Query", "Upper bound (inclusive):");
    if (hi.empty()) return;
    auto files = g_engine->range(lo, hi);
    std::ostringstream ss;
    ss << "Range [" << lo << ", " << hi << "]:\n\n";
    if (files.empty()) {
        ss << "(no results)";
    } else {
        for (std::size_t i = 0; i < files.size(); ++i)
            ss << "[" << (i+1) << "] " << files[i].name << "  (" << files[i].size_bytes << " B)\n";
    }
    set_textview(g_ui->meta_view, ss.str());
    set_status("Range query returned " + std::to_string(files.size()) + " result(s).");
}

static void on_tree_view(GtkWidget* /*w*/, gpointer /*data*/) {
    refresh_tree_view();
    set_status("B+ Tree structure refreshed.");
}

static void on_rmdir(GtkWidget* /*w*/, gpointer /*data*/) {
    std::string name = ask_input("Remove Directory", "Directory name to remove:");
    if (name.empty()) return;
    if (g_engine->rmdir(name)) {
        set_status("Directory '" + name + "' removed.");
        refresh_all();
    } else {
        show_error("Cannot remove '" + name + "' (not found or is active directory).");
    }
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Directory row click                                                         //
// ─────────────────────────────────────────────────────────────────────────── //
static void on_dir_row_activated(GtkListBox* /*lb*/, GtkListBoxRow* row, gpointer /*data*/) {
    const char* dn = static_cast<const char*>(g_object_get_data(G_OBJECT(row), "dirname"));
    if (!dn) return;
    if (g_engine->cd(dn)) {
        set_status("Switched to directory '" + std::string(dn) + "'.");
        refresh_all();
    }
}

// ─────────────────────────────────────────────────────────────────────────── //
//  File row click — show metadata                                              //
// ─────────────────────────────────────────────────────────────────────────── //
static void on_file_row_activated(GtkListBox* /*lb*/, GtkListBoxRow* row, gpointer /*data*/) {
    const char* fn = static_cast<const char*>(g_object_get_data(G_OBJECT(row), "filename"));
    if (!fn) return;
    FileEntry* fe = g_engine->search(fn);
    if (!fe) { set_textview(g_ui->meta_view, "File not found in tree."); return; }
    std::ostringstream ss;
    ss << "Name:     " << fe->name     << "\n"
       << "Path:     " << fe->path     << "\n"
       << "UID:      " << fe->uid      << "\n"
       << "Size:     " << fe->size_bytes << " bytes\n"
       << "Created:  " << fe->created_at  << "\n"
       << "Modified: " << fe->modified_at << "\n";
    set_textview(g_ui->meta_view, ss.str());
}

// ─────────────────────────────────────────────────────────────────────────── //
//  Build UI                                                                    //
// ─────────────────────────────────────────────────────────────────────────── //
static GtkWidget* make_scrolled(GtkWidget* child, int min_w, int min_h) {
    GtkWidget* sw = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sw), child);
    gtk_widget_set_size_request(sw, min_w, min_h);
    return sw;
}

static GtkWidget* make_button(const char* label, GCallback cb) {
    GtkWidget* btn = gtk_button_new_with_label(label);
    g_signal_connect(btn, "clicked", cb, nullptr);
    return btn;
}

static void build_ui(GtkApplication* app) {
    g_ui = new AppWidgets();

    // Main window
    g_ui->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(g_ui->window), "SmartFS — B+ Tree Directory Manager");
    gtk_window_set_default_size(GTK_WINDOW(g_ui->window), 1100, 700);

    // ── Toolbar ──────────────────────────────────────────────────────── //
    GtkWidget* toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_start(toolbar, 6);
    gtk_widget_set_margin_end(toolbar, 6);
    gtk_widget_set_margin_top(toolbar, 6);
    gtk_widget_set_margin_bottom(toolbar, 4);

    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Create Dir",  G_CALLBACK(on_create_dir)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Add File",    G_CALLBACK(on_add_file)),   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Del File",    G_CALLBACK(on_del_file)),   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Search",      G_CALLBACK(on_search)),     FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Range",       G_CALLBACK(on_range)),      FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Tree View",   G_CALLBACK(on_tree_view)),  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), make_button("Remove Dir",  G_CALLBACK(on_rmdir)),      FALSE, FALSE, 0);

    // ── Main pane (dirs | files | metadata) ──────────────────────────── //
    GtkWidget* main_pane = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);

    // Directory panel
    g_ui->dir_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(g_ui->dir_list), GTK_SELECTION_BROWSE);
    g_signal_connect(g_ui->dir_list, "row-activated", G_CALLBACK(on_dir_row_activated), nullptr);

    GtkWidget* dir_frame = gtk_frame_new("Directories");
    gtk_container_add(GTK_CONTAINER(dir_frame), make_scrolled(g_ui->dir_list, 160, 200));
    gtk_paned_pack1(GTK_PANED(main_pane), dir_frame, FALSE, TRUE);

    // File list + metadata (sub-paned)
    GtkWidget* right_pane = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);

    g_ui->file_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(g_ui->file_list), GTK_SELECTION_BROWSE);
    g_signal_connect(g_ui->file_list, "row-activated", G_CALLBACK(on_file_row_activated), nullptr);

    GtkWidget* file_frame = gtk_frame_new("Files (sorted)");
    gtk_container_add(GTK_CONTAINER(file_frame), make_scrolled(g_ui->file_list, 260, 200));
    gtk_paned_pack1(GTK_PANED(right_pane), file_frame, TRUE, TRUE);

    g_ui->meta_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(g_ui->meta_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(g_ui->meta_view), TRUE);
    gtk_widget_set_margin_start(g_ui->meta_view, 6);
    gtk_widget_set_margin_top(g_ui->meta_view, 6);
    GtkWidget* meta_frame = gtk_frame_new("File Metadata");
    gtk_container_add(GTK_CONTAINER(meta_frame), make_scrolled(g_ui->meta_view, 260, 200));
    gtk_paned_pack2(GTK_PANED(right_pane), meta_frame, TRUE, TRUE);

    gtk_paned_pack2(GTK_PANED(main_pane), right_pane, TRUE, TRUE);

    // ── Tree visualisation ────────────────────────────────────────────── //
    g_ui->tree_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(g_ui->tree_view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(g_ui->tree_view), TRUE);
    gtk_widget_set_margin_start(g_ui->tree_view, 6);
    gtk_widget_set_margin_top(g_ui->tree_view, 6);
    GtkWidget* tree_frame = gtk_frame_new("B+ Tree Visualisation");
    gtk_container_add(GTK_CONTAINER(tree_frame), make_scrolled(g_ui->tree_view, -1, 180));

    // ── Status bar ────────────────────────────────────────────────────── //
    g_ui->status_label = gtk_label_new("Ready.");
    gtk_label_set_xalign(GTK_LABEL(g_ui->status_label), 0.0f);
    GtkWidget* status_bar = gtk_frame_new(nullptr);
    gtk_widget_set_margin_start(g_ui->status_label, 6);
    gtk_container_add(GTK_CONTAINER(status_bar), g_ui->status_label);

    // ── Vertical layout ───────────────────────────────────────────────── //
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(vbox), toolbar,    FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), main_pane,  TRUE,  TRUE,  0);
    gtk_box_pack_start(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), tree_frame, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), status_bar, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(g_ui->window), vbox);
    gtk_widget_show_all(g_ui->window);

    refresh_all();
}

// ─────────────────────────────────────────────────────────────────────────── //
//  GtkApplication activate callback                                            //
// ─────────────────────────────────────────────────────────────────────────── //
static void app_activate(GtkApplication* app, gpointer /*user_data*/) {
    build_ui(app);
}

// ─────────────────────────────────────────────────────────────────────────── //
//  run_gui — called from main.cpp                                             //
// ─────────────────────────────────────────────────────────────────────────── //
void run_gui(FSEngine& engine) {
    g_engine = &engine;

    GtkApplication* app = gtk_application_new("io.smartfs.app", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(app_activate), nullptr);

    int argc = 0;
    int status = g_application_run(G_APPLICATION(app), argc, nullptr);
    (void)status;

    g_object_unref(app);
    delete g_ui;
    g_ui = nullptr;
}

#endif // __linux__
#endif // SMARTFS_CLI_ONLY
