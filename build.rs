fn main() {
    println!("cargo:rerun-if-changed=native/picker.cpp");
    println!("cargo:rerun-if-changed=assets/PxPlus_IBM_VGA8.ttf");
    let dst = std::path::PathBuf::from(std::env::var_os("OUT_DIR").unwrap()).join("ui.ttf");
    let src = std::path::Path::new("assets/PxPlus_IBM_VGA8.ttf");
    if src.is_file() {
        std::fs::copy(src, &dst).expect("copy font into OUT_DIR");
    } else {
        std::fs::write(&dst, b"").expect("create empty font placeholder");
        println!("cargo:warning=VGA font not present; using system Consolas");
    }
    if std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("windows") {
        cc::Build::new()
            .cpp(true)
            .static_crt(true)
            .file("native/picker.cpp")
            .flag_if_supported("/std:c++17")
            .flag_if_supported("/utf-8")
            .flag_if_supported("/EHsc")
            .define("UNICODE", None)
            .define("_UNICODE", None)
            .define("NOMINMAX", None)
            .compile("remoji_native");
        for lib in ["user32", "gdi32", "shell32", "advapi32", "d2d1", "dwrite", "psapi", "ole32", "windowscodecs"] {
            println!("cargo:rustc-link-lib={lib}");
        }
    }
}
