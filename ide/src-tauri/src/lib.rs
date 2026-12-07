mod lsp_bridge;
mod pty_runner;
mod updater;

use lsp_bridge::{lsp_send, lsp_start, lsp_stop, shutdown_lsp, LspState};
use pty_runner::{
    compile_program, ensure_directory, get_studio_settings, pty_resize, pty_write, run_program,
    save_studio_settings, shutdown_pty, stop_program, PtyState,
};
use updater::{check_app_update, get_app_version, install_app_update};
use tauri::{Manager, RunEvent};

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    let app = tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_fs::init())
        .plugin(tauri_plugin_shell::init())
        .manage(LspState::default())
        .manage(PtyState::default())
        .invoke_handler(tauri::generate_handler![
            lsp_start,
            lsp_send,
            lsp_stop,
            get_studio_settings,
            save_studio_settings,
            ensure_directory,
            run_program,
            pty_write,
            pty_resize,
            stop_program,
            compile_program,
            get_app_version,
            check_app_update,
            install_app_update,
        ])
        .build(tauri::generate_context!())
        .expect("Erreur lors du démarrage d'AlgoLang Studio");

    app.run(|app_handle, event| {
        if matches!(event, RunEvent::Exit | RunEvent::ExitRequested { .. }) {
            let lsp = app_handle.state::<LspState>();
            shutdown_lsp(&lsp.inner);
            let pty = app_handle.state::<PtyState>();
            shutdown_pty(&pty.inner);
        }
    });
}
