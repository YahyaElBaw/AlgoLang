use portable_pty::{native_pty_system, CommandBuilder, MasterPty, PtySize};
use serde::{Deserialize, Serialize};
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::{Arc, Mutex};
use std::time::Instant;
use tauri::{AppHandle, Emitter, Manager, State};

#[cfg(windows)]
use std::os::windows::process::CommandExt;

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct StudioSettings {
    pub default_projects_dir: String,
    pub theme: String,
    pub font_size: u32,
    pub auto_save: bool,
    pub auto_replace_arrows: bool,
    pub opt_level: String,
    pub setup_completed: bool,
}

impl Default for StudioSettings {
    fn default() -> Self {
        let base_docs = dirs_default_projects();
        Self {
            default_projects_dir: base_docs,
            theme: "system".to_string(),
            font_size: 14,
            auto_save: false,
            auto_replace_arrows: true,
            opt_level: "O2".to_string(),
            setup_completed: false,
        }
    }
}

fn dirs_default_projects() -> String {
    #[cfg(windows)]
    {
        if let Ok(profile) = std::env::var("USERPROFILE") {
            return Path::new(&profile)
                .join("Documents")
                .join("AlgoLang")
                .to_string_lossy()
                .into_owned();
        }
    }
    if let Ok(home) = std::env::var("HOME") {
        return Path::new(&home)
            .join("Documents")
            .join("AlgoLang")
            .to_string_lossy()
            .into_owned();
    }
    "AlgoLang".to_string()
}

fn settings_file_path(app: &AppHandle) -> Result<PathBuf, String> {
    let dir = app
        .path()
        .app_config_dir()
        .map_err(|e| format!("Impossible de résoudre le dossier de configuration : {}", e))?;
    std::fs::create_dir_all(&dir)
        .map_err(|e| format!("Impossible de créer le dossier de configuration : {}", e))?;
    Ok(dir.join("settings.json"))
}

pub fn load_settings_from_disk(app: &AppHandle) -> StudioSettings {
    let Ok(path) = settings_file_path(app) else {
        return StudioSettings::default();
    };
    if let Ok(raw) = std::fs::read_to_string(&path) {
        if let Ok(mut parsed) = serde_json::from_str::<StudioSettings>(&raw) {
            if parsed.default_projects_dir.trim().is_empty() {
                parsed.default_projects_dir = dirs_default_projects();
            }
            return parsed;
        }
    }
    StudioSettings::default()
}

#[tauri::command]
pub fn get_studio_settings(app: AppHandle) -> StudioSettings {
    load_settings_from_disk(&app)
}

#[tauri::command]
pub fn save_studio_settings(app: AppHandle, settings: StudioSettings) -> Result<StudioSettings, String> {
    if !settings.default_projects_dir.trim().is_empty() {
        std::fs::create_dir_all(&settings.default_projects_dir)
            .map_err(|e| format!("Impossible de créer le dossier des projets : {}", e))?;
    }
    let path = settings_file_path(&app)?;
    let body = serde_json::to_string_pretty(&settings).map_err(|e| e.to_string())?;
    std::fs::write(&path, body).map_err(|e| e.to_string())?;
    Ok(settings)
}

#[tauri::command]
pub fn ensure_directory(path: String) -> Result<String, String> {
    let trimmed = path.trim();
    if trimmed.is_empty() {
        return Err("Chemin de dossier vide".to_string());
    }
    std::fs::create_dir_all(trimmed)
        .map_err(|e| format!("Impossible de créer « {} » : {}", trimmed, e))?;
    Ok(trimmed.to_string())
}

