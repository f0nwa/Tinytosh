import gzip
import hashlib
import os
import re
from pathlib import Path

RAW_LITERAL_RE = re.compile(r'R"rawliteral\((.*?)\)rawliteral"', re.DOTALL)


def extract_raw_literal(header_path: Path) -> bytes:
    text = header_path.read_text(encoding="utf-8")
    match = RAW_LITERAL_RE.search(text)
    if not match:
        raise RuntimeError(f"Could not find R\"rawliteral(...)\" in {header_path}")
    return match.group(1).encode("utf-8")


def format_c_array(name: str, data: bytes) -> str:
    lines = [
        f"static const size_t {name}_LEN = {len(data)};",
        f"static const uint8_t {name}[{len(data)}] PROGMEM = {{",
    ]
    for offset in range(0, len(data), 16):
        chunk = data[offset : offset + 16]
        hex_bytes = ", ".join(f"0x{b:02x}" for b in chunk)
        lines.append(f"  {hex_bytes},")
    lines.append("};")
    return "\n".join(lines)


def generate_web_assets_header(project_dir: Path, out_header: Path) -> dict:
    style_path = project_dir / "WebStyle.h"
    i18n_path = project_dir / "WebI18n.h"
    app_path = project_dir / "WebAppJs.h"

    style_raw = extract_raw_literal(style_path)
    i18n_raw = extract_raw_literal(i18n_path)
    app_raw = extract_raw_literal(app_path)

    style_gz = gzip.compress(style_raw, compresslevel=9, mtime=0)
    i18n_gz = gzip.compress(i18n_raw, compresslevel=9, mtime=0)
    app_gz = gzip.compress(app_raw, compresslevel=9, mtime=0)
    style_ver = hashlib.sha256(style_raw).hexdigest()[:8]
    i18n_ver = hashlib.sha256(i18n_raw).hexdigest()[:8]
    app_ver = hashlib.sha256(app_raw).hexdigest()[:8]

    content = "\n".join(
        [
            "// Auto-generated at build time by scripts/compress_web_assets.py",
            "#ifndef WEB_ASSETS_GZ_H",
            "#define WEB_ASSETS_GZ_H",
            "",
            "#include <stddef.h>",
            "#include <stdint.h>",
            "#include <pgmspace.h>",
            "",
            f'#define WEB_STYLE_CSS_VER "{style_ver}"',
            f'#define WEB_I18N_JS_VER "{i18n_ver}"',
            f'#define WEB_APP_JS_VER "{app_ver}"',
            "",
            format_c_array("WEB_STYLE_CSS_GZ", style_gz),
            "",
            format_c_array("WEB_I18N_JS_GZ", i18n_gz),
            "",
            format_c_array("WEB_APP_JS_GZ", app_gz),
            "",
            "#endif",
            "",
        ]
    )

    out_header.parent.mkdir(parents=True, exist_ok=True)
    if not out_header.exists() or out_header.read_text(encoding="utf-8") != content:
        out_header.write_text(content, encoding="utf-8")

    return {
        "style_raw": len(style_raw),
        "style_gz": len(style_gz),
        "i18n_raw": len(i18n_raw),
        "i18n_gz": len(i18n_gz),
        "app_raw": len(app_raw),
        "app_gz": len(app_gz),
    }


def _run_platformio_hook():
    Import("env")  # type: ignore[name-defined]
    project_dir = Path(env.subst("$PROJECT_DIR"))
    gen_dir = Path(env.subst("$BUILD_DIR")) / "generated"
    out_header = gen_dir / "WebAssetsGz.h"

    stats = generate_web_assets_header(project_dir, out_header)
    env.Append(CPPPATH=[str(gen_dir)])

    saved = (stats["style_raw"] + stats["i18n_raw"] + stats["app_raw"]) - (
        stats["style_gz"] + stats["i18n_gz"] + stats["app_gz"]
    )
    print(
        f"[compress_web_assets] style.css: {stats['style_raw']} -> {stats['style_gz']} B; "
        f"i18n.js: {stats['i18n_raw']} -> {stats['i18n_gz']} B; "
        f"app.js: {stats['app_raw']} -> {stats['app_gz']} B (saved {saved} B)"
    )


if "Import" in globals():
    _run_platformio_hook()
elif __name__ == "__main__":
    import sys

    proj = Path(__file__).resolve().parent.parent
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else proj / ".pio" / "generated" / "WebAssetsGz.h"
    result = generate_web_assets_header(proj, out)
    print(result)
