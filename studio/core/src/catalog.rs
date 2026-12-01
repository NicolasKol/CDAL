//! The CDAL ID catalog: docs/reference/ids.json, embedded at build time or loaded from an SDK or repository.

use std::collections::{BTreeMap, HashMap};
use std::io::Read;
use std::path::Path;

use serde::{Deserialize, Serialize};

use crate::{Error, Result};

static EMBEDDED: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/ids.json.deflate"));

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct Signature {
    pub pattern: String,
    #[serde(default)]
    pub ops: Vec<String>,
}

/// One build's value of one ID. `value` is an RVA for address kinds and the value itself for `offset`.
#[derive(Debug, Clone, Serialize)]
pub struct Value {
    pub value: u64,
    pub status: String,
}

#[derive(Debug, Clone, Serialize)]
pub struct Id {
    pub id: u32,
    pub name: String,
    pub cpp: String,
    pub c: String,
    pub kind: String,
    pub area: String,
    pub retired: bool,
    pub description: String,
    pub signatures: Vec<Signature>,
    /// Build name to value; `None` when the build has no value for the ID.
    pub builds: BTreeMap<String, Option<Value>>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub prototype: Option<serde_json::Value>,
    /// Build name to why the ID has no value there, where it's known: `quarantined` (patch day left it for
    /// Wave 2 repairs), `held`, `changed-meaning` or `removed`.
    #[serde(default, skip_serializing_if = "BTreeMap::is_empty")]
    pub why_none: BTreeMap<String, String>,
}

impl Id {
    /// `X::Y`: the name as written after `cdal::ids::` (and in script.json and enrollments).
    pub fn short_cpp(&self) -> &str {
        self.cpp.strip_prefix("cdal::ids::").unwrap_or(&self.cpp)
    }
    pub fn value_on(&self, build: &str) -> Option<&Value> {
        self.builds.get(build).and_then(|v| v.as_ref())
    }
}

#[derive(Debug, Clone, Serialize)]
pub struct Build {
    pub build: String,
    pub pe_timestamp: u32,
    pub size_of_image: u32,
    pub values: usize,
}

#[derive(Deserialize)]
struct RawValue {
    value: Option<String>,
    status: Option<String>,
}

#[derive(Deserialize)]
struct RawId {
    id: u32,
    name: String,
    cpp: String,
    c: String,
    kind: String,
    #[serde(default)]
    area: String,
    #[serde(default)]
    retired: bool,
    #[serde(default)]
    description: String,
    #[serde(default)]
    signatures: Vec<Signature>,
    #[serde(default)]
    builds: BTreeMap<String, Option<RawValue>>,
    #[serde(default)]
    prototype: Option<serde_json::Value>,
    #[serde(default)]
    why_none: BTreeMap<String, serde_json::Value>,
}

#[derive(Deserialize)]
struct RawBuild {
    build: String,
    pe_timestamp: String,
    size_of_image: String,
    #[serde(default)]
    values: usize,
}

#[derive(Deserialize)]
struct RawCatalog {
    builds: Vec<RawBuild>,
    ids: Vec<RawId>,
}

pub fn parse_hex(s: &str) -> Option<u64> {
    let t = s.trim();
    let t = t.strip_prefix("0x").or_else(|| t.strip_prefix("0X")).unwrap_or(t);
    u64::from_str_radix(t, 16).ok()
}

/// Where the catalog came from, for the UI.
#[derive(Debug, Clone, Serialize)]
pub struct Source {
    pub kind: String,
    pub path: Option<String>,
}

#[derive(Debug, Clone)]
pub struct Catalog {
    pub source: Source,
    /// Sorted oldest first (by PE timestamp).
    pub builds: Vec<Build>,
    pub ids: Vec<Id>,
    by_id: HashMap<u32, usize>,
    by_name: HashMap<String, usize>,
    hay: Vec<String>,
}

#[derive(Debug, Clone, Default, Deserialize)]
pub struct Filter {
    #[serde(default)]
    pub kind: Option<String>,
    #[serde(default)]
    pub area: Option<String>,
    /// Only IDs with a value on this build.
    #[serde(default)]
    pub has_value_on: Option<String>,
    #[serde(default)]
    pub include_retired: bool,
}

#[derive(Debug, Clone, Serialize)]
pub struct Hit {
    pub index: usize,
    pub score: u32,
}

impl Catalog {
    pub fn embedded() -> Result<Self> {
        let mut raw = Vec::with_capacity(EMBEDDED.len() * 10);
        flate2::read::DeflateDecoder::new(EMBEDDED)
            .read_to_end(&mut raw)
            .map_err(|e| Error::new(format!("embedded catalog: {e}")))?;
        Self::from_json(
            &raw,
            Source {
                kind: "embedded".into(),
                path: None,
            },
        )
    }

