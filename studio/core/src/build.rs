//! Building a ported mod and putting it into the game: the last two steps an author used to do by hand
//! after a port. CMake projects build with the CMake that Visual Studio installs (or one on PATH) into
//! `build/cdal-studio`; Visual Studio solutions and projects build with MSBuild. Release, x64.

use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::SystemTime;

use serde::Serialize;

use crate::i18n::tr;
use crate::{Error, Result};

#[derive(Debug, Clone, Serialize)]
pub struct BuildResult {
    pub ok: bool,
    /// "cmake" or "msbuild".
    pub tool: String,
    /// The commands run, for the log and for running them by hand.
    pub commands: Vec<String>,
    /// The built mods (`.asi`, or `.dll` when the project makes one), newest first. Never `cdal.dll`.
    pub outputs: Vec<String>,
    /// Lines that name an error, at most 20.
    pub errors: Vec<String>,
    /// The end of the build output, at most 200 lines.
    pub log: Vec<String>,
}

#[derive(Debug, Clone, Serialize)]
pub struct Installed {
    pub path: String,
    /// Where the file that was there before went, if there was one.
    pub backup: Option<String>,
}

/// The build folder Studio uses for CMake projects. It sits under `build/`, which the scan skips.
pub const CMAKE_DIR: &str = "build/cdal-studio";

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Project {
    CMake(PathBuf),
    /// A `.sln`, or a `.vcxproj` when there is no solution.
    MsBuild(PathBuf),
}

/// What builds this mod: a `CMakeLists.txt` at its root, else a solution, else a C++ project (top two levels).
pub fn find_project(folder: &Path) -> Option<Project> {
    if folder.join("CMakeLists.txt").is_file() {
        return Some(Project::CMake(folder.to_path_buf()));
    }
    fn look(dir: &Path, sln: &mut Vec<PathBuf>, vcx: &mut Vec<PathBuf>) {
        if let Ok(rd) = std::fs::read_dir(dir) {
            for e in rd.flatten() {
                let p = e.path();
                match p.extension().and_then(|x| x.to_str()).map(str::to_ascii_lowercase).as_deref() {
                    Some("sln") | Some("slnx") => sln.push(p),
                    Some("vcxproj") => vcx.push(p),
                    _ => {}
                }
            }
        }
    }
    let mut sln = Vec::new();
    let mut vcx = Vec::new();
    look(folder, &mut sln, &mut vcx);
    if sln.is_empty() && vcx.is_empty() {
        if let Ok(rd) = std::fs::read_dir(folder) {
            for e in rd.flatten().filter(|e| e.path().is_dir()) {
                look(&e.path(), &mut sln, &mut vcx);
            }
        }
    }
    sln.sort();
    vcx.sort();
    sln.into_iter().chain(vcx).next().map(Project::MsBuild)
}

/// Visual Studio's installer tool, which says where Visual Studio and its tools are.
fn vswhere() -> Option<PathBuf> {
    let base = std::env::var_os("ProgramFiles(x86)").map(PathBuf::from)?;
    Some(base.join("Microsoft Visual Studio").join("Installer").join("vswhere.exe")).filter(|p| p.is_file())
}

fn vswhere_query(args: &[&str]) -> Option<String> {
    let out = hidden(Command::new(vswhere()?).args(["-latest", "-products", "*"]).args(args))
        .output()
        .ok()?;
    let s = String::from_utf8_lossy(&out.stdout).lines().next()?.trim().to_string();
    (!s.is_empty()).then_some(s)
}

/// The newest Visual Studio with the C++ tools: its folder, major version and year (for the CMake generator).
fn visual_studio() -> Option<(PathBuf, String, String)> {
    let req = ["-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"];
    let path = vswhere_query(&[&req[..], &["-property", "installationPath"]].concat())?;
    let ver = vswhere_query(&[&req[..], &["-property", "installationVersion"]].concat())?;
    let year = vswhere_query(&[&req[..], &["-property", "catalog_productLineVersion"]].concat())?;
    let major = ver.split('.').next()?.to_string();
    Some((PathBuf::from(path), major, year))
}

fn on_path(exe: &str) -> Option<PathBuf> {
    let out = hidden(Command::new("where.exe").arg(exe)).output().ok()?;
    let s = String::from_utf8_lossy(&out.stdout).lines().next()?.trim().to_string();
    (!s.is_empty()).then(|| PathBuf::from(s))
}

#[cfg(windows)]
fn hidden(c: &mut Command) -> &mut Command {
    use std::os::windows::process::CommandExt;
    c.creation_flags(0x0800_0000) // CREATE_NO_WINDOW
}

#[cfg(not(windows))]
fn hidden(c: &mut Command) -> &mut Command {
    c
}

