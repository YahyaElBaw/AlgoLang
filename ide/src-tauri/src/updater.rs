use serde::{Deserialize, Serialize};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use tauri::{AppHandle, Manager};

#[cfg(windows)]
use std::os::windows::process::CommandExt;

use crate::lsp_bridge::{shutdown_lsp, LspState};
use crate::pty_runner::{shutdown_pty, PtyState};

const UPDATE_MANIFEST_URL: &str = "https://yahyaelbaw.github.io/AlgoLang/downloads/version.json";
const DEFAULT_SETUP_URL: &str =
    "https://yahyaelbaw.github.io/AlgoLang/downloads/AlgoLang-Studio-Setup.exe";

#[derive(Debug, Clone, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct UpdateInfo {
    pub current_version: String,
    pub latest_version: String,
    pub update_available: bool,
    pub download_url: String,
    pub sha256: String,
    pub is_msix: bool,
}

#[derive(Debug, Deserialize)]
#[serde(rename_all = "camelCase")]
struct RemoteManifest {
    version: String,
    #[serde(default)]
    sha256: String,
    #[serde(default)]
    download_url: String,
}

fn parse_semver(raw: &str) -> Option<(u64, u64, u64)> {
    let trimmed = raw.trim().trim_start_matches('v').trim_start_matches('V');
    let mut parts = trimmed.split('.');
    let major = parts.next()?.parse::<u64>().ok()?;
    let minor = parts.next().unwrap_or("0").parse::<u64>().ok()?;
    let patch_str = parts.next().unwrap_or("0").split(['-', '+']).next()?;
    let patch = patch_str.parse::<u64>().ok()?;
    Some((major, minor, patch))
}

pub fn semver_is_newer(latest: &str, current: &str) -> bool {
    match (parse_semver(latest), parse_semver(current)) {
        (Some(l), Some(c)) => l > c,
        _ => false,
    }
}

fn is_msix_path(exe_path: &Path) -> bool {
    let s = exe_path.to_string_lossy().to_lowercase();
    s.contains("\\windowsapps\\") || s.contains("/windowsapps/")
}

fn resolve_install_root(exe_path: &Path) -> PathBuf {
    let Some(parent) = exe_path.parent() else {
        return PathBuf::from(".");
    };
    let folder_name = parent
        .file_name()
        .map(|s| s.to_string_lossy().to_lowercase())
        .unwrap_or_default();
    if folder_name == "studio" {
        if let Some(root) = parent.parent() {
            return root.to_path_buf();
        }
    }
    parent.to_path_buf()
}

#[cfg(windows)]
fn run_hidden_powershell(script: &str) -> Result<String, String> {
    const CREATE_NO_WINDOW: u32 = 0x08000000;
    let output = Command::new("powershell.exe")
        .args([
            "-NoProfile",
            "-NonInteractive",
            "-WindowStyle",
            "Hidden",
            "-Command",
            script,
        ])
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .creation_flags(CREATE_NO_WINDOW)
        .output()
        .map_err(|e| format!("Impossible d'exécuter PowerShell : {}", e))?;

    if !output.status.success() {
        let err = String::from_utf8_lossy(&output.stderr).trim().to_string();
        return Err(if err.is_empty() {
            "Échec réseau lors de la vérification des mises à jour".to_string()
        } else {
            err
        });
    }
    Ok(String::from_utf8_lossy(&output.stdout).trim().to_string())
}

#[cfg(not(windows))]
fn run_hidden_powershell(_script: &str) -> Result<String, String> {
    Err("La mise à jour intégrée automatique est prise en charge sous Windows.".to_string())
}

#[tauri::command]
pub fn get_app_version() -> String {
    env!("CARGO_PKG_VERSION").to_string()
}

