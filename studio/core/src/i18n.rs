//! Studio's translations (docs/maintainers/TRANSLATING.md): studio/locales/<lang>.json, embedded by build.rs.
//!
//! Studio's catalogs use the English text as the key, so `tr("No cdal::init() call found.", &[])` is English
//! until the app sets another language. The command line never does: its output stays English. `{name}` in a
//! text is filled from `args`; python/tests/test_translations.py checks that every `tr("...")` here and in the app (studio/app/src-tauri/src) is in en.json.

use std::collections::HashMap;
use std::sync::{OnceLock, RwLock};

// CATALOGS: &[(&str, &str)], every studio/locales/<lang>.json as (lang, text).
include!(concat!(env!("OUT_DIR"), "/locales.rs"));

/// For development: every text a third longer, to catch clipped buttons.
pub const PSEUDO: &str = "pseudo";

static LANG: RwLock<String> = RwLock::new(String::new());

fn catalogs() -> &'static HashMap<String, HashMap<String, String>> {
    static PARSED: OnceLock<HashMap<String, HashMap<String, String>>> = OnceLock::new();
    PARSED.get_or_init(|| {
        CATALOGS
            .iter()
            .map(|(lang, raw)| {
                let doc: serde_json::Map<String, serde_json::Value> = serde_json::from_str(raw).unwrap_or_default();
                let texts: HashMap<String, String> = doc
                    .into_iter()
                    .filter(|(k, _)| !k.starts_with('@'))
                    .filter_map(|(k, v)| v.as_str().map(|s| (k, s.to_string())))
                    .collect();
                (lang.to_string(), texts)
            })
            .collect()
    })
}

/// The languages Studio has catalogs for, English first.
pub fn languages() -> Vec<String> {
    let mut out: Vec<String> = catalogs().keys().filter(|l| l.as_str() != "en").cloned().collect();
    out.sort();
    out.insert(0, "en".to_string());
    out
}

/// The language `tr` uses from now on: a code from `languages()`, or `pseudo`. Anything else means English.
pub fn set_language(lang: &str) {
    let mut l = LANG.write().unwrap_or_else(|e| e.into_inner());
    *l = lang.to_string();
}

pub fn language() -> String {
    let l = LANG.read().unwrap_or_else(|e| e.into_inner()).clone();
    if l.is_empty() {
        "en".to_string()
    } else {
        l
    }
}

fn fill(template: &str, args: &[(&str, String)]) -> String {
    let mut out = template.to_string();
    for (k, v) in args {
        out = out.replace(&format!("{{{k}}}"), v);
    }
    out
}

/// `text` in the current language (English when there's no translation), with `{name}` filled from `args`.
pub fn tr(text: &str, args: &[(&str, String)]) -> String {
    let lang = language();
    if lang == PSEUDO {
        let s = fill(text, args);
        let pad = "~".repeat((text.chars().count() / 3).max(1));
        return format!("[{s} {pad}]");
    }
    let template = catalogs()
        .get(&lang)
        .and_then(|m| m.get(text))
        .map(String::as_str)
        .unwrap_or(text);
    fill(template, args)
}

/// The line Studio's AI prompt ends with when the author uses another language than English.
pub fn reply_line() -> String {
    let name = match language().as_str() {
        "fr" => "French",
        "de" => "German",
        "es" => "Spanish",
        "zh-CN" => "Simplified Chinese",
        "ja" => "Japanese",
        "ko" => "Korean",
        _ => return String::new(),
    };
    format!("Reply to the author in {name}.\n")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn english_is_the_key_and_placeholders_fill() {
        assert!(languages().first().is_some_and(|l| l == "en"));
        assert_eq!(fill("{n} feature(s) in {file}", &[("n", 2.to_string()), ("file", "a.cpp".to_string())]), "2 feature(s) in a.cpp");
        // The default is English, so the command line's output never changes.
        assert_eq!(tr("Found both.", &[]), "Found both.");
        assert_eq!(tr("No such text {x}", &[("x", "1".to_string())]), "No such text 1");
    }

    #[test]
    fn every_catalog_is_embedded_and_parses() {
        assert!(catalogs().get("en").is_some_and(|m| m.len() > 100));
        let fr = catalogs().get("fr").expect("studio/locales/fr.json is embedded");
        assert!(fr.get("Found both.").is_some_and(|t| t != "Found both."));
    }
}
