//! Downloads a mod's source from GitHub, so a built .asi whose source is linked can be ported in one
//! click. It uses the curl that ships with Windows 10 and 11 (it follows the system's proxy and
//! certificates), and unpacks the archive with the same care as any untrusted download: nothing is
//! written outside the target folder, links are skipped and sizes are capped.

use std::io::Read;
use std::path::{Component, Path, PathBuf};
use std::process::Command;

use crate::i18n::tr;
use crate::{scan, Error, Result};

/// A source archive bigger than this is not a mod.
const MAX_DOWNLOAD: u64 = 200 << 20;
const MAX_UNPACKED: u64 = 500 << 20;
const MAX_ENTRIES: usize = 50_000;

/// (owner, repository) from a GitHub link such as `https://github.com/owner/repo/tree/main/src`.
pub fn github_repo(url: &str) -> Option<(String, String)> {
    let rest = url
        .trim()
        .strip_prefix("https://")
        .or_else(|| url.trim().strip_prefix("http://"))?;
    let rest = rest.strip_prefix("www.").unwrap_or(rest);
    let rest = rest.strip_prefix("github.com/")?;
    let mut parts = rest.split(['/', '?', '#']).filter(|p| !p.is_empty());
    let owner = parts.next()?;
    let repo = parts.next()?.trim_end_matches(".git");
    let ok = |s: &str| {
        !s.is_empty() && s.chars().all(|c| c.is_ascii_alphanumeric() || matches!(c, '-' | '_' | '.')) && s != "." && s != ".."
    };
    // github.com/sponsors/x, /orgs/x and similar aren't repositories.
    if !ok(owner) || !ok(repo) || matches!(owner, "sponsors" | "orgs" | "settings" | "marketplace" | "topics") {
        return None;
    }
    Some((owner.to_string(), repo.to_string()))
}

/// Unpacks a .tar.gz into `dest`. Only plain files and folders are written, and only inside `dest`.
pub fn unpack_tar_gz(archive: impl Read, dest: &Path) -> Result<usize> {
    std::fs::create_dir_all(dest)?;
    let mut ar = tar::Archive::new(flate2::read::GzDecoder::new(archive));
    let (mut files, mut total) = (0usize, 0u64);
    for (n, entry) in ar
        .entries()
        .map_err(|e| Error::new(format!("the download isn't a source archive: {e}")))?
        .enumerate()
    {
        if n >= MAX_ENTRIES {
            return Err(Error::new("the archive holds more files than any mod; stopped unpacking"));
        }
        let mut e = entry.map_err(|e| Error::new(format!("the archive is damaged: {e}")))?;
        let kind = e.header().entry_type();
        if !(kind.is_file() || kind.is_dir()) {
            continue; // links, devices and GitHub's pax headers
        }
        let path = e
            .path()
            .map_err(|e| Error::new(format!("the archive is damaged: {e}")))?
            .into_owned();
        if path.components().any(|c| !matches!(c, Component::Normal(_))) {
            continue; // "..", absolute paths, drive letters: never outside dest
        }
        total = total.saturating_add(e.header().size().unwrap_or(0));
        if total > MAX_UNPACKED {
            return Err(Error::new(
                "the archive unpacks to more than 500 MB, far bigger than any mod; stopped",
            ));
        }
        let target = dest.join(&path);
        if kind.is_dir() {
            std::fs::create_dir_all(&target)?;
        } else {
            if let Some(d) = target.parent() {
                std::fs::create_dir_all(d)?;
            }
            let mut out = std::fs::File::create(&target)?;
            std::io::copy(&mut e, &mut out)?;
            files += 1;
        }
    }
    Ok(files)
}