#[tauri::command]
pub fn check_app_update() -> Result<UpdateInfo, String> {
    let current = env!("CARGO_PKG_VERSION").to_string();
    let is_msix = std::env::current_exe()
        .map(|p| is_msix_path(&p))
        .unwrap_or(false);

    let ps = format!(
        "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; \
         $ProgressPreference = 'SilentlyContinue'; \
         (Invoke-WebRequest -UseBasicParsing -TimeoutSec 6 -Uri '{}').Content",
        UPDATE_MANIFEST_URL
    );
    let body = run_hidden_powershell(&ps)?;
    let manifest: RemoteManifest = serde_json::from_str(&body)
        .map_err(|e| format!("Manifeste de mise à jour invalide : {}", e))?;

    let latest = manifest.version.trim().to_string();
    let update_available = semver_is_newer(&latest, &current);
    let download_url = if manifest.download_url.trim().is_empty() {
        DEFAULT_SETUP_URL.to_string()
    } else {
        manifest.download_url.trim().to_string()
    };

    Ok(UpdateInfo {
        current_version: current,
        latest_version: latest,
        update_available,
        download_url,
        sha256: manifest.sha256.trim().to_string(),
        is_msix,
    })
}

#[tauri::command]
pub fn install_app_update(
    app: AppHandle,
    download_url: String,
    expected_sha256: String,
) -> Result<(), String> {
    let url = download_url.trim();
    if !url.starts_with("https://") {
        return Err("URL de mise à jour non sécurisée.".to_string());
    }
    let exe_path = std::env::current_exe()
        .map_err(|e| format!("Impossible de localiser l'exécutable : {}", e))?;
    if is_msix_path(&exe_path) {
        return Err(
            "Version Microsoft Store détectée : mettez à jour AlgoLang Studio via le Microsoft Store."
                .to_string(),
        );
    }

    let install_root = resolve_install_root(&exe_path);
    let temp_setup = std::env::temp_dir().join("AlgoLang-Studio-Setup-update.exe");
    let temp_str = temp_setup.to_string_lossy().replace('\'', "''");
    let url_escaped = url.replace('\'', "''");
    let expected_norm = expected_sha256.trim().to_uppercase();

    let download_ps = format!(
        "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; \
         $ProgressPreference = 'SilentlyContinue'; \
         Invoke-WebRequest -UseBasicParsing -TimeoutSec 120 -Uri '{}' -OutFile '{}'; \
         (Get-FileHash -Path '{}' -Algorithm SHA256).Hash.ToUpperInvariant()",
        url_escaped, temp_str, temp_str
    );
    let actual_hash = run_hidden_powershell(&download_ps)?.to_uppercase();

    if !expected_norm.is_empty() && actual_hash != expected_norm {
        let _ = std::fs::remove_file(&temp_setup);
        return Err(format!(
            "Vérification SHA-256 échouée (attendu {}, reçu {}).",
            expected_norm, actual_hash
        ));
    }

    #[cfg(windows)]
    {
        const CREATE_NO_WINDOW: u32 = 0x08000000;
        const DETACHED_PROCESS: u32 = 0x00000008;
        let script = format!(
            "ping -n 2 127.0.0.1 >nul & \"{}\" /S /D={} & start \"\" \"{}\"",
            temp_setup.display(),
            install_root.display(),
            exe_path.display()
        );
        Command::new("cmd.exe")
            .args(["/C", &script])
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .creation_flags(CREATE_NO_WINDOW | DETACHED_PROCESS)
            .spawn()
            .map_err(|e| format!("Impossible de lancer la mise à jour : {}", e))?;
    }

    let lsp = app.state::<LspState>();
    shutdown_lsp(&lsp.inner);
    let pty = app.state::<PtyState>();
    shutdown_pty(&pty.inner);
    app.exit(0);
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn semver_comparison_handles_v_prefix_and_ordering() {
        assert!(semver_is_newer("1.1.18", "1.1.17"));
        assert!(semver_is_newer("v1.2.0", "1.1.99"));
        assert!(semver_is_newer("2.0.0", "1.9.9"));
        assert!(!semver_is_newer("1.1.17", "1.1.17"));
        assert!(!semver_is_newer("1.1.4", "1.1.17"));
    }

    #[test]
    fn install_root_unwraps_studio_subfolder() {
        let p = Path::new(r"D:\Algo\studio\algolang-studio.exe");
        assert_eq!(resolve_install_root(p), Path::new(r"D:\Algo"));
        assert!(!is_msix_path(p));
        assert!(is_msix_path(Path::new(
            r"C:\Program Files\WindowsApps\YahyaElBaw.AlgoLangStudio_1.1.17.0_x64__abc\algolang-studio.exe"
        )));
    }
}
