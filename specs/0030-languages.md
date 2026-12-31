# 0030: Languages

Status: accepted

Mandu'a speaks English and Latin American Spanish. It follows the language of the system, and
the user can choose another in the settings.

## Choosing

- *Language* in the settings of every app: *System*, *English*, *Español*. It takes effect at
  once on Android and in the terminal; on the desktop, when the app is opened again, which
  the setting says.
- *System* means Spanish for any Spanish (`es`, `es-PY`, `es-MX`, `es-ES`...) and English for
  every other language. On Linux it is what `LC_ALL`, `LC_MESSAGES` and `LANG` say, in that
  order.
- It is kept with the other settings of the folder of notes, so the desktop and terminal
  apps share it, and each device has its own.
- From Android 13 on, the system has a setting for the language of each app. It and ours are
  the same one: changing either changes both.
- The `mandua` command follows the same setting.

## The Spanish

- Neutral Latin American: *tú*, no *vos* or *vosotros*; *computadora*, *archivo*, *carpeta*.
- Buttons and commands are infinitives: *Guardar*, *Conectar al servidor*.
- Terms are the same everywhere, from a short glossary at the beginning of the translations: *note* is
  *nota*, *trash* is *papelera*, *recovery key* is *clave de recuperación*, *passphrase* is
  *frase de contraseña*, *sync* is *sincronizar*.
- Dates and numbers are written as that language does.
- The author reads all of it before it is released.

## What is not translated

- What is in files: Markdown, `assets/`, `.trash/`, `-conflict`, and words such as `due:`.
- Names of commands and options: `mandua status`, `--read-only`.
- What agents see through MCP, and logs, which are for programs and for reporting problems.
- Output of the commands for scripts (`mandua <folder> list` and the others).
- For now: the scripts that install a server or an agent, the documentation, and the pages
  of a release.

## How

- One table in the core, from the English text to the Spanish one, for all apps. Android
  takes its text from it too, through the bridge, so that nothing is translated twice.
- The source of that table is `core/translations/es.po`, in the format of gettext, which
  translators and their editors know. The build turns it into C++, so the apps need no
  library for it and read no file. A mistake in the file stops the build.
- A text with something in it is translated whole, with places to fill in (`{0} notes in
  {1}`), never in pieces, and has a form for one and another for many where it needs it.
- Code asks for a text by its English one. A check that runs with the linter finds every
  text shown to the user and fails if it has no translation, if a translation is of no text
  any more, or if the places to fill in differ.
- Programs do not decide anything by reading a text meant for people.
- Windows that GTK or Android provide, as the one that chooses a file, are in the
  language of the system.

## Acceptance criteria

- With a phone in Spanish, the app opens in Spanish without touching any setting; with one in
  French, in English. The same holds on Linux with `LANG`.
- The setting wins over the system in each app, and stays after closing it.
- The journeys of each app pass in both languages, and no English is left on the screens
  they visit in Spanish.
- Nothing is cut off in Spanish at 80 columns, on a narrow phone or in the desktop settings.
- Startup is not measurably slower.
