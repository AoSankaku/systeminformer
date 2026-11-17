# User interface localization

The application and installer share locale identifiers and translation catalogs.
Supported locales are `ja`, `en`, `zh-CN`, `zh-TW`, `zh-HK`, `hi`, `es`, `fr`,
`de`, `pt-BR`, `pt-PT`, `ru`, `ar`, `id`, `ko`, `vi`, `tr`, `it`, `pl`, `cs`,
`ms`, and `ro`.

Language selection uses the saved application preference first, followed by the
installation's `language.txt`, the Windows display language, and English.
The installer records the selected language without changing another user's
settings. Application language changes take effect after restarting, using the
existing restart flow. Elevation and unattended installation preserve the locale.

Catalogs contain display text, never setting keys, process names, file paths,
registry names, or command-line syntax. Menu and property-page identities remain
English internally; only their displayed labels are translated. Formatting
placeholders and accelerator/shortcut markup must survive translation.

`phlib/include/localization.h` exposes the shared immutable locale list,
`PhSetUILanguage`, `PhGetUILanguage`, `PhGetDefaultUILanguage`, and `PhTranslate`.
Catalog strings remain valid for the lifetime of the executable's resource module.
Missing translations fall back to their English source.

Each locale JSON has `locale`, `name`, `direction`, and `messages` fields.
`messages` maps the exact English source to translated text. Generated binary
catalogs use little-endian `PHL1`, version 1, entry count, and a reserved word,
followed by pairs of absolute source/translation offsets and null-terminated
UTF-16 strings. Entries are sorted by the source's UTF-16 ordinal order.
They are embedded as unquoted `PH_TRANSLATION_<LOCALE>` RCDATA identifiers in the main
application and installer. Generated resource variants localize dialog templates;
explicit runtime translation and shared UI helpers cover constructed controls.
Resource identifiers uppercase the locale and replace hyphens with underscores
(for example `PH_TRANSLATION_ZH_CN`); saved locale codes retain BCP-47 spelling.

Verification must check catalog completeness, placeholders, locale fallback,
install-default persistence, saved user overrides, dialogs and dynamic menus,
short memory headers, and right-to-left layout. Native integration tests run on
private desktops that are never displayed. Installation tests use temporary
directories and must not install services, alter the registry, or replace a
running application.

Packaged installers must use the production installation path, including when
the native configuration is Debug: define `PH_SETUP_FULL_INSTALL` alongside
`PH_BUILD_API` when compiling the setup tool. Ordinary Debug setup builds retain
their existing extraction-only test behavior. Never execute a real update or
uninstall operation for localization verification; use `-validate-language`.