fn quote(a: &str) -> String {
    if a.contains(' ') {
        format!("\"{a}\"")
    } else {
        a.to_string()
    }
}

/// Runs one step, adding its output to `log`. Returns whether it succeeded.
fn step(exe: &Path, args: &[String], dir: &Path, commands: &mut Vec<String>, log: &mut Vec<String>) -> Result<bool> {
    commands.push(format!(
        "{} {}",
        quote(&exe.display().to_string()),
        args.iter().map(|a| quote(a)).collect::<Vec<_>>().join(" ")
    ));
    let out = hidden(Command::new(exe).args(args).current_dir(dir))
        .output()
        .map_err(|e| Error::new(format!("couldn't start {}: {e}", exe.display())))?;
    for s in [&out.stdout, &out.stderr] {
        log.extend(String::from_utf8_lossy(s).lines().map(str::to_string));
    }
    Ok(out.status.success())
}

fn is_error(l: &str) -> bool {
    let t = l.to_ascii_lowercase();
    t.contains(": error ")
        || t.contains(": fatal error ")
        || t.contains("cmake error")
        || t.contains(" error lnk")
        || t.contains(": error:")
}

/// `.asi` and `.dll` files under `dir` written at or after `since` (skips `.git`, `node_modules` and cdal.dll).
fn new_outputs(dir: &Path, since: SystemTime) -> Vec<(SystemTime, PathBuf)> {
    let mut out = Vec::new();
    let mut stack = vec![(dir.to_path_buf(), 0)];
    while let Some((d, depth)) = stack.pop() {
        let Ok(rd) = std::fs::read_dir(&d) else { continue };
        for e in rd.flatten() {
            let p = e.path();
            let name = e.file_name().to_string_lossy().to_ascii_lowercase();
            if p.is_dir() {
                if depth < 8 && name != ".git" && name != "node_modules" {
                    stack.push((p, depth + 1));
                }
            } else if (name.ends_with(".asi") || name.ends_with(".dll")) && name != "cdal.dll" {
                if let Ok(t) = e.metadata().and_then(|m| m.modified()) {
                    if t >= since {
                        out.push((t, p));
                    }
                }
            }
        }
    }
    out
}

/// Builds the mod in `folder` (Release, x64) and lists what it built.
pub fn build(folder: &Path) -> Result<BuildResult> {
    let project = find_project(folder).ok_or_else(|| {
        Error::new(
            "No CMakeLists.txt, .sln or .vcxproj in this folder, so Studio can't build it. Build it the way you always do.",
        )
    })?;
    // Files keep their own modification time when copied, so "new" means written from a second before now.
    let since = SystemTime::now() - std::time::Duration::from_secs(1);
    let vs = visual_studio();
    let mut commands = Vec::new();
    let mut log = Vec::new();
    let (tool, ok, out_dir) = match &project {
        Project::CMake(root) => {
            let vs_cmake = vs.as_ref().map(|(p, ..)| {
                p.join("Common7")
                    .join("IDE")
                    .join("CommonExtensions")
                    .join("Microsoft")
                    .join("CMake")
                    .join("CMake")
                    .join("bin")
                    .join("cmake.exe")
            });
            let cmake = vs_cmake.filter(|p| p.is_file()).or_else(|| on_path("cmake")).ok_or_else(|| {
                Error::new(tr("CMake wasn't found. Install Visual Studio 2022 (or its Build Tools) with \"Desktop development with C++\" and \"C++ CMake tools for Windows\".", &[]))
            })?;
            let mut configure: Vec<String> = vec!["-S".into(), ".".into(), "-B".into(), CMAKE_DIR.into()];
            if let Some((_, major, year)) = &vs {
                configure.extend([
                    "-G".into(),
                    format!("Visual Studio {major} {year}"),
                    "-A".into(),
                    "x64".into(),
                ]);
            }
            let mut ok = step(&cmake, &configure, root, &mut commands, &mut log)?;
            if ok {
                let b: Vec<String> = ["--build", CMAKE_DIR, "--config", "Release"].map(String::from).to_vec();
                ok = step(&cmake, &b, root, &mut commands, &mut log)?;
            }
            ("cmake", ok, root.join("build").join("cdal-studio"))
        }
        Project::MsBuild(file) => {
            let msbuild = vswhere_query(&[
                "-requires",
                "Microsoft.Component.MSBuild",
                "-find",
                "MSBuild\\**\\Bin\\MSBuild.exe",
            ])
            .map(PathBuf::from)
            .or_else(|| on_path("msbuild"))
            .ok_or_else(|| {
                Error::new(tr("MSBuild wasn't found. Install Visual Studio 2022 (or its Build Tools) with \"Desktop development with C++\".", &[]))
            })?;
            let args: Vec<String> = vec![
                file.display().to_string(),
                "/p:Configuration=Release".into(),
                "/p:Platform=x64".into(),
                "/m".into(),
                "/nodeReuse:false".into(),
                "/nologo".into(),
                "/v:minimal".into(),
            ];
            let ok = step(&msbuild, &args, folder, &mut commands, &mut log)?;
            ("msbuild", ok, folder.to_path_buf())
        }
    };
    let mut outs = if ok { new_outputs(&out_dir, since) } else { vec![] };
    if ok && outs.is_empty() {
        // Nothing was out of date, so nothing was written: the Release output from before is the build.
        outs = new_outputs(&out_dir, SystemTime::UNIX_EPOCH)
            .into_iter()
            .filter(|(_, p)| p.components().any(|c| c.as_os_str().eq_ignore_ascii_case("Release")))
            .collect();
    }
    // Newest first, and an .asi before a .dll of the same age.
    outs.sort_by(|a, b| b.0.cmp(&a.0).then_with(|| is_asi(&b.1).cmp(&is_asi(&a.1))));
    let mut errors: Vec<String> = log.iter().filter(|l| is_error(l)).map(|l| l.trim().to_string()).collect();
    errors.dedup();
    errors.truncate(20);
    let tail = log[log.len().saturating_sub(200)..].to_vec();
    Ok(BuildResult {
        ok,
        tool: tool.into(),
        commands,
        outputs: outs.into_iter().map(|(_, p)| p.display().to_string()).collect(),
        errors,
        log: tail,
    })
}

