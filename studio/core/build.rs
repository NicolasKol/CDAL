//! Embeds docs/reference/ids.json (the generated ID catalog) compressed, so the app works offline and stays small.
use std::io::Write;
use std::path::PathBuf;

fn main() {
    let manifest = PathBuf::from(std::env::var("CARGO_MANIFEST_DIR").unwrap());
    let catalog = manifest.join("../../docs/reference/ids.json");
    println!("cargo:rerun-if-changed={}", catalog.display());
    let raw = std::fs::read(&catalog).unwrap_or_else(|e| panic!("{}: {e} (build from a CDAL checkout)", catalog.display()));
    let mut enc = flate2::write::DeflateEncoder::new(Vec::new(), flate2::Compression::best());
    enc.write_all(&raw).unwrap();
    let out = PathBuf::from(std::env::var("OUT_DIR").unwrap()).join("ids.json.deflate");
    std::fs::write(out, enc.finish().unwrap()).unwrap();

    // The newest released CDAL this Studio knows: the first "## X.Y.Z" heading in CHANGELOG.md. The header's
    // CDAL_VERSION_STRING is the development version (the next release), so it's only the fallback.
    let changelog = manifest.join("../../CHANGELOG.md");
    let hpp = manifest.join("../../include/cdal/cdal.hpp");
    println!("cargo:rerun-if-changed={}", changelog.display());
    println!("cargo:rerun-if-changed={}", hpp.display());
    let released = std::fs::read_to_string(&changelog).unwrap_or_default().lines().find_map(|l| {
        let v = l.strip_prefix("## ")?.trim().trim_start_matches('v');
        let ok = !v.is_empty()
            && v.split('.').count() == 3
            && v.split('.').all(|p| !p.is_empty() && p.chars().all(|c| c.is_ascii_digit()));
        ok.then(|| v.to_string())
    });
    let ver = released.unwrap_or_else(|| {
        std::fs::read_to_string(&hpp)
            .unwrap_or_default()
            .lines()
            .find_map(|l| l.trim().strip_prefix("#define CDAL_VERSION_STRING"))
            .map(|v| v.trim().trim_matches('"').to_string())
            .unwrap_or_else(|| "0.0.0".into())
    });
    println!("cargo:rustc-env=CDAL_KNOWN_VERSION={ver}");

    // Studio's translations (studio/locales/<lang>.json, docs/maintainers/TRANSLATING.md): every catalog there is
    // embedded, so a new language needs no code change. src/i18n.rs includes the list.
    let locales = manifest.join("../locales");
    println!("cargo:rerun-if-changed={}", locales.display());
    let mut names: Vec<String> = std::fs::read_dir(&locales)
        .map(|d| {
            d.filter_map(|e| e.ok())
                .map(|e| e.path())
                .filter(|p| p.extension().is_some_and(|x| x == "json"))
                .filter_map(|p| p.file_stem().map(|s| s.to_string_lossy().into_owned()))
                .collect()
        })
        .unwrap_or_default();
    names.sort();
    let mut code = String::from("pub static CATALOGS: &[(&str, &str)] = &[\n");
    for n in &names {
        let path = locales.join(format!("{n}.json"));
        println!("cargo:rerun-if-changed={}", path.display());
        code += &format!("    ({n:?}, include_str!({:?})),\n", path.display().to_string());
    }
    code += "];\n";
    std::fs::write(PathBuf::from(std::env::var("OUT_DIR").unwrap()).join("locales.rs"), code).unwrap();
}
