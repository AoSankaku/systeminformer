#!/usr/bin/env python3
"""Restartable local GPU bootstrap; generated catalogs remain editable JSON.

No model or Python dependency is required by the application or the catalog build.
The MIT-licensed facebook/m2m100_418M model is used only by this optional tool.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import time
from pathlib import Path

from catalog import BUILD, LOCDIR, LOCALES, PLACEHOLDER, TECHNICAL, markup, ordinal, write_json

os.environ.setdefault("HF_HOME", str(BUILD / "huggingface"))
os.environ.setdefault("HF_HUB_DISABLE_SYMLINKS_WARNING", "1")
os.environ.setdefault("HF_HUB_DISABLE_XET", "1")
os.environ.setdefault("TOKENIZERS_PARALLELISM", "false")

LANGUAGES = {"ja": "ja", "zh-CN": "zh", "hi": "hi", "es": "es", "fr": "fr", "de": "de", "pt-BR": "pt",
             "ru": "ru", "ar": "ar", "id": "id", "ko": "ko", "vi": "vi", "tr": "tr", "it": "it", "pl": "pl",
             "cs": "cs", "ms": "ms", "ro": "ro"}
MODEL = "facebook/m2m100_418M"
# Pinned model commit for reproducibility, resolved from the public model repository.
REVISION = "55c2e61bbf05dfb8d7abccdc3fae6fc8512fd636"


def overrides() -> dict[str, dict[str, str]]:
    path = LOCDIR / "overrides.json"
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


def base_text(source: str) -> tuple[str, str, list[str]]:
    shortcut = re.search(r"[\t\b]", source)
    suffix = source[shortcut.start():] if shortcut else ""
    text = source[:shortcut.start()] if shortcut else source
    mnemonics = re.findall(r"(?<!&)&(?!&)(.)", text)
    text = re.sub(r"(?<!&)&(?!&)", "", text)
    return text, suffix, mnemonics


TECH_PATTERN = re.compile(r"(?<![\w])(?:" + "|".join(re.escape(word) for word in sorted(TECHNICAL, key=len, reverse=True) if len(word) > 1) + r")(?![\w])")
PROTECTED = re.compile(PLACEHOLDER.pattern + r"|0[xX](?=%)|&&|[\r\n]+|<[^>]+>|"
    r"[A-Za-z]:\\[^\r\n\"<>]+?(?=[.!?](?:\s|$)|[,;]|$)|"
    r"https?://[^\s<>]+|\b[\w*?-]+\.(?:exe|dll|sys)\b|" + TECH_PATTERN.pattern)


def pieces(source: str) -> list[tuple[bool, str]]:
    """Translate prose around exact formatting/markup and technical invariants."""
    result = []; cursor = 0
    for match in PROTECTED.finditer(source):
        if match.start() > cursor: result.append((False, source[cursor:match.start()]))
        result.append((True, match[0])); cursor = match.end()
    if cursor < len(source): result.append((False, source[cursor:]))
    return result


def phrase(text: str) -> tuple[str, str, str]:
    match = re.match(r"^(\W*)(.*?)(\W*)$", text, re.DOTALL)
    return match[1], match[2], match[3]


def collect(sources: list[str], curated: dict[str, str]) -> list[str]:
    needed = set()
    for source in sources:
        if source in curated: continue
        clean, _, _ = base_text(source)
        for protected, value in pieces(clean):
            if not protected:
                _, middle, _ = phrase(value)
                if re.search(r"[A-Za-z]{2,}", middle) and middle not in curated: needed.add(middle)
    return sorted(needed, key=lambda value: (len(value), value))


def render(source: str, locale: str, translated: dict[str, str], curated: dict[str, str]) -> str:
    if source in curated: return curated[source]
    text, suffix, mnemonics = base_text(source)
    result = []
    for protected, value in pieces(text):
        if protected: result.append(value)
        else:
            lead, middle, tail = phrase(value)
            value = curated.get(middle, translated.get(middle, middle)) if re.search(r"[A-Za-z]{2,}", middle) else middle
            if locale == "ja":
                if re.search(r"\bthreads?\b", middle, re.I):
                    value = re.sub(r"\b[Tt]hread\b|トレード|トレッド|脅威", "スレッド", value)
                if re.search(r"\bhandles?\b", middle, re.I):
                    value = value.replace("手袋", "ハンドル").replace("手順", "ハンドル").replace("取引", "ハンドル")
                if re.search(r"\bheaps?\b", middle, re.I):
                    value = re.sub("ヘッピー|ヘップ|ヘッパ|ハイプ", "ヒープ", value)
                if re.search(r"\btokens?\b", middle, re.I): value = re.sub("トーク(?!ン)", "トークン", value)
                if re.search(r"\breads?\b", middle, re.I): value = value.replace("読書", "読み取り")
                if re.search(r"\bstacks?\b", middle, re.I): value = value.replace("ステック", "スタック")
                if re.search(r"\bkernel\b", middle, re.I): value = value.replace("コアドライバー", "カーネルドライバー")
            result.append(lead + value + tail)
    target = "".join(result)
    # The inherited accelerator letter remains accessible on every keyboard;
    # suffix notation avoids assigning duplicate translated first-letter keys.
    for mnemonic in mnemonics: target += f"(&{mnemonic})"
    return target + suffix


def generate(args: argparse.Namespace) -> None:
    import torch
    from transformers import M2M100ForConditionalGeneration, M2M100Tokenizer

    BUILD.mkdir(parents=True, exist_ok=True)
    job = {"pid": os.getpid(), "started": time.time(), "model": MODEL, "revision": REVISION, "device": "cuda", "status": "running"}
    write_json(BUILD / "job.json", job)
    if not torch.cuda.is_available(): raise SystemExit("CUDA GPU required for this bootstrap; no CPU fallback started")
    torch.set_num_threads(4)
    # Leave room for the desktop and other already-running GPU applications.
    torch.cuda.set_per_process_memory_fraction(0.65, 0)
    tokenizer = M2M100Tokenizer.from_pretrained(MODEL, revision=REVISION, src_lang="en", cache_dir=str(BUILD / "huggingface/hub"))
    # BF16 keeps the full exponent range needed by this model's encoder while
    # using Ada Tensor Cores. FP16 can overflow for long diagnostic paragraphs.
    model = M2M100ForConditionalGeneration.from_pretrained(MODEL, revision=REVISION, cache_dir=str(BUILD / "huggingface/hub"), torch_dtype=torch.bfloat16).to("cuda").eval()
    print(f"GPU: {torch.cuda.get_device_name(0)}; model loaded; PID {os.getpid()}", flush=True)
    sources = list(json.loads((LOCDIR / "sources.json").read_text(encoding="utf-8"))["messages"])
    curated_all = overrides()
    for locale, language in LANGUAGES.items():
        if args.locales and locale not in args.locales: continue
        curated = curated_all.get(locale, {})
        cachepath = BUILD / "cache" / f"{locale}.json"
        cache = json.loads(cachepath.read_text(encoding="utf-8")) if cachepath.exists() else {}
        needed = [value for value in collect(sources, curated) if value not in cache]
        print(f"{locale}: {len(needed)} new phrases ({len(cache)} cached)", flush=True)
        started = time.monotonic()
        offset = 0
        while offset < len(needed):
            batchsize = min(args.batch, len(needed) - offset)
            while True:
                batch = needed[offset:offset + batchsize]
                encoded = tokenizer(batch, return_tensors="pt", padding=True, truncation=True, max_length=512)
                # Large short-label batches amortize GPU launch overhead; long
                # paragraphs use smaller batches to avoid WDDM VRAM paging.
                if encoded.input_ids.numel() <= 2048 or batchsize <= 4: break
                batchsize = max(4, batchsize // 2)
            encoded = encoded.to("cuda")
            with torch.inference_mode():
                generated = model.generate(**encoded, forced_bos_token_id=tokenizer.get_lang_id(language), num_beams=args.beams, max_new_tokens=min(192, max(32, encoded.input_ids.shape[1] * 3)))
            decoded = tokenizer.batch_decode(generated, skip_special_tokens=True)
            for source, target in zip(batch, decoded):
                if not target.strip():
                    # Some fragments containing an unmatched parenthesis can make
                    # the model choose EOS immediately. Decode that phrase alone,
                    # with a larger beam and an explicit nonempty-output constraint.
                    retry = tokenizer([source], return_tensors="pt").to("cuda")
                    with torch.inference_mode():
                        output = model.generate(**retry, forced_bos_token_id=tokenizer.get_lang_id(language), num_beams=4, min_new_tokens=2, max_new_tokens=192)
                    target = tokenizer.batch_decode(output, skip_special_tokens=True)[0]
                    if not target.strip(): raise ValueError(f"Empty output after retry for {locale}/{source!r}")
                # The model may insert ampersands as prose. They cannot silently
                # become menu accelerators, and source punctuation is restored.
                cache[source] = target.strip().replace("&", "and").strip("\"“”").rstrip(".!?;:")
            write_json(cachepath, cache)
            torch.cuda.empty_cache()
            print(f"{locale}: {min(offset + len(batch), len(needed))}/{len(needed)} phrases, {time.monotonic() - started:.0f}s", flush=True)
            offset += len(batch)
        if args.repair:
            # Sentence-trained translation models sometimes copy a title-cased UI
            # fragment. Retry such text in ordinary sentence case, retaining only
            # genuinely different outputs. Technical invariants remain protected.
            wanted = set(collect(sources, curated))
            repair = [source for source in wanted if source in cache and source.casefold() == cache[source].casefold()
                      and re.search(r"[A-Za-z]{2,}", source) and source not in TECHNICAL
                      and not re.search(r"[a-z][A-Z]|[_\\]", source)]
            changed = 0
            for offset in range(0, len(repair), 32):
                batch = repair[offset:offset + 32]
                encoded = tokenizer([source.lower().rstrip(".!?") + "." for source in batch], return_tensors="pt", padding=True, truncation=True, max_length=512).to("cuda")
                with torch.inference_mode():
                    generated = model.generate(**encoded, forced_bos_token_id=tokenizer.get_lang_id(language), num_beams=4, max_new_tokens=128)
                for source, target in zip(batch, tokenizer.batch_decode(generated, skip_special_tokens=True)):
                    target = target.strip().rstrip(".!?;:").replace("&", "and")
                    if target and target.casefold() != source.casefold():
                        if source[0].isupper() and target[0].islower(): target = target[0].upper() + target[1:]
                        cache[source] = target; changed += 1
            write_json(cachepath, cache)
            print(f"{locale}: repaired {changed}/{len(repair)} copied prose fragments", flush=True)
        catalog = {"locale": locale, "name": LOCALES[locale][0], "direction": "rtl" if locale == "ar" else "ltr",
                   "messages": {source: render(source, locale, cache, curated) for source in sorted(sources, key=ordinal)}}
        write_json(LOCDIR / "locales" / f"{locale}.json", catalog)
    finalize(sources, curated_all)
    job.update({"status": "complete", "finished": time.time()})
    write_json(BUILD / "job.json", job)


def finalize(sources: list[str] | None = None, curated_all: dict | None = None) -> None:
    from opencc import OpenCC
    sources = sources or list(json.loads((LOCDIR / "sources.json").read_text(encoding="utf-8"))["messages"])
    # Pick up reviewed overrides written while a long bootstrap job was running.
    curated_all = overrides()
    for locale in LANGUAGES:
        cachepath = BUILD / "cache" / f"{locale}.json"
        if not cachepath.exists(): continue
        cache = json.loads(cachepath.read_text(encoding="utf-8"))
        curated = curated_all.get(locale, {})
        missing = set(collect(sources, curated)) - set(cache)
        if missing:
            print(f"{locale}: {len(missing)} source phrases need translation before finalization", flush=True)
            continue
        write_json(LOCDIR / "locales" / f"{locale}.json", {
            "locale": locale, "name": LOCALES[locale][0], "direction": "rtl" if locale == "ar" else "ltr",
            "messages": {source: render(source, locale, cache, curated) for source in sorted(sources, key=ordinal)}})
    write_json(LOCDIR / "locales/en.json", {"locale": "en", "name": "English", "direction": "ltr", "messages": {source: source for source in sorted(sources, key=ordinal)}})
    chinese_path = LOCDIR / "locales/zh-CN.json"
    if chinese_path.exists():
        chinese = json.loads(chinese_path.read_text(encoding="utf-8"))["messages"]
        for locale, config in (("zh-TW", "s2twp"), ("zh-HK", "s2hk")):
            converter = OpenCC(config)
            values = {source: converter.convert(chinese[source]) for source in sources}
            values.update({source: target for source, target in curated_all.get(locale, {}).items() if source in values})
            write_json(LOCDIR / "locales" / f"{locale}.json", {"locale": locale, "name": LOCALES[locale][0], "direction": "ltr", "messages": values})
    brazilian_path = LOCDIR / "locales/pt-BR.json"
    if brazilian_path.exists():
        values = json.loads(brazilian_path.read_text(encoding="utf-8"))["messages"]
        replacements = [(r"\barquivos\b", "ficheiros"), (r"\bArquivos\b", "Ficheiros"), (r"\barquivo\b", "ficheiro"),
                        (r"\bArquivo\b", "Ficheiro"), (r"\busuário\b", "utilizador"), (r"\bUsuário\b", "Utilizador"),
                        (r"\busuários\b", "utilizadores"), (r"\bUsuários\b", "Utilizadores"), (r"\btela\b", "ecrã"),
                        (r"\bTela\b", "Ecrã"), (r"\bGerenciador\b", "Gestor"), (r"\bgerenciador\b", "gestor")]
        european = {}
        for source, target in values.items():
            for pattern, replacement in replacements: target = re.sub(pattern, replacement, target)
            european[source] = target
        european.update({source: target for source, target in curated_all.get("pt-PT", {}).items() if source in european})
        write_json(LOCDIR / "locales/pt-PT.json", {"locale": "pt-PT", "name": LOCALES["pt-PT"][0], "direction": "ltr", "messages": european})
    unchanged = {}
    for path in sorted((LOCDIR / "locales").glob("*.json")):
        locale = path.stem
        if locale == "en": continue
        values = json.loads(path.read_text(encoding="utf-8"))["messages"]
        unchanged[locale] = [source for source, target in values.items() if source == target]
    write_json(LOCDIR / "unchanged.json", unchanged)
    print(f"Finalized catalogs; unchanged terms are explicitly recorded in localization/unchanged.json for review", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--locales", nargs="*")
    parser.add_argument("--batch", type=int, default=32)
    parser.add_argument("--beams", type=int, default=2)
    parser.add_argument("--finalize", action="store_true")
    parser.add_argument("--repair", action="store_true", help="Retry untranslated prose fragments in sentence case")
    args = parser.parse_args()
    if args.finalize: finalize()
    else: generate(args)
