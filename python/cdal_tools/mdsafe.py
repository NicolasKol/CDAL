"""Text from Nexus Mods (mod names, authors, versions, file names) goes into Markdown pages that are committed
to the repository. Anyone can upload a mod, so that text must stay plain text: no links, images, HTML or table
cells of its own."""
from __future__ import annotations

import re
import urllib.parse

_SPECIAL = re.compile(r"([\\`*_\[\]<>#!|~])")
_NEXUS_HOSTS = ("nexusmods.com",)


def text(s) -> str:
    """Plain text for a Markdown table cell or paragraph: one line, Markdown characters escaped, and bare
    URLs broken so GitHub doesn't turn them into links."""
    t = " ".join(str(s).split())
    return _SPECIAL.sub(r"\\\1", t).replace("://", ":\\/\\/")


def code(s) -> str:
    """Text inside a `code span` in a table: one line, no backticks, pipes escaped (GitHub tables need that
    even inside code)."""
    return " ".join(str(s).split()).replace("`", "'").replace("|", "\\|")


def nexus_url(url) -> str:
    """The URL when it is an https link to Nexus Mods, else an empty string."""
    u = str(url or "")
    parts = urllib.parse.urlsplit(u)
    host = (parts.hostname or "").lower()
    if parts.scheme != "https" or not any(host == d or host.endswith("." + d) for d in _NEXUS_HOSTS):
        return ""
    if any(c in u for c in " ()<>\n\r\t"):
        return ""
    return u