pub fn find_binary(prefixes: &[&str]) -> PathBuf {
    if let Ok(cur_exe) = std::env::current_exe() {
        if let Some(dir) = cur_exe.parent() {
            for name in prefixes {
                let candidate = dir.join(name);
                if candidate.exists() {
                    return candidate;
                }
            }
            let binaries_dir = dir.join("binaries");
            if let Ok(entries) = std::fs::read_dir(&binaries_dir) {
                for entry in entries.flatten() {
                    let s = entry.file_name().to_string_lossy().to_string();
                    for prefix in prefixes {
                        let stem = prefix.trim_end_matches(".exe");
                        if s.starts_with(stem) && entry.path().is_file() {
                            return entry.path();
                        }
                    }
                }
            }
        }
    }

    let manifest_dir = PathBuf::from(env!("CARGO_MANIFEST_DIR"));
    let bin_dir = manifest_dir.join("binaries");
    if let Ok(entries) = std::fs::read_dir(&bin_dir) {
        for entry in entries.flatten() {
            let s = entry.file_name().to_string_lossy().to_string();
            for prefix in prefixes {
                let stem = prefix.trim_end_matches(".exe");
                if s.starts_with(stem) && entry.path().is_file() {
                    return entry.path();
                }
            }
        }
    }

    if let Some(ide_dir) = manifest_dir.parent() {
        if let Some(repo_root) = ide_dir.parent() {
            for prefix in prefixes {
                let p = repo_root.join("build").join(prefix);
                if p.exists() {
                    return p;
                }
            }
        }
    }

    PathBuf::from(prefixes[0])
}

#[derive(Default)]
pub struct PtyState {
    pub inner: Arc<Mutex<Option<ActivePty>>>,
}

pub struct ActivePty {
    pub _master: Box<dyn MasterPty + Send>,
    pub writer: Box<dyn Write + Send>,
    pub killer: Box<dyn portable_pty::ChildKiller + Send + Sync>,
    pub run_id: u64,
}

static RUN_COUNTER: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(1);

pub fn shutdown_pty(inner: &Arc<Mutex<Option<ActivePty>>>) {
    let taken = inner.lock().ok().and_then(|mut guard| guard.take());
    if let Some(mut active) = taken {
        let _ = active.killer.kill();
    }
}

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CompileOutput {
    pub ok: bool,
    pub code: i32,
    pub output_path: String,
    pub diagnostics_text: String,
    pub raw_details: String,
}

fn normalized_opt(opt_level: &str) -> &'static str {
    match opt_level {
        "O0" | "-O0" => "-O0",
        "O1" | "-O1" => "-O1",
        "O3" | "-O3" => "-O3",
        _ => "-O2",
    }
}

pub fn prepend_msys_path(current_path: String) -> String {
    let msys_bin = r"C:\msys64\ucrt64\bin";
    if !Path::new(msys_bin).is_dir() {
        return current_path;
    }
    let filtered: Vec<&str> = current_path
        .split(';')
        .filter(|p| !p.is_empty() && !p.eq_ignore_ascii_case(msys_bin))
        .collect();
    if filtered.is_empty() {
        msys_bin.to_string()
    } else {
        format!("{};{}", msys_bin, filtered.join(";"))
    }
}

fn apply_msys_path(cmd: &mut Command) {
    #[cfg(windows)]
    {
        const CREATE_NO_WINDOW: u32 = 0x08000000;
        cmd.creation_flags(CREATE_NO_WINDOW);
        let next = prepend_msys_path(std::env::var("PATH").unwrap_or_default());
        cmd.env("PATH", next);
    }
}

fn apply_msys_path_pty(cmd: &mut CommandBuilder) {
    #[cfg(windows)]
    {
        let next = prepend_msys_path(std::env::var("PATH").unwrap_or_default());
        cmd.env("PATH", next);
    }
}

