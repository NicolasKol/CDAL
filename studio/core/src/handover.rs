//! `cdal-port-handover.md`: what the AI agent says at the end of a port (the prompt asks for it, AGENTS.md "How
//! to work"). Check reads it, so what the agent says is off or couldn't be done shows in the "What's left" list.

use std::path::Path;

use serde::Serialize;

use crate::plan::HANDOVER_FILE;

#[derive(Debug, Clone, Default, Serialize, PartialEq)]
pub struct Handover {
    /// The first line under "## Verdict", as written.
    pub verdict: String,
    /// The verdict says fully ported (and not partly).
    pub says_fully: bool,
    /// The lines under "## Off until you do something".
    pub off: Vec<String>,
    /// The lines under "## I could not do".
    pub could_not: Vec<String>,
}

/// What a line under a heading says, without its bullet or number; empty lines and "none" don't count.
fn entry(line: &str) -> Option<String> {
    let t = line.trim();
    let t = t.strip_prefix("- [ ]").or_else(|| t.strip_prefix("- [x]")).unwrap_or(t);
    let t = t.trim_start_matches(['-', '*', '+']).trim_start();
    let t = match t.find(". ") {
        Some(i) if i > 0 && t[..i].chars().all(|c| c.is_ascii_digit()) => &t[i + 2..],
        _ => t,
    };
    let t = t.trim();
    let low = t.to_lowercase();
    if t.is_empty() || matches!(low.trim_end_matches('.'), "none" | "nothing" | "n/a" | "-") {
        None
    } else {
        Some(t.to_string())
    }
}

/// Reads the handover text.
pub fn parse(text: &str) -> Handover {
    let mut h = Handover::default();
    let mut section = String::new();
    for line in text.lines() {
        if let Some(head) = line.trim().strip_prefix("## ") {
            section = head.trim().to_lowercase();
            continue;
        }
        let Some(e) = entry(line) else { continue };
        if section.starts_with("verdict") {
            if h.verdict.is_empty() {
                let low = e.to_lowercase();
                h.says_fully = low.contains("fully ported") && !low.contains("partly");
                h.verdict = e;
            }
        } else if section.starts_with("off until") {
            h.off.push(e);
        } else if section.starts_with("i could not") || section.starts_with("could not") {
            h.could_not.push(e);
        }
    }
    h
}

/// The handover in `root`, if the agent wrote one.
pub fn read(root: &Path) -> Option<Handover> {
    crate::text::read_lossy(&root.join(HANDOVER_FILE)).ok().map(|t| parse(&t))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_sections() {
        let h = parse(
            "# Handover\n\n## Verdict\n\nPartly ported\n\n## Works now\n\n- Compass\n\n## Off until you do something\n\n1. Markers: CDAL has no ID for the marker list. Request Map::Markers.\n- Core: not ported, no source.\n\n## I could not do\n\nNone.\n\n## Done means\n\n- [x] DllMain\n",
        );
        assert_eq!(h.verdict, "Partly ported");
        assert!(!h.says_fully);
        assert_eq!(h.off.len(), 2);
        assert!(h.off[0].starts_with("Markers:"));
        assert!(h.could_not.is_empty());
        assert!(parse("## Verdict\nFully ported.\n").says_fully);
    }
}
