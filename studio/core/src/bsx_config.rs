//! Lossless read/write access to BSX and BSX plugin INI files (`bsx.ini`, `BSX.Lua.dll.ini`, `BSX.Overlay.dll.ini`).
//! Preserves comments, blank lines, unrelated keys, unrelated sections, UTF-8 BOM, and line endings.

use std::path::{Path, PathBuf};

use serde::Serialize;

use crate::{doctor, Error, Result};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ValueKind {
    Bool01,
    Int { min: i32, max: i32 },
}

pub struct Spec {
    pub key: &'static str,
    pub rel_path: &'static [&'static str],
    pub section: &'static str,
    pub ini_key: &'static str,
    pub default_value: &'static str,
    pub kind: ValueKind,
}

pub const SPECS: &[Spec] = &[
    Spec {
        key: "Lua.DevMode",
        rel_path: &["BSX", "plugins", "BSX.Lua.dll.ini"],
        section: "Lua",
        ini_key: "DevMode",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "Lua.HotReload",
        rel_path: &["BSX", "plugins", "BSX.Lua.dll.ini"],
        section: "Lua",
        ini_key: "HotReload",
        default_value: "1",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "Lua.SnapshotProvider",
        rel_path: &["BSX", "plugins", "BSX.Lua.dll.ini"],
        section: "Lua",
        ini_key: "SnapshotProvider",
        default_value: "1",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "Lua.ServerCommands",
        rel_path: &["BSX", "plugins", "BSX.Lua.dll.ini"],
        section: "Lua",
        ini_key: "ServerCommands",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "Overlay.Enabled",
        rel_path: &["BSX", "plugins", "BSX.Overlay.dll.ini"],
        section: "Overlay",
        ini_key: "Enabled",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "Overlay.StartOpen",
        rel_path: &["BSX", "plugins", "BSX.Overlay.dll.ini"],
        section: "Overlay",
        ini_key: "StartOpen",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "BSX.UncheckedBuild",
        rel_path: &["BSX", "bsx.ini"],
        section: "BSX",
        ini_key: "UncheckedBuild",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "BSX.Delay",
        rel_path: &["BSX", "bsx.ini"],
        section: "BSX",
        ini_key: "Delay",
        default_value: "20",
        kind: ValueKind::Int { min: 0, max: 3600 },
    },
    Spec {
        key: "BSX.Keys",
        rel_path: &["BSX", "bsx.ini"],
        section: "BSX",
        ini_key: "Keys",
        default_value: "1",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "BSX.Gamepad",
        rel_path: &["BSX", "bsx.ini"],
        section: "BSX",
        ini_key: "Gamepad",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
    Spec {
        key: "BSX.CoSave",
        rel_path: &["BSX", "bsx.ini"],
        section: "BSX",
        ini_key: "CoSave",
        default_value: "0",
        kind: ValueKind::Bool01,
    },
];

#[derive(Debug, Clone, Serialize)]
pub struct SettingEntry {
    pub key: String,
    pub file: String,
    pub section: String,
    pub ini_key: String,
    pub value: String,
    pub default_value: String,
    pub present: bool,
    pub kind: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct ConfigReport {
    pub bin64: String,
    pub settings: Vec<SettingEntry>,
}

fn find_spec(key: &str) -> Result<&'static Spec> {
    SPECS
        .iter()
        .find(|s| s.key.eq_ignore_ascii_case(key))
        .ok_or_else(|| Error::new(format!("unknown BSX config key {key:?}")))
}

pub fn normalize_value(spec: &Spec, raw: &str) -> Result<String> {
    let trimmed = raw.trim();
    match spec.kind {
        ValueKind::Bool01 => match trimmed {
            "0" | "false" | "False" | "FALSE" | "off" => Ok("0".into()),
            "1" | "true" | "True" | "TRUE" | "on" => Ok("1".into()),
            _ => Err(Error::new(format!(
                "{} expects 0 or 1 (got {trimmed:?})",
                spec.key
            ))),
        },
        ValueKind::Int { min, max } => {
            let n: i32 = trimmed
                .parse()
                .map_err(|_| Error::new(format!("{} expects integer {min}..{max} (got {trimmed:?})", spec.key)))?;
            if n < min || n > max {
                return Err(Error::new(format!(
                    "{} must be between {min} and {max} (got {n})",
                    spec.key
                )));
            }
            Ok(n.to_string())
        }
    }
}

fn file_path(bin64: &Path, spec: &Spec) -> PathBuf {
    let mut p = bin64.to_path_buf();
    for seg in spec.rel_path {
        p = p.join(seg);
    }
    p
}

fn strip_comment_and_trim(raw: &str) -> &str {
    let idx = raw.find([';', '#']).unwrap_or(raw.len());
    raw[..idx].trim()
}

pub fn read_ini_value(content: &str, section: &str, key: &str) -> Option<String> {
    let body = content.strip_prefix('\u{feff}').unwrap_or(content);
    let mut cur_sec = "";
    for raw_line in body.lines() {
        let trimmed = raw_line.trim();
        if trimmed.is_empty() || trimmed.starts_with(';') || trimmed.starts_with('#') {
            continue;
        }
        if let Some(rest) = trimmed.strip_prefix('[') {
            if let Some(close) = rest.find(']') {
                cur_sec = rest[..close].trim();
            }
            continue;
        }
        if !cur_sec.eq_ignore_ascii_case(section) {
            continue;
        }
        if let Some((k, v)) = trimmed.split_once('=') {
            if k.trim().eq_ignore_ascii_case(key) {
                return Some(strip_comment_and_trim(v).to_string());
            }
        }
    }
    None
}

pub fn upsert_ini(content: &str, section: &str, key: &str, value: &str) -> String {
    let (bom, body) = match content.strip_prefix('\u{feff}') {
        Some(rest) => ("\u{feff}", rest),
        None => ("", content),
    };
    let eol = if body.contains("\r\n") || !body.contains('\n') {
        "\r\n"
    } else {
        "\n"
    };
    let mut lines: Vec<String> = if body.is_empty() {
        Vec::new()
    } else {
        body.split('\n')
            .map(|l| l.strip_suffix('\r').unwrap_or(l).to_string())
            .collect()
    };
    let trailing_empty = !body.is_empty() && lines.last().is_some_and(|l| l.is_empty());
    if trailing_empty {
        lines.pop();
    }

    let mut cur_sec = String::new();
    let mut replaced = false;
    let mut target_section_last_key_line: Option<usize> = None;
    let mut target_section_header_line: Option<usize> = None;

    for (i, line) in lines.iter_mut().enumerate() {
        let t = line.trim();
        if t.is_empty() || t.starts_with(';') || t.starts_with('#') {
            continue;
        }
        if let Some(rest) = t.strip_prefix('[') {
            if let Some(close) = rest.find(']') {
                cur_sec = rest[..close].trim().to_string();
                if cur_sec.eq_ignore_ascii_case(section) && target_section_header_line.is_none() {
                    target_section_header_line = Some(i);
                }
            }
            continue;
        }
        if !cur_sec.eq_ignore_ascii_case(section) {
            continue;
        }
        target_section_last_key_line = Some(i);
        if let Some((k, v)) = line.split_once('=') {
            if k.trim().eq_ignore_ascii_case(key) {
                let comment = v.find([';', '#']).map(|idx| &v[idx..]).unwrap_or("");
                let lhs = k.trim_end();
                *line = if comment.is_empty() {
                    format!("{lhs}={value}")
                } else {
                    format!("{lhs}={value} {comment}")
                };
                replaced = true;
                break;
            }
        }
    }

    if !replaced {
        let new_line = format!("{key}={value}");
        if let Some(idx) = target_section_last_key_line.or(target_section_header_line) {
            lines.insert(idx + 1, new_line);
        } else {
            if !lines.is_empty() && !lines.last().is_some_and(|l| l.is_empty()) {
                lines.push(String::new());
            }
            lines.push(format!("[{section}]"));
            lines.push(new_line);
        }
    }

    let mut out = String::from(bom);
    if !lines.is_empty() {
        out.push_str(&lines.join(eol));
        out.push_str(eol);
    }
    out
}

pub fn remove_ini_key(content: &str, section: &str, key: &str) -> String {
    let (bom, body) = match content.strip_prefix('\u{feff}') {
        Some(rest) => ("\u{feff}", rest),
        None => ("", content),
    };
    let eol = if body.contains("\r\n") || !body.contains('\n') {
        "\r\n"
    } else {
        "\n"
    };
    let mut lines: Vec<String> = if body.is_empty() {
        Vec::new()
    } else {
        body.split('\n')
            .map(|l| l.strip_suffix('\r').unwrap_or(l).to_string())
            .collect()
    };
    let trailing_empty = !body.is_empty() && lines.last().is_some_and(|l| l.is_empty());
    if trailing_empty {
        lines.pop();
    }

    let mut cur_sec = String::new();
    lines.retain(|line| {
        let t = line.trim();
        if t.is_empty() || t.starts_with(';') || t.starts_with('#') {
            return true;
        }
        if let Some(rest) = t.strip_prefix('[') {
            if let Some(close) = rest.find(']') {
                cur_sec = rest[..close].trim().to_string();
            }
            return true;
        }
        if cur_sec.eq_ignore_ascii_case(section) {
            if let Some((k, _)) = line.split_once('=') {
                if k.trim().eq_ignore_ascii_case(key) {
                    return false;
                }
            }
        }
        true
    });

    let mut out = String::from(bom);
    if !lines.is_empty() {
        out.push_str(&lines.join(eol));
        out.push_str(eol);
    }
    out
}

pub fn read(bin64: &Path) -> ConfigReport {
    let bin64 = doctor::normalize_game_path(bin64);
    let mut cache: std::collections::HashMap<PathBuf, Option<String>> = std::collections::HashMap::new();
    let settings = SPECS
        .iter()
        .map(|s| {
            let path = file_path(&bin64, s);
            let raw = cache
                .entry(path.clone())
                .or_insert_with(|| {
                    if path.exists() {
                        crate::scripter::read_text_utf8_or_utf16(&path).ok()
                    } else {
                        None
                    }
                });
            let found = raw.as_deref().and_then(|txt| read_ini_value(txt, s.section, s.ini_key));
            let present = found.is_some();
            let value = found.unwrap_or_else(|| s.default_value.to_string());
            SettingEntry {
                key: s.key.to_string(),
                file: s.rel_path.join("/"),
                section: s.section.to_string(),
                ini_key: s.ini_key.to_string(),
                value,
                default_value: s.default_value.to_string(),
                present,
                kind: match s.kind {
                    ValueKind::Bool01 => "bool".into(),
                    ValueKind::Int { .. } => "int".into(),
                },
            }
        })
        .collect();
    ConfigReport {
        bin64: bin64.display().to_string(),
        settings,
    }
}

pub fn set(bin64: &Path, updates: &[(String, String)]) -> Result<ConfigReport> {
    let bin64 = doctor::normalize_game_path(bin64);
    for (key, raw_val) in updates {
        let spec = find_spec(key)?;
        let normalized = normalize_value(spec, raw_val)?;
        let path = file_path(&bin64, spec);
        let existing = if path.exists() {
            crate::scripter::read_text_utf8_or_utf16(&path)?
        } else {
            String::new()
        };
        let updated = upsert_ini(&existing, spec.section, spec.ini_key, &normalized);
        if let Some(parent) = path.parent() {
            std::fs::create_dir_all(parent)?;
        }
        let tmp = path.with_extension("ini.tmp");
        std::fs::write(&tmp, &updated)?;
        std::fs::rename(&tmp, &path)?;
    }
    Ok(read(&bin64))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lossless_ini_round_trip_and_validation() {
        let base = std::env::temp_dir().join(format!("studio-bsx-ini-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let bin64 = base.join("bin64");
        let lua_ini = bin64.join("BSX").join("plugins").join("BSX.Lua.dll.ini");
        std::fs::create_dir_all(lua_ini.parent().unwrap()).unwrap();
        std::fs::write(
            &lua_ini,
            "; header comment\n[Lua]\nDevMode=0 ; keep note\nTimeBudgetMs=50\n\n[Changes]\nmy_mod=1\n",
        )
        .unwrap();

        let rep = set(
            &bin64,
            &[
                ("Lua.DevMode".into(), "1".into()),
                ("Lua.ServerCommands".into(), "true".into()),
                ("Overlay.Enabled".into(), "1".into()),
                ("BSX.Delay".into(), "5".into()),
                ("BSX.CoSave".into(), "1".into()),
                ("BSX.Keys".into(), "0".into()),
            ],
        )
        .unwrap();

        let after_lua = std::fs::read_to_string(&lua_ini).unwrap();
        assert!(after_lua.contains("; header comment"));
        assert!(after_lua.contains("DevMode=1 ; keep note"));
        assert!(after_lua.contains("TimeBudgetMs=50"));
        assert!(after_lua.contains("[Changes]\nmy_mod=1"));
        assert!(after_lua.contains("ServerCommands=1"));

        let dev = rep.settings.iter().find(|s| s.key == "Lua.DevMode").unwrap();
        assert!(dev.present && dev.value == "1");
        let delay = rep.settings.iter().find(|s| s.key == "BSX.Delay").unwrap();
        assert!(delay.present && delay.value == "5");
        let cosave = rep.settings.iter().find(|s| s.key == "BSX.CoSave").unwrap();
        assert!(cosave.present && cosave.value == "1");
        let keys = rep.settings.iter().find(|s| s.key == "BSX.Keys").unwrap();
        assert!(keys.present && keys.value == "0");
        let hot = rep.settings.iter().find(|s| s.key == "Lua.HotReload").unwrap();
        assert!(!hot.present && hot.value == "1");

        assert!(set(&bin64, &[("BSX.Delay".into(), "3600".into()), ("BSX.Gamepad".into(), "1".into())]).is_ok());
        assert!(set(&bin64, &[("BSX.Delay".into(), "3601".into())]).is_err());
        assert!(set(&bin64, &[("Lua.DevMode".into(), "maybe".into())]).is_err());
        assert!(set(&bin64, &[("Unknown.Key".into(), "1".into())]).is_err());
        let _ = std::fs::remove_dir_all(&base);
    }

    #[test]
    fn reads_and_updates_utf16le_ini() {
        let base = std::env::temp_dir().join(format!("studio-bsx-utf16-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let bin64 = base.join("bin64");
        let ini = bin64.join("BSX").join("bsx.ini");
        std::fs::create_dir_all(ini.parent().unwrap()).unwrap();
        let mut raw = vec![0xFFu8, 0xFEu8];
        for cu in "[BSX]\r\nDelay=45\r\nGamepad=1\r\n".encode_utf16() {
            raw.extend_from_slice(&cu.to_le_bytes());
        }
        std::fs::write(&ini, raw).unwrap();

        let rep = read(&bin64);
        assert_eq!(rep.settings.iter().find(|s| s.key == "BSX.Delay").unwrap().value, "45");
        assert_eq!(rep.settings.iter().find(|s| s.key == "BSX.Gamepad").unwrap().value, "1");

        let updated = set(&bin64, &[("BSX.Delay".into(), "90".into())]).unwrap();
        assert_eq!(updated.settings.iter().find(|s| s.key == "BSX.Delay").unwrap().value, "90");
        assert_eq!(updated.settings.iter().find(|s| s.key == "BSX.Gamepad").unwrap().value, "1");
        let _ = std::fs::remove_dir_all(&base);
    }
}