    /// Loads `docs/reference/ids.json` from a CDAL repository or SDK folder, or the file itself.
    pub fn load(path: &Path) -> Result<Self> {
        let file = if path.is_dir() {
            catalog_path(path)
        } else {
            path.to_path_buf()
        };
        let raw = std::fs::read(&file).map_err(|e| Error::new(format!("{}: {e}", file.display())))?;
        Self::from_json(
            &raw,
            Source {
                kind: "file".into(),
                path: Some(file.display().to_string()),
            },
        )
    }

    pub fn from_json(raw: &[u8], source: Source) -> Result<Self> {
        let rc: RawCatalog = serde_json::from_slice(raw).map_err(|e| Error::new(format!("not a CDAL ids.json: {e}")))?;
        let mut builds: Vec<Build> = rc
            .builds
            .into_iter()
            .map(|b| Build {
                build: b.build,
                pe_timestamp: parse_hex(&b.pe_timestamp).unwrap_or(0) as u32,
                size_of_image: parse_hex(&b.size_of_image).unwrap_or(0) as u32,
                values: b.values,
            })
            .collect();
        builds.sort_by_key(|b| b.pe_timestamp);
        let ids: Vec<Id> = rc
            .ids
            .into_iter()
            .map(|r| Id {
                id: r.id,
                name: r.name,
                cpp: r.cpp,
                c: r.c,
                kind: r.kind,
                area: r.area,
                retired: r.retired,
                description: r.description,
                signatures: r.signatures,
                builds: r
                    .builds
                    .into_iter()
                    .map(|(b, v)| {
                        let v = v.and_then(|v| {
                            Some(Value {
                                value: parse_hex(v.value.as_deref()?)?,
                                status: v.status.unwrap_or_default(),
                            })
                        });
                        (b, v)
                    })
                    .collect(),
                prototype: r.prototype,
                why_none: r
                    .why_none
                    .into_iter()
                    .filter_map(|(b, w)| Some((b, w.as_str()?.to_string())))
                    .collect(),
            })
            .collect();
        if ids.is_empty() {
            return Err(Error::new("the catalog has no IDs"));
        }
        let mut by_id = HashMap::new();
        let mut by_name = HashMap::new();
        let mut hay = Vec::with_capacity(ids.len());
        for (i, s) in ids.iter().enumerate() {
            by_id.insert(s.id, i);
            by_name.insert(s.name.clone(), i);
            by_name.insert(s.cpp.clone(), i);
            by_name.insert(s.short_cpp().to_string(), i);
            by_name.insert(s.c.clone(), i);
            hay.push(format!("{} {} {} {} {}", s.name, s.c, s.area, s.kind, s.description).to_lowercase());
        }
        Ok(Catalog {
            source,
            builds,
            ids,
            by_id,
            by_name,
            hay,
        })
    }

    pub fn latest(&self) -> Option<&Build> {
        self.builds.last()
    }

    pub fn get(&self, id: u32) -> Option<&Id> {
        self.by_id.get(&id).map(|&i| &self.ids[i])
    }

    /// By `X::Y`, `cdal::ids::X::Y`, `CDAL_ID_X_Y` or the catalog name.
    pub fn by_name(&self, name: &str) -> Option<&Id> {
        self.by_name.get(name.trim()).map(|&i| &self.ids[i])
    }

    pub fn build_for(&self, pe_timestamp: u32, size_of_image: u32) -> Option<&Build> {
        self.builds
            .iter()
            .find(|b| b.pe_timestamp == pe_timestamp && b.size_of_image == size_of_image)
    }

    pub fn areas(&self) -> Vec<(String, usize)> {
        let mut m: BTreeMap<&str, usize> = BTreeMap::new();
        for s in self.ids.iter().filter(|s| !s.retired) {
            *m.entry(&s.area).or_default() += 1;
        }
        m.into_iter().map(|(k, v)| (k.to_string(), v)).collect()
    }

    /// Ranked search. Every word of the query must appear somewhere (name, C name, area, kind or description);
    /// a word that appears nowhere may still match the name as a subsequence (typos like "aplystat").
    pub fn search(&self, query: &str, filter: &Filter, limit: usize) -> Vec<Hit> {
        let q = query.trim().to_lowercase();
        let words: Vec<&str> = q.split_whitespace().collect();
        let mut hits = Vec::new();
        for (i, s) in self.ids.iter().enumerate() {
            if s.retired && !filter.include_retired {
                continue;
            }
            if filter.kind.as_deref().is_some_and(|k| !k.is_empty() && k != s.kind) {
                continue;
            }
            if filter.area.as_deref().is_some_and(|a| !a.is_empty() && a != s.area) {
                continue;
            }
            if let Some(b) = filter.has_value_on.as_deref().filter(|b| !b.is_empty()) {
                if s.value_on(b).is_none() {
                    continue;
                }
            }
            if words.is_empty() {
                hits.push(Hit { index: i, score: 0 });
                continue;
            }
            if let Some(sc) = score(s, &self.hay[i], &q, &words) {
                hits.push(Hit { index: i, score: sc });
            }
        }
        if !words.is_empty() {
            hits.sort_by(|a, b| b.score.cmp(&a.score).then(self.ids[a.index].id.cmp(&self.ids[b.index].id)));
        }
        hits.truncate(limit);
        hits
    }
}

