fn main() {
    #[cfg(windows)]
    {
        // Ensure MSYS2 UCRT64 bin precedes Rust's self-contained dir on GNU hosts
        // so windres/gcc resolve matching UCRT runtime DLLs during resource compilation.
        let msys_ucrt = std::path::Path::new(r"C:\msys64\ucrt64\bin");
        if msys_ucrt.is_dir() {
            if let Ok(path) = std::env::var("PATH") {
                std::env::set_var("PATH", format!("{};{}", msys_ucrt.display(), path));
            }
        }
    }
    tauri_build::build()
}
