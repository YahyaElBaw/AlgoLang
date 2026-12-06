use std::io::{BufRead, BufReader, Read, Write};
use std::path::PathBuf;
use std::process::{Child, ChildStdin, Command, Stdio};
use std::sync::{Arc, Mutex};
use tauri::{AppHandle, Emitter, State};

#[cfg(windows)]
use std::os::windows::process::CommandExt;

#[derive(Default)]
pub struct LspState {
    pub inner: Arc<Mutex<Option<LspProcess>>>,
}

pub struct LspProcess {
    pub child: Child,
    pub stdin: ChildStdin,
}

fn find_compiler_exe() -> Result<PathBuf, String> {
    if cfg!(windows) {
        Ok(crate::pty_runner::find_binary(&["algoc.exe", "algo.exe"]))
    } else {
        Ok(crate::pty_runner::find_binary(&["algoc", "algo"]))
    }
}

fn lsp_flag_for(exe: &PathBuf) -> &'static str {
    let name = exe
        .file_name()
        .map(|s| s.to_string_lossy().to_lowercase())
        .unwrap_or_default();
    if name.starts_with("algoc") {
        "--lsp"
    } else {
        "lsp"
    }
}

fn read_lsp_frame<R: Read>(reader: &mut BufReader<R>) -> std::io::Result<Option<String>> {
    let mut content_length: Option<usize> = None;
    let mut line = String::new();

    loop {
        line.clear();
        let n = reader.read_line(&mut line)?;
        if n == 0 {
            return Ok(None);
        }
        let trimmed = line.trim_end_matches(['\r', '\n']);
        if trimmed.is_empty() {
            if content_length.is_some() {
                break;
            }
            continue;
        }
        if let Some((key, val)) = trimmed.split_once(':') {
            if key.trim().eq_ignore_ascii_case("Content-Length") {
                if let Ok(len) = val.trim().parse::<usize>() {
                    content_length = Some(len);
                }
            }
        }
    }

    let len = content_length.unwrap_or(0);
    if len == 0 {
        return Ok(None);
    }
    let mut buf = vec![0u8; len];
    reader.read_exact(&mut buf)?;
    Ok(Some(String::from_utf8_lossy(&buf).into_owned()))
}

#[tauri::command]
pub fn lsp_start(app: AppHandle, state: State<'_, LspState>) -> Result<(), String> {
    let mut guard = state.inner.lock().map_err(|_| "Verrou LSP corrompu".to_string())?;
    if guard.is_some() {
        return Ok(());
    }

    let exe = find_compiler_exe()?;
    let flag = lsp_flag_for(&exe);

    let mut cmd = Command::new(&exe);
    cmd.arg(flag)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());

    #[cfg(windows)]
    {
        const CREATE_NO_WINDOW: u32 = 0x08000000;
        cmd.creation_flags(CREATE_NO_WINDOW);
        let next = crate::pty_runner::prepend_msys_path(std::env::var("PATH").unwrap_or_default());
        cmd.env("PATH", next);
    }

    let mut child = cmd
        .spawn()
        .map_err(|e| format!("Impossible de démarrer {:?} {}: {}", exe, flag, e))?;

    let stdin = child
        .stdin
        .take()
        .ok_or_else(|| "Impossible d'ouvrir stdin du LSP".to_string())?;
    let stdout = child
        .stdout
        .take()
        .ok_or_else(|| "Impossible d'ouvrir stdout du LSP".to_string())?;
    let stderr = child.stderr.take();

    let app_out = app.clone();
    std::thread::spawn(move || {
        let mut reader = BufReader::new(stdout);
        while let Ok(Some(body)) = read_lsp_frame(&mut reader) {
            if let Ok(val) = serde_json::from_str::<serde_json::Value>(&body) {
                let _ = app_out.emit("lsp://message", val);
            }
        }
        let _ = app_out.emit(
            "lsp://status",
            serde_json::json!({ "status": "stopped" }),
        );
    });

    if let Some(err_stream) = stderr {
        let app_err = app.clone();
        std::thread::spawn(move || {
            let mut reader = BufReader::new(err_stream);
            let mut line = String::new();
            while let Ok(n) = reader.read_line(&mut line) {
                if n == 0 {
                    break;
                }
                let trimmed = line.trim();
                if !trimmed.is_empty() {
                    let _ = app_err.emit(
                        "lsp://status",
                        serde_json::json!({ "status": "error", "detail": trimmed }),
                    );
                }
                line.clear();
            }
        });
    }

    *guard = Some(LspProcess { child, stdin });
    Ok(())
}

#[tauri::command]
pub fn lsp_send(state: State<'_, LspState>, message: serde_json::Value) -> Result<(), String> {
    let mut guard = state.inner.lock().map_err(|_| "Verrou LSP corrompu".to_string())?;
    let proc = guard
        .as_mut()
        .ok_or_else(|| "Le serveur LSP n'est pas démarré".to_string())?;
    let body = serde_json::to_string(&message).map_err(|e| e.to_string())?;
    let header = format!("Content-Length: {}\r\n\r\n", body.len());
    proc.stdin
        .write_all(header.as_bytes())
        .map_err(|e| e.to_string())?;
    proc.stdin
        .write_all(body.as_bytes())
        .map_err(|e| e.to_string())?;
    proc.stdin.flush().map_err(|e| e.to_string())?;
    Ok(())
}

pub fn shutdown_lsp(inner: &Arc<Mutex<Option<LspProcess>>>) {
    if let Ok(mut guard) = inner.lock() {
        if let Some(mut proc) = guard.take() {
            let _ = proc.child.kill();
            let _ = proc.child.wait();
        }
    }
}

#[tauri::command]
pub fn lsp_stop(state: State<'_, LspState>) -> Result<(), String> {
    shutdown_lsp(&state.inner);
    Ok(())
}
