fn main() {
    println!("cargo:rerun-if-changed=../host/SystemAudio.swift");
    if std::env::var("CARGO_CFG_TARGET_OS").unwrap() == "macos" {
        let dest =
            std::path::PathBuf::from(std::env::var_os("OUT_DIR").unwrap()).join("SystemAudio");
        assert!(
            std::process::Command::new("swiftc")
                .args(["-parse-as-library", "-O", "../host/SystemAudio.swift", "-o"])
                .arg(dest)
                .status()
                .unwrap()
                .success()
        );
    }
}