/// Downloads a GitHub repository's source into `<parent>/<owner>__<repo>` and returns the folder
/// with the source in it. A folder already there from an earlier download is used as it is.
pub fn download_github(url: &str, parent: &Path) -> Result<PathBuf> {
    let (owner, repo) = github_repo(url).ok_or_else(|| Error::new(format!("{url} isn't a GitHub repository link")))?;
    let dest = parent.join(format!("{owner}__{repo}"));
    if std::fs::read_dir(&dest).map(|mut d| d.next().is_some()).unwrap_or(false) {
        return Ok(scan::source_root(&dest));
    }
    std::fs::create_dir_all(parent).map_err(|e| Error::new(format!("couldn't make {}: {e}", parent.display())))?;
    let tmp = parent.join(format!(".{owner}__{repo}.tar.gz.part"));
    let archive = format!("https://codeload.github.com/{owner}/{repo}/tar.gz/HEAD");
    let mut cmd = Command::new(if cfg!(windows) { "curl.exe" } else { "curl" });
    cmd.args(["-fsSL", "--proto", "=https", "--proto-redir", "=https", "--max-time", "180", "--max-filesize"])
        .arg(MAX_DOWNLOAD.to_string())
        .arg("-o")
        .arg(&tmp)
        .arg(&archive);
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000);
    }
    let out = cmd
        .output()
        .map_err(|e| {
            Error::new(format!(
                "couldn't run curl to download the source ({e}). Windows 10 and 11 include it; download {url} by hand instead (Code, Download ZIP) and drop the folder on Studio."
            ))
        })?;
    if !out.status.success() {
        let _ = std::fs::remove_file(&tmp);
        let why = String::from_utf8_lossy(&out.stderr).trim().to_string();
        let hint = if why.contains("404") {
            tr("The repository is private, renamed or deleted.", &[])
        } else if why.contains("resolve") || why.contains("connect") {
            tr("Studio couldn't reach GitHub: check the internet connection.", &[])
        } else {
            tr("Try again, or download it by hand (Code, Download ZIP) and drop the folder on Studio.", &[])
        };
        return Err(Error::new(tr("couldn't download {owner}/{repo}: {why}. {hint}", &[("owner", owner.to_string()), ("repo", repo.to_string()), ("why", why.clone()), ("hint", hint)])));
    }
    let f = std::fs::File::open(&tmp)?;
    let r = unpack_tar_gz(f, &dest);
    let _ = std::fs::remove_file(&tmp);
    if let Err(e) = r {
        let _ = std::fs::remove_dir_all(&dest);
        return Err(e);
    }
    Ok(scan::source_root(&dest))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_github_links() {
        let r = |u: &str| github_repo(u).map(|(o, r)| format!("{o}/{r}"));
        assert_eq!(r("https://github.com/Orcax-1399/Mod").as_deref(), Some("Orcax-1399/Mod"));
        assert_eq!(r("https://www.github.com/a/b.git").as_deref(), Some("a/b"));
        assert_eq!(r("https://github.com/a/b/tree/main/src?x=1").as_deref(), Some("a/b"));
        assert_eq!(r("https://github.com/a"), None);
        assert_eq!(r("https://github.com/sponsors/a"), None);
        assert_eq!(r("https://gitlab.com/a/b"), None);
        assert_eq!(r("https://github.com/a/.."), None);
    }

    fn tar_gz(entries: &[(&str, &[u8])]) -> Vec<u8> {
        let mut b = tar::Builder::new(flate2::write::GzEncoder::new(Vec::new(), flate2::Compression::fast()));
        for (name, data) in entries {
            let mut h = tar::Header::new_gnu();
            h.set_size(data.len() as u64);
            h.set_mode(0o644);
            h.set_entry_type(tar::EntryType::Regular);
            // Write the raw name so tests can hold "../" (the Builder would refuse it).
            let n = name.as_bytes();
            h.as_old_mut().name[..n.len()].copy_from_slice(n);
            h.set_cksum();
            b.append(&h, *data).unwrap();
        }
        b.into_inner().unwrap().finish().unwrap()
    }

    #[test]
    fn unpacks_only_inside_the_folder() {
        let d = std::env::temp_dir().join(format!("studio-fetch-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        let gz = tar_gz(&[
            ("Mod-main/src/a.cpp", b"int a;"),
            ("../escape.txt", b"no"),
            ("Mod-main/README.md", b"hi"),
        ]);
        let n = unpack_tar_gz(&gz[..], &d.join("out")).unwrap();
        assert_eq!(n, 2);
        assert!(d.join("out/Mod-main/src/a.cpp").is_file());
        assert!(!d.join("escape.txt").exists());
        assert_eq!(scan::source_root(&d.join("out")), d.join("out/Mod-main"));
        assert!(unpack_tar_gz(&b"not gzip"[..], &d.join("bad")).is_err());
        std::fs::remove_dir_all(&d).ok();
    }
}
