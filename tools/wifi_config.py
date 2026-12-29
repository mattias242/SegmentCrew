"""Generate a private firmware header without exposing credentials in compiler flags."""
import json
import os
from pathlib import Path
from tempfile import NamedTemporaryFile


def load_networks(path):
    if not path.exists():
        return []
    try:
        items = json.loads(path.read_text(encoding="utf-8-sig"))
    except json.JSONDecodeError as exc:
        raise ValueError(f"Invalid JSON at line {exc.lineno}, column {exc.colno}") from None
    except UnicodeError:
        raise ValueError("Expected a UTF-8 file") from None
    if not isinstance(items, list):
        raise ValueError("Expected a JSON array of network objects")
    seen = set()
    for number, item in enumerate(items, 1):
        if not isinstance(item, dict) or set(item) != {"ssid", "password"}:
            raise ValueError(f"Entry {number} needs exactly ssid and password")
        for field, value in item.items():
            if not isinstance(value, str) or "\0" in value:
                raise ValueError(f"Entry {number} needs a valid {field} string")
        try:
            name = item["ssid"].encode()
            key = item["password"].encode()
        except UnicodeError:
            raise ValueError(f"Invalid Unicode in entry {number}") from None
        if not 1 <= len(name) <= 32:
            raise ValueError(f"Entry {number} needs a 1–32 byte SSID")
        if name in seen:
            raise ValueError(f"Duplicate SSID in entry {number}")
        seen.add(name)
        if key and not (8 <= len(key) <= 63 or
                        len(key) == 64 and all(c in b'0123456789abcdefABCDEF' for c in key)):
            raise ValueError(f"Entry {number} needs an 8–63 byte password, 64 hex digits or an empty string")
    return items


def load_clock(path):
    if not path.exists():
        return {}
    try:
        data = json.loads(path.read_text(encoding="utf-8-sig"))
    except json.JSONDecodeError as exc:
        raise ValueError(f"Invalid JSON at line {exc.lineno}, column {exc.colno}") from None
    except UnicodeError:
        raise ValueError("Expected a UTF-8 file") from None
    if not isinstance(data, dict) or not set(data) <= {"timezone", "ntp", "dateformat", "workerstyle"}:
        raise ValueError('Expected a JSON object with optional "timezone", "ntp", "dateformat" and "workerstyle"')
    if "dateformat" in data and data["dateformat"] not in ("dmy", "mdy", "iso"):
        raise ValueError('Expected dateformat to be "dmy", "mdy" or "iso"')
    if "workerstyle" in data and data["workerstyle"] not in ("crew", "lemmings"):
        raise ValueError('Expected workerstyle to be "crew" or "lemmings"')
    for field, value in data.items():
        if field in ("dateformat", "workerstyle"):
            continue
        if not isinstance(value, str) or "\0" in value:
            raise ValueError(f"Expected a valid {field} string")
        raw = value.encode()
        if not 1 <= len(raw) <= 253 or not all(32 <= b < 127 for b in raw):
            raise ValueError(f"Expected a 1–253 byte printable ASCII {field}")
        if field == "timezone" and len(raw) > 80:
            raise ValueError("Expected a 1–80 byte POSIX timezone")
        if field == "ntp" and not all(c in b"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-" for c in raw):
            raise ValueError("Expected an NTP hostname or IP address")
    return data


def literal(text):
    # Fixed-width escapes preserve quotes, backslashes and UTF-8 bytes.
    return '"' + ''.join('\\%03o' % byte for byte in text.encode()) + '"'


def write_if_changed(target, content):
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists() or target.read_bytes() != content:
        with NamedTemporaryFile(dir=target.parent, delete=False) as temp:
            temp.write(content)
        os.replace(temp.name, target)


def generate(source, target):
    entries = load_networks(source)
    rows = ["#pragma once", "namespace known {",
            "struct Network { const char *ssid; const char *password; };",
            "constexpr Network entries[] = {"]
    for item in entries:
        rows.append("    {%s, %s}," % (literal(item["ssid"]), literal(item["password"])))
    rows += ["    {nullptr, nullptr}", "};",
             "constexpr unsigned count = sizeof(entries)/sizeof(entries[0])-1;", "}"]
    write_if_changed(target, ("\n".join(rows) + "\n").encode())


def generate_clock(source, target):
    data = load_clock(source)
    rows = ["#pragma once", "namespace clockcfg {"]
    for field in ("timezone", "ntp"):
        value = literal(data[field]) if field in data else "nullptr"
        rows.append(f"constexpr const char *{field} = {value};")
    # 0 = dd/mm/yyyy, 1 = mm/dd/yyyy, 2 = yyyy-mm-dd (ISO).
    fmt = {"dmy": 0, "mdy": 1, "iso": 2}[data.get("dateformat", "dmy")]
    rows.append(f"constexpr unsigned dateformat = {fmt};")
    # 0 = helmet-and-vest crew, 1 = Lemmings-style green hair and blue tunic.
    style = {"crew": 0, "lemmings": 1}[data.get("workerstyle", "crew")]
    rows.append(f"constexpr unsigned workerstyle = {style};")
    rows.append("}")
    write_if_changed(target, ("\n".join(rows) + "\n").encode())


if "Import" in globals():
    Import("env")
    root = Path(env.subst("$PROJECT_DIR"))
    out = root / ".pio" / "generated" / env.subst("$PIOENV")
    try:
        generate(root / "wifi.local.json", out / "KnownWifi.hpp")
    except ValueError as exc:
        print(f"wifi.local.json: {exc}")
        env.Exit(1)
    try:
        generate_clock(root / "clock.local.json", out / "ClockConfig.hpp")
    except ValueError as exc:
        print(f"clock.local.json: {exc}")
        env.Exit(1)
    env.Append(CPPPATH=[str(out)])
