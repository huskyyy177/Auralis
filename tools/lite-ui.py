"""Generate the Lite resource tree without editing the full edition's QML."""
from pathlib import Path
import re
import sys

FULL = re.compile(r"/\*@full\*/(.*?)/\*@end\*/", re.DOTALL)
FORBIDDEN = re.compile(r"\b(?:Ai|Mcp|AI|MCP|AiStudio|AiQueue|openAi|localAi|mcpSettings|aiBackend|"
                       r"aiExport|Whisper|MERT|DirectML|ONNX|CUDA|Ctrl\+K)\b|peaq", re.IGNORECASE)
OMIT = {"本地 AI", "AI 控制与 MCP 接口", "Local AI", "AI control and MCP"}
MASKING = {
    "感知质量": "以 A 为参考，B 为被测。在「听觉掩蔽 · NMR」中设置满幅正弦对应的声压级，然后点击「计算对比」。"
             "程序按 Bark 临界频带估计噪声掩蔽比、超过掩蔽阈值的比例和加权对数谱距离。"
             "正 NMR 表示该频带的误差能量高于估计掩蔽阈值。声压级改变后需重新计算。"
             "该读数用于定位可能听到的差异，实际可听性还取决于环境和听者。",
    "Perceptual estimates": "Select Auditory masking and set the SPL of a full-scale sine before running Compare. "
             "A is the reference. The analyzer estimates noise-to-mask ratio, above-mask fraction "
             "and weighted log spectral distance by Bark band. Positive NMR indicates that the error energy "
             "exceeds the estimated masking threshold. Recalculate after changing SPL. "
             "Listening conditions and the listener affect audibility.",
}


def guide(source):
    chapters = source.split("\n## ")
    kept = [chapters[0].replace("# Auralis ", "# Auralis Lite ", 1)]
    for chapter in chapters[1:]:
        title, _, body = chapter.partition("\n")
        if title in OMIT:
            continue
        sections = body.split("\n### ")
        text = [sections[0]]
        for section in sections[1:]:
            label = section.split("\n", 1)[0].strip()
            text.append(label + "\n\n" + MASKING[label] + "\n" if label in MASKING else section)
        kept.append(title + "\n" + "\n### ".join(text))
    result = "\n## ".join(kept)
    for phrase in ("按 Ctrl+K 可另外用 CLAP 或 MERT 检索。", " Press Ctrl+K for a separate CLAP or MERT search.",
                   "**Ctrl+K** 打开本地 AI。", " **Ctrl+K** opens local AI.",
                   "独立分析模式不会检查更新。", " Independent analysis mode does not check for updates."):
        result = result.replace(phrase, "")
    return result


def view(source):
    def remove(match):
        if "/*@full*/" in match.group(1):
            raise ValueError("Nested full-edition annotations")
        return ""
    text = FULL.sub(remove, source)
    if "/*@full*/" in text or "/*@end*/" in text:
        raise ValueError("Unpaired full-edition annotations")
    return text


def main():
    target = Path(sys.argv[1])
    for name in sys.argv[2:]:
        file = Path(name)
        source = file.read_text(encoding="utf-8")
        text = guide(source) if file.suffix == ".md" else view(source)
        if found := FORBIDDEN.search(text):
            raise ValueError(f"{name}: unmarked full-edition feature {found.group()}")
        out = target / file
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
