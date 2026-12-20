# Translating an AngelScript plugin

Put an optional `translations.json` beside the installed plugin's `meta.json`.
The keys are locales. Each value can be an inline catalog or the name of a
JSON or GNU gettext MO file relative to the plugin directory.

```json
{
  "de": {
    "Ready": "Bereit",
    "Open {}": "{} öffnen"
  },
  "de-AT": { "Ready": "Fertig" },
  "fr": "locales/fr.json",
  "es": "locales/es.mo"
}
```

A separate JSON file contains just the source strings and translations, for
example `{"Ready": "Prêt"}`. MO files use the source text as the message ID.
The plugin reads its catalog before script globals initialize. The offline
compiler checks the same functions without reading catalogs or running scripts.

```angelscript
void buildUi() {
  ui::label("status", tr("Ready"));
  ui::button("open", trFormat("Open {}", "Map001"));
}

void onLanguageChanged() {
  ui::setValue("status", tr("Ready"));
  ui::setValue("open", trFormat("Open {}", "Map001"));
}
```

Use `tr(source)` or `ui::tr(source)` for captions. `ui::locale()` returns the
editor's current locale. Lookup tries the most specific locale first, then
its parent languages. For example, `de_AT.UTF-8` also matches `de-AT` and
then `de`. Missing and empty translations fall back to Glacier's catalog
and its pseudo-translation setting. A plugin's translations stay private.
Command editors inherit the catalog selected by their plugin.

The optional `onLanguageChanged()` callback can refresh captions when the
locale, editor catalogs or pseudo-translation setting changes. Update labels
and buttons selectively so users keep their edits.

`trFormat` accepts one to three string arguments. Use `{}` for each argument
in order, or numbered placeholders such as `{1} – {0}` to reorder them. Use
`{{` and `}}` for literal braces. Arguments are inserted verbatim. An invalid
format falls back to the source format, then to the original source text.

To replace the catalog explicitly, call
`ui::loadTranslations("locales/alternate.json")` with another manifest.
It returns false on failure and keeps the previous catalog. The same file
access rules as `plugin::readFile` apply. Install the plugin under the
editor configuration directory's `plugins` folder. A catalog set may
contain up to 128 locales, 65,536 entries and 8 MiB of files in total.