#[tauri::command]
pub fn run_program(
    app: AppHandle,
    state: State<'_, PtyState>,
    file_path: String,
    opt_level: Option<String>,
) -> Result<u64, String> {
    shutdown_pty(&state.inner);

    let exe = if cfg!(windows) {
        find_binary(&["algoc.exe", "algo.exe"])
    } else {
        find_binary(&["algoc", "algo"])
    };
    let is_driver = exe
        .file_name()
        .map(|s| s.to_string_lossy().to_lowercase().starts_with("algoc"))
        .unwrap_or(false);

    let pty_system = native_pty_system();
    let pair = pty_system
        .openpty(PtySize {
            rows: 28,
            cols: 110,
            pixel_width: 0,
            pixel_height: 0,
        })
        .map_err(|e| format!("Impossible d'ouvrir la console PTY : {}", e))?;

    let mut cmd = CommandBuilder::new(&exe);
    cmd.arg(if is_driver { "--run" } else { "run" });
    cmd.arg(&file_path);
    cmd.arg(normalized_opt(opt_level.as_deref().unwrap_or("O2")));
    if let Some(parent) = Path::new(&file_path).parent() {
        if parent.exists() {
            cmd.cwd(parent);
        }
    }
    apply_msys_path_pty(&mut cmd);

    let mut child = pair
        .slave
        .spawn_command(cmd)
        .map_err(|e| format!("Impossible d'exécuter le programme : {}", e))?;
    drop(pair.slave);

    let killer = child.clone_killer();
    let mut reader = pair
        .master
        .try_clone_reader()
        .map_err(|e| format!("Impossible de lire la sortie PTY : {}", e))?;
    let writer = pair
        .master
        .take_writer()
        .map_err(|e| format!("Impossible d'écrire vers le PTY : {}", e))?;

    let run_id = RUN_COUNTER.fetch_add(1, std::sync::atomic::Ordering::SeqCst);

    {
        let mut guard = state.inner.lock().map_err(|_| "Verrou PTY corrompu".to_string())?;
        *guard = Some(ActivePty {
            _master: pair.master,
            writer,
            killer,
            run_id,
        });
    }

    let app_reader = app.clone();
    let (done_tx, done_rx) = std::sync::mpsc::channel::<()>();
    std::thread::spawn(move || {
        let mut buf = [0u8; 4096];
        loop {
            match reader.read(&mut buf) {
                Ok(0) => break,
                Ok(n) => {
                    let text = String::from_utf8_lossy(&buf[..n]).into_owned();
                    let _ = app_reader.emit(
                        "pty://data",
                        serde_json::json!({ "runId": run_id, "data": text }),
                    );
                }
                Err(_) => break,
            }
        }
        let _ = done_tx.send(());
    });

    let state_arc = Arc::clone(&state.inner);
    let started = Instant::now();
    std::thread::spawn(move || {
        // Wait directly on the child process so Windows ConPTY never keeps the console alive after `Fin`.
        let exit_code: i32 = match child.wait() {
            Ok(status) => status.exit_code() as i32,
            Err(_) => 1,
        };

        // Give the PTY pipe a brief moment to flush remaining bytes before closing master.
        std::thread::sleep(std::time::Duration::from_millis(60));

        if let Ok(mut guard) = state_arc.lock() {
            if let Some(active) = guard.as_ref() {
                if active.run_id == run_id {
                    drop(guard.take());
                }
            }
        }

        // Wait briefly for the reader thread without hanging if ConPTY keeps a handle open.
        let _ = done_rx.recv_timeout(std::time::Duration::from_millis(200));

        let duration_ms = started.elapsed().as_millis() as u64;
        let _ = app.emit(
            "pty://exit",
            serde_json::json!({
                "runId": run_id,
                "code": exit_code,
                "durationMs": duration_ms
            }),
        );
    });

    Ok(run_id)
}

#[tauri::command]
pub fn pty_write(state: State<'_, PtyState>, data: String) -> Result<(), String> {
    let mut guard = state.inner.lock().map_err(|_| "Verrou PTY corrompu".to_string())?;
    let Some(active) = guard.as_mut() else {
        return Ok(());
    };
    active
        .writer
        .write_all(data.as_bytes())
        .map_err(|e| e.to_string())?;
    active.writer.flush().map_err(|e| e.to_string())?;
    Ok(())
}

#[tauri::command]
pub fn pty_resize(state: State<'_, PtyState>, rows: u16, cols: u16) -> Result<(), String> {
    let guard = state.inner.lock().map_err(|_| "Verrou PTY corrompu".to_string())?;
    let Some(active) = guard.as_ref() else {
        return Ok(());
    };
    let _ = active._master.resize(PtySize {
        rows: rows.max(4),
        cols: cols.max(20),
        pixel_width: 0,
        pixel_height: 0,
    });
    Ok(())
}

