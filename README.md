# Jot

A quick notes scratchpad for the Omarchy desktop. Several notes, each with a
title, saved the moment you stop typing.

![Jot showing a note with three tabs](screenshots/jot.png)

## What it does

Jot opens straight into your notes and puts the cursor at the end of the
current one. Type anything; it writes the note half a second after the last
keystroke, and again when the window closes. Everything is kept in
`~/.local/state/jot/notes.json`, and every write is atomic, so a failed save
never truncates the note you already had. A single note from an older Jot is
imported on first start.

Use the tabs to keep a few things going at once, or give each note a title in
the field above the page. `Open…` reads a `.txt` file into its own tab through
the desktop's native file dialog, and `Save as…` writes the current note to a
text file. Once a note belongs to a file, later edits are saved back to that
file atomically. Closing a tab asks first and leaves the file on disk alone.

It follows the Omarchy theme (light or dark), the rounding of your Hyprland
windows, the text size picked under Setup > Appearance > Text size, and the
language picked under Setup > Region > Language.

## Shortcuts

| Keys | Action |
| --- | --- |
| `F1` or `Ctrl+?` | Show or hide the shortcuts |
| `Ctrl+N` | New note |
| `Ctrl+Tab` | Next note |
| `Ctrl+Shift+Tab` | Previous note |
| `Ctrl+O` | Open a text file |
| `Ctrl+S` | Save the note now |
| `Ctrl+Shift+S` | Save as a text file |
| `Ctrl+W` | Close this note |
| `Ctrl+Q` | Quit |

Typing itself is the main action; there are no bare-key shortcuts, so every
key belongs to the editor.

## Build and test

```bash
bin/build
bin/test
```

`bin/test` builds everything and runs the test suite offscreen. The tests cover
loading and importing notes, atomic saving, reading and writing text files,
multiple notes, the theme and text size, the translator, the catalogs, and the
real window answering the keyboard.

## Try it in the launcher

```bash
cmake --install build --prefix ~/.local
```

That installs the binary, the `.desktop` entry, and the icon for the current
user, so Jot appears in the Omarchy app launcher (`Super + Space`).

## License

MIT. The starter files come from the Omarchy app templates by David Heinemeier
Hansson, under the same license. The portal file picker is adapted from Omacut,
also MIT.
