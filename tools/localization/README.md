# UI catalog tools

Run ordinary catalog operations with Python 3.12; no third-party package is needed:

```powershell
python tools/localization/catalog.py extract
python tools/localization/curated.py
python tools/localization/catalog.py build
python tools/localization/catalog.py check
python -m unittest discover -s tools/localization -p test_catalog.py
```

`extract` records the exact English source and every resource/runtime source
location in `localization/sources.json`. It parses C strings and resource blocks,
including adjacent literals, comments, escapes, and doubled resource quotes.
Only dialog captions, text controls, menus, and string tables enter localized
resource copies. Fonts, control classes, IDs, accelerator tables, images, and
version metadata remain in the original resource file. Display literals passed
to explicit `PhTranslate` calls and known shared UI helpers enter the runtime
catalog; registry identifiers, paths, and persistent setting keys do not.
Use `PH_UI_TEXT(L"...")` for a display-only literal in a constant initializer;
the macro preserves the constant expression and its consumer translates the
text at display time. User data and protocol identifiers must not use it.

Binary resource names are unquoted canonical identifiers: `PH_TRANSLATION_JA`,
`PH_TRANSLATION_ZH_CN`, and so on. Uppercase the locale code and replace hyphens
with underscores. The runtime lookup must apply the same normalization. Resource
names must not contain literal quotation marks.

`build` compiles the checked-in editable locale JSON files to deterministic PHL1
UTF-16 binary catalogs and localized resource variants. It does not translate or
download anything. The original English resources are retained, so the generated
variants contain the other 21 languages. Arabic dialog templates carry RTL styles.
Dialog geometry gains horizontal room while retaining control positions relative
to one another, original heights, classes, fonts, and style expressions.

`check` verifies locale metadata, complete source coverage, nonempty translations,
the exact ordered printf/FormatMessage placeholders, ampersand accelerators,
literal ampersands, and keyboard shortcut suffixes. Binary verification includes
UTF-16 validity, aligned absolute offsets, bounds, terminators, ordering, and a
round trip of every catalog entry. UTF-16 code-unit ordering matches Windows;
ordinary Python code-point sorting is deliberately not used.
Identical English source/target text must pass the reviewed technical-symbol,
unit, and native-cognate policy in `localization/invariants.json`; untranslated
English sentences are rejected. `build` performs this validation before emitting
resources, and `check` also detects stale or corrupted generated binary catalogs.
The checked-in `reviewed-terms.json` glossary takes precedence over the bootstrap
and covers computing nouns, process actions, and their menu variants. `check`
compares actual mnemonic, shortcut, punctuation, case, tree-action, and native-mode
variants against that glossary. Exact canonical structure-field dumps and hash
algorithm names are enumerated in `technical_formats` with their reasons;
ordinary English sentences are not exempt. Full per-locale semantic corrections
are retained in `reviewed-<locale>.json` and checked alongside the shared glossary.
The catalogs received an AI review of every source/target pair, including
technical actions and installer warnings. This does not constitute a professional
native-speaker review.

Import an additional reviewed glossary with
`python tools/localization/curated.py --import-reviewed <reviewed-json>`.
The input is `{ "English source": { "locale": "translation" } }` with all 22
locales present for each term. Imports merge with the checked-in glossary and
validate formatting before replacing any term.

## Optional local translation bootstrap

The editable translations were bootstrapped locally with the MIT-licensed
[`facebook/m2m100_418M`](https://huggingface.co/facebook/m2m100_418M) model pinned to
revision `55c2e61bbf05dfb8d7abccdc3fae6fc8512fd636`, then combined with reviewed common
UI and memory-heading terminology from `curated.py`. Model translations are a
starting point for native-language review. Their presence does not imply human
review of every diagnostic or specialized technical term.

The model and its dependencies are development tools only and are never packaged
with the application. All environments, downloaded weights, caches, progress logs,
and PID records stay in the ignored `build/obj/localization` directory. Use `uv`
with the pinned `pyproject.toml` dependencies to create a project-local environment.
The PyTorch CUDA 12.4 wheel index is the official PyTorch index. Nothing is installed
globally and no account, API key, or paid translation service is used.

```powershell
$env:UV_CACHE_DIR = Join-Path (Get-Location) 'build/obj/localization/uv-cache'
uv venv --python 3.12 build/obj/localization/.venv
uv pip install --python build/obj/localization/.venv/Scripts/python.exe torch==2.6.0 --index-url https://download.pytorch.org/whl/cu124
uv pip install --python build/obj/localization/.venv/Scripts/python.exe transformers==4.51.3 sentencepiece==0.2.0 sacremoses==0.1.1 opencc-python-reimplemented==0.1.7
$env:PYTHONUTF8 = '1'
build/obj/localization/.venv/Scripts/python.exe tools/localization/bootstrap.py
```

The job requires a CUDA GPU, writes `job.json`, and persists every completed batch
to a per-locale phrase cache. Restart the same command after interruption; cached
phrases are reused. Exact format arguments, technical invariants, links, newlines,
accelerators, and shortcut suffixes are reconstructed separately from prose.
Use `--repair` to retry copied prose fragments in sentence case. Reviewed overrides
always take precedence over model text. This retry does not establish semantic
correctness; technical terminology and destructive-action warnings need review.
Chinese Taiwan and Hong Kong use their respective OpenCC regional conversions;
European Portuguese uses reviewed terminology and a Brazilian-to-European term
conversion. `localization/unchanged.json` records identical source/target terms
for review, including product names, units, acronyms, and native cognates.

After adding or changing a source string, extract again, add reviewed overrides
where appropriate, translate the new cache entries, run `check`, and rebuild.
Catalogs and generated resources are checked in so ordinary native builds do not
need Python, a GPU, network access, or model weights.