#[tauri::command]
pub fn stop_program(state: State<'_, PtyState>) -> Result<(), String> {
    shutdown_pty(&state.inner);
    Ok(())
}

#[tauri::command]
pub fn compile_program(file_path: String, opt_level: Option<String>) -> Result<CompileOutput, String> {
    let exe = if cfg!(windows) {
        find_binary(&["algoc.exe", "algo.exe"])
    } else {
        find_binary(&["algoc", "algo"])
    };
    let is_driver = exe
        .file_name()
        .map(|s| s.to_string_lossy().to_lowercase().starts_with("algoc"))
        .unwrap_or(false);

    let p = Path::new(&file_path);
    let stem = p
        .with_extension("")
        .to_string_lossy()
        .into_owned();
    let out_path = if cfg!(windows) {
        format!("{}.exe", stem)
    } else {
        stem
    };

    let mut cmd = Command::new(&exe);
    if !is_driver {
        cmd.arg("build");
    }
    cmd.arg(&file_path)
        .arg(normalized_opt(opt_level.as_deref().unwrap_or("O2")))
        .arg("-o")
        .arg(&out_path)
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    apply_msys_path(&mut cmd);

    let output = cmd
        .output()
        .map_err(|e| format!("Impossible de compiler : {}", e))?;
    let code = output.status.code().unwrap_or(1);
    let stdout = String::from_utf8_lossy(&output.stdout).into_owned();
    let stderr = String::from_utf8_lossy(&output.stderr).into_owned();

    let mut user_errors = Vec::new();
    for line in stderr.lines() {
        if line.contains(": erreur :") {
            user_errors.push(line.to_string());
        }
    }

    Ok(CompileOutput {
        ok: output.status.success(),
        code,
        output_path: out_path,
        diagnostics_text: user_errors.join("\n"),
        raw_details: format!("{}{}", stdout, stderr).trim().to_string(),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn pty_stops_cleanly_when_program_reaches_fin() {
        let manifest_dir = PathBuf::from(env!("CARGO_MANIFEST_DIR"));
        let repo_root = manifest_dir.parent().unwrap().parent().unwrap();
        let example = repo_root.join("examples").join("max.algo");
        if !example.exists() {
            return;
        }
        let exe = if cfg!(windows) {
            find_binary(&["algoc.exe", "algo.exe"])
        } else {
            find_binary(&["algoc", "algo"])
        };
        if !exe.exists() {
            return;
        }
        let is_driver = exe
            .file_name()
            .map(|s| s.to_string_lossy().to_lowercase().starts_with("algoc"))
            .unwrap_or(false);

        let pty_system = native_pty_system();
        let pair = pty_system
            .openpty(PtySize {
                rows: 24,
                cols: 80,
                pixel_width: 0,
                pixel_height: 0,
            })
            .unwrap();
        let mut cmd = CommandBuilder::new(&exe);
        cmd.arg(if is_driver { "--run" } else { "run" });
        cmd.arg(&example);
        apply_msys_path_pty(&mut cmd);

        let mut child = pair.slave.spawn_command(cmd).unwrap();
        drop(pair.slave);
        let mut reader = pair.master.try_clone_reader().unwrap();
        let (done_tx, done_rx) = std::sync::mpsc::channel::<String>();

        std::thread::spawn(move || {
            let mut out = String::new();
            let mut buf = [0u8; 1024];
            while let Ok(n) = reader.read(&mut buf) {
                if n == 0 {
                    break;
                }
                out.push_str(&String::from_utf8_lossy(&buf[..n]));
            }
            let _ = done_tx.send(out);
        });

        let status = child.wait().unwrap();
        assert_eq!(status.exit_code(), 0);
        std::thread::sleep(std::time::Duration::from_millis(60));
        drop(pair.master);
        let out = done_rx
            .recv_timeout(std::time::Duration::from_secs(2))
            .unwrap_or_default();
        assert!(out.contains('8'), "Expected '8' in PTY output, got: {:?}", out);
    }
}