fn is_asi(p: &Path) -> bool {
    p.extension().is_some_and(|x| x.eq_ignore_ascii_case("asi"))
}

/// Copies a built mod into the game's `bin64` as `<name>.asi` (or `bin64\BSX\plugins\<name>.dll` when it
/// exports `bsx_plugin_query`). A file of that name already there is moved to
/// `bin64\CDAL\backup\mods\<name>-<time>.{asi,dll}` first, so nothing is lost.
pub fn install(output: &Path, bin64: &Path) -> Result<Installed> {
    if !output.is_file() {
        return Err(Error::new(format!("{} isn't there any more. Build again.", output.display())));
    }
    let bin64 = crate::doctor::normalize_game_path(bin64);
    if !bin64.join("CrimsonDesert.exe").is_file() {
        return Err(Error::new(format!(
            "{} isn't the game's bin64 folder (no CrimsonDesert.exe).",
            bin64.display()
        )));
    }
    let stem = output
        .file_stem()
        .ok_or_else(|| Error::new("the built file has no name"))?
        .to_string_lossy()
        .to_string();
    if stem.eq_ignore_ascii_case("cdal") {
        return Err(Error::new("That's cdal.dll, not your mod. Players install CDAL themselves."));
    }
    let is_bsx_plugin = std::fs::read(output)
        .ok()
        .is_some_and(|b| crate::pe::has_export_bytes(&b, "bsx_plugin_query"));
    let (target, ext) = if is_bsx_plugin {
        (bin64.join("BSX").join("plugins").join(format!("{stem}.dll")), "dll")
    } else {
        (bin64.join(format!("{stem}.asi")), "asi")
    };
    if let Some(parent) = target.parent() {
        std::fs::create_dir_all(parent).map_err(|e| Error::new(format!("couldn't make {}: {e}", parent.display())))?;
    }
    let mut backup = None;
    let same = target.is_file() && std::fs::read(&target).ok() == std::fs::read(output).ok();
    if target.is_file() && !same {
        let secs = SystemTime::now()
            .duration_since(SystemTime::UNIX_EPOCH)
            .map(|d| d.as_secs())
            .unwrap_or(0);
        let dir = bin64.join("CDAL").join("backup").join("mods");
        std::fs::create_dir_all(&dir).map_err(|e| Error::new(format!("couldn't make {}: {e}", dir.display())))?;
        let b = dir.join(format!("{stem}-{secs}.{ext}"));
        std::fs::rename(&target, &b).map_err(|e| {
            Error::new(format!(
                "couldn't move the old {} aside ({e}). Close the game and try again.",
                target.display()
            ))
        })?;
        backup = Some(b.display().to_string());
    }
    std::fs::copy(output, &target).map_err(|e| {
        Error::new(format!(
            "couldn't copy to {} ({e}). Close the game and try again.",
            target.display()
        ))
    })?;
    Ok(Installed {
        path: target.display().to_string(),
        backup,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn tmp(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("studio-build-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    #[test]
    fn finds_cmake_then_solution_then_project() {
        let d = tmp("find");
        assert_eq!(find_project(&d), None);
        std::fs::create_dir_all(d.join("proj")).unwrap();
        std::fs::write(d.join("proj/Mod.vcxproj"), "").unwrap();
        assert_eq!(find_project(&d), Some(Project::MsBuild(d.join("proj/Mod.vcxproj"))));
        std::fs::write(d.join("Mod.sln"), "").unwrap();
        assert_eq!(find_project(&d), Some(Project::MsBuild(d.join("Mod.sln"))));
        std::fs::write(d.join("CMakeLists.txt"), "").unwrap();
        assert_eq!(find_project(&d), Some(Project::CMake(d.clone())));
        let _ = std::fs::remove_dir_all(d);
    }

    #[test]
    fn install_backs_up_the_old_file_and_refuses_cdal() {
        let d = tmp("install");
        let bin64 = d.join("bin64");
        std::fs::create_dir_all(&bin64).unwrap();
        std::fs::write(bin64.join("CrimsonDesert.exe"), "").unwrap();
        std::fs::write(bin64.join("MyMod.asi"), "old").unwrap();
        let built = d.join("MyMod.dll");
        std::fs::write(&built, "new").unwrap();
        let r = install(&built, &bin64).unwrap();
        assert_eq!(std::fs::read_to_string(bin64.join("MyMod.asi")).unwrap(), "new");
        let b = r.backup.expect("the old file was kept");
        assert_eq!(std::fs::read_to_string(b).unwrap(), "old");
        // The same file again: nothing to keep.
        assert!(install(&built, &bin64).unwrap().backup.is_none());
        std::fs::write(d.join("cdal.dll"), "").unwrap();
        assert!(install(&d.join("cdal.dll"), &bin64).is_err());
        let empty = d.join("not_a_game");
        std::fs::create_dir_all(&empty).unwrap();
        assert!(install(&built, &empty).is_err(), "not a game folder");
        let _ = std::fs::remove_dir_all(d);
    }

    #[test]
    fn install_puts_bsx_plugins_in_bsx_plugins_folder() {
        let d = tmp("install-bsx");
        let bin64 = d.join("bin64");
        std::fs::create_dir_all(&bin64).unwrap();
        std::fs::write(bin64.join("CrimsonDesert.exe"), "").unwrap();

        let mut dll = vec![0u8; 0x300];
        dll[0..2].copy_from_slice(b"MZ");
        dll[0x3C..0x40].copy_from_slice(&0x80u32.to_le_bytes());
        dll[0x80..0x84].copy_from_slice(b"PE\0\0");
        dll[0x80 + 6..0x80 + 8].copy_from_slice(&1u16.to_le_bytes());
        dll[0x80 + 20..0x80 + 22].copy_from_slice(&240u16.to_le_bytes());
        dll[0x80 + 24..0x80 + 26].copy_from_slice(&0x20Bu16.to_le_bytes());
        dll[0x80 + 24 + 112..0x80 + 24 + 116].copy_from_slice(&0x200u32.to_le_bytes());
        dll[0x80 + 24 + 116..0x80 + 24 + 120].copy_from_slice(&40u32.to_le_bytes());
        let sec = 0x80 + 24 + 240;
        dll[sec + 8..sec + 12].copy_from_slice(&0x200u32.to_le_bytes());
        dll[sec + 12..sec + 16].copy_from_slice(&0x200u32.to_le_bytes());
        dll[sec + 16..sec + 20].copy_from_slice(&0x100u32.to_le_bytes());
        dll[sec + 20..sec + 24].copy_from_slice(&0x200u32.to_le_bytes());
        dll[0x200 + 24..0x200 + 28].copy_from_slice(&1u32.to_le_bytes());
        dll[0x200 + 32..0x200 + 36].copy_from_slice(&0x230u32.to_le_bytes());
        dll[0x230..0x234].copy_from_slice(&0x240u32.to_le_bytes());
        let sym = b"bsx_plugin_query\0";
        dll[0x240..0x240 + sym.len()].copy_from_slice(sym);

        let built = d.join("MyHud.dll");
        std::fs::write(&built, &dll).unwrap();
        // Passing the game root (parent of bin64) also normalizes cleanly.
        let r = install(&built, &d).unwrap();
        let expected = bin64.join("BSX").join("plugins").join("MyHud.dll");
        assert_eq!(PathBuf::from(&r.path), expected);
        assert!(expected.is_file());
        let _ = std::fs::remove_dir_all(d);
    }

    #[test]
    fn error_lines_are_recognised() {
        assert!(is_error(
            r"C:\Mods\x\src\a.cpp(12,5): error C2065: 'foo': undeclared identifier"
        ));
        assert!(is_error("CMake Error at CMakeLists.txt:3 (project):"));
        assert!(is_error("a.obj : error LNK2019: unresolved external symbol"));
        assert!(!is_error("Build succeeded. 0 error(s)"));
    }
}
