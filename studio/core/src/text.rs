//! Small text helpers that behave like the Python tools, so both report the same lines.

use std::path::{Path, PathBuf};

/// Python's `str.splitlines()`: splits on \n, \r, \r\n, \v, \f, \x1c-\x1e, \x85,   and  .
pub fn splitlines(s: &str) -> Vec<&str> {
    let mut out = Vec::new();
    let mut start = 0;
    let mut it = s.char_indices().peekable();
    while let Some((i, c)) = it.next() {
        let brk = matches!(
            c,
            '\n' | '\r' | '\x0b' | '\x0c' | '\x1c' | '\x1d' | '\x1e' | '\u{85}' | '\u{2028}' | '\u{2029}'
        );
        if brk {
            out.push(&s[start..i]);
            let mut end = i + c.len_utf8();
            if c == '\r' {
                if let Some(&(j, '\n')) = it.peek() {
                    it.next();
                    end = j + 1;
                }
            }
            start = end;
        }
    }
    if start < s.len() {
        out.push(&s[start..]);
    }
    out
}

/// The first `n` characters (not bytes).
pub fn take_chars(s: &str, n: usize) -> String {
    s.chars().take(n).collect()
}

/// Reads a text file the way the Python tools do (`errors="replace"`), dropping a UTF-8 BOM.
pub fn read_lossy(p: &Path) -> std::io::Result<String> {
    let b = std::fs::read(p)?;
    let s = String::from_utf8_lossy(&b).into_owned();
    Ok(s.strip_prefix('\u{feff}').map(str::to_string).unwrap_or(s))
}

/// More entries than any mod's source has: past this, the author picked a drive or their whole user folder.
pub const MAX_ENTRIES: usize = 60_000;

/// Like [`walk`], but stops with a plain-words error once the folder holds more than [`MAX_ENTRIES`] entries.
pub fn walk_checked(root: &Path, skip_dir: &dyn Fn(&str) -> bool) -> crate::Result<Vec<PathBuf>> {
    let (v, complete) = walk_limit(root, skip_dir, MAX_ENTRIES);
    if !complete {
        return Err(crate::Error::new(format!(
            "{} holds more than {MAX_ENTRIES} files and folders: that looks like a drive or a whole user folder, not a mod. Choose the folder with the mod's own source.",
            root.display()
        )));
    }
    Ok(v)
}

/// Every file under `root` (or `root` itself), in a stable order, skipping directories `skip_dir` rejects,
/// giving up after `max` entries; the flag says whether it saw everything.
pub fn walk_limit(root: &Path, skip_dir: &dyn Fn(&str) -> bool, max: usize) -> (Vec<PathBuf>, bool) {
    let mut seen = 0usize;
    let mut out = Vec::new();
    if root.is_file() {
        out.push(root.to_path_buf());
        return (out, true);
    }
    let mut stack = vec![root.to_path_buf()];
    while let Some(dir) = stack.pop() {
        let Ok(rd) = std::fs::read_dir(&dir) else { continue };
        let mut entries: Vec<_> = rd.filter_map(|e| e.ok()).collect();
        entries.sort_by_key(|e| e.file_name());
        let mut subdirs = Vec::new();
        seen += entries.len();
        if seen > max {
            return (out, false);
        }
        for e in entries {
            // Not followed: a symlinked folder could loop.
            let Ok(ft) = e.file_type() else { continue };
            let name = e.file_name().to_string_lossy().into_owned();
            if ft.is_dir() {
                if !skip_dir(&name) {
                    subdirs.push(e.path());
                }
            } else if ft.is_file() {
                out.push(e.path());
            }
        }
        // Depth first, in name order.
        stack.extend(subdirs.into_iter().rev());
    }
    (out, true)
}

/// `path` relative to `root`, with forward slashes; the file name when `root` is the file.
pub fn rel(root: &Path, path: &Path) -> String {
    if root.is_file() {
        return path.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    }
    path.strip_prefix(root).unwrap_or(path).to_string_lossy().replace('\\', "/")
}

pub fn ext_lower(p: &Path) -> String {
    p.extension()
        .map(|e| format!(".{}", e.to_string_lossy().to_lowercase()))
        .unwrap_or_default()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn splitlines_matches_python() {
        assert_eq!(splitlines("a\nb\r\nc\rd"), vec!["a", "b", "c", "d"]);
        assert_eq!(splitlines("a\n"), vec!["a"]);
        assert_eq!(splitlines(""), Vec::<&str>::new());
        assert_eq!(splitlines("a\n\nb"), vec!["a", "", "b"]);
        assert_eq!(splitlines("x\u{2028}y"), vec!["x", "y"]);
    }

    #[test]
    fn walk_stops_on_huge_folders() {
        let dir = std::env::temp_dir().join(format!("studio-walk-{}", std::process::id()));
        std::fs::create_dir_all(dir.join("skip")).unwrap();
        for i in 0..10 {
            std::fs::write(dir.join(format!("f{i}.txt")), "x").unwrap();
        }
        std::fs::write(dir.join("skip/x.txt"), "x").unwrap();
        let (v, all) = walk_limit(&dir, &|d| d == "skip", 100);
        assert!(all);
        assert_eq!(v.len(), 10);
        let (_, all) = walk_limit(&dir, &|_| false, 5);
        assert!(!all);
        std::fs::remove_dir_all(dir).ok();
    }
}