fn subsequence(needle: &str, hay: &str) -> bool {
    let mut it = hay.chars();
    needle.chars().all(|c| it.any(|h| h == c))
}

fn score(s: &Id, hay: &str, q: &str, words: &[&str]) -> Option<u32> {
    let name = s.name.to_lowercase();
    if let Ok(n) = q.parse::<u32>() {
        return (n == s.id).then_some(10_000);
    }
    let mut total = 0u32;
    if name == q || s.short_cpp().eq_ignore_ascii_case(q) || s.c.eq_ignore_ascii_case(q) {
        total += 5000;
    }
    let compact: String = name.chars().filter(|c| c.is_alphanumeric()).collect();
    let qc: String = q.chars().filter(|c| c.is_alphanumeric()).collect();
    if words.len() > 1 && qc.len() >= 6 && compact.contains(&qc) {
        // "apply stat delta" is ApplyStatDelta, not StatEntry::ApplyDelta.
        total += 1000;
    }
    for w in words {
        let wc: String = w.chars().filter(|c| c.is_alphanumeric()).collect();
        if let Some(pos) = name.find(w) {
            // Earlier and on a word start is better: "stat" ranks StatEntry above ApplyStatDelta.
            let start = pos == 0 || !name.as_bytes()[pos - 1].is_ascii_alphanumeric();
            total += 300 + if start { 200 } else { 0 } + (100u32.saturating_sub(pos as u32));
        } else if !wc.is_empty() && compact.contains(&wc) {
            total += 250;
        } else if s.area.to_lowercase().contains(w) || s.kind == *w {
            total += 80;
        } else if hay.contains(w) {
            total += 20;
        } else if wc.len() >= 4 && subsequence(&wc, &compact) {
            total += 10;
        } else {
            return None;
        }
    }
    if s.retired {
        total /= 4;
    }
    Some(total.max(1))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn embedded_catalog_loads_and_searches() {
        let c = Catalog::embedded().unwrap();
        assert!(c.ids.len() > 100);
        assert!(c.latest().is_some());
        let w = c.by_name("WorldSystem::sInstance").unwrap();
        assert_eq!(w.id, 1);
        assert_eq!(c.by_name("CDAL_ID_WorldSystem_sInstance").unwrap().id, 1);
        assert_eq!(c.by_name("cdal::ids::WorldSystem::sInstance").unwrap().id, 1);
        let hits = c.search("worldsystem sinstance", &Filter::default(), 5);
        assert_eq!(c.ids[hits[0].index].id, 1);
        let hits = c.search("1", &Filter::default(), 5);
        assert_eq!(c.ids[hits[0].index].id, 1);
        let f = Filter {
            kind: Some("offset".into()),
            ..Default::default()
        };
        assert!(c.search("", &f, 1000).iter().all(|h| c.ids[h.index].kind == "offset"));
    }

    #[test]
    fn why_none_is_kept_and_odd_values_are_skipped() {
        let raw = br#"{"builds": [{"build": "1.0.0.2", "pe_timestamp": "0x2", "size_of_image": "0x10"}],
            "ids": [{"id": 7, "name": "A::b", "cpp": "cdal::ids::A::b", "c": "CDAL_ID_A_b", "kind": "function",
                     "builds": {"1.0.0.2": null}, "why_none": {"1.0.0.2": "quarantined", "1.0.0.1": 3}}]}"#;
        let c = Catalog::from_json(raw, Source { kind: "test".into(), path: None }).unwrap();
        let id = c.get(7).unwrap();
        assert_eq!(id.why_none.get("1.0.0.2").map(String::as_str), Some("quarantined"));
        assert_eq!(id.why_none.len(), 1);
        let none = br#"{"builds": [], "ids": [{"id": 1, "name": "A", "cpp": "A", "c": "A", "kind": "data"}]}"#;
        let c = Catalog::from_json(none, Source { kind: "test".into(), path: None }).unwrap();
        assert!(serde_json::to_value(c.get(1).unwrap()).unwrap().get("why_none").is_none());
    }
}

/// Where a CDAL repository or SDK folder keeps its ID catalog: `docs/reference/ids.json`, or `docs/ids.json` in
/// SDKs and clones from CDAL 0.7 and earlier.
pub fn catalog_path(root: &Path) -> std::path::PathBuf {
    let current = root.join("docs").join("reference").join("ids.json");
    let older = root.join("docs").join("ids.json");
    if !current.is_file() && older.is_file() {
        older
    } else {
        current
    }
}
