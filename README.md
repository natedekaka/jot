# Jot

A quick notes scratchpad for the Omarchy desktop. One window, one note, saved
the moment you stop typing.

![Jot showing a short note](screenshots/jot.png)

## What it does

Jot opens straight into a blank page and puts the cursor at the end of your
note. Type anything; it writes the note back to
`~/.local/state/jot/notes.txt` half a second after the last keystroke, and
again when the window closes. Saves are atomic, so a failed write never
truncates the note you already had.

It follows the Omarchy theme (light or dark), the rounding of your Hyprland
windows, the text size picked under Setup > Appearance > Text size, and the
language picked under Setup > Region > Language.

## Shortcuts

| Keys | Action |
| --- | --- |
| `F1` or `Ctrl+?` | Show or hide the shortcuts |
| `Ctrl+S` | Save the note now |
| `Ctrl+W` | Close the window |
| `Ctrl+Q` | Quit |

Typing itself is the main action; there are no bare-key shortcuts, so every
key belongs to the editor.

## Build and test

```bash
bin/build
bin/test
```

`bin/test` builds everything and runs the test suite offscreen. The tests cover
the note's loading and atomic saving, the theme and text size, the translator,
the catalogs, and the real window answering the keyboard.

## Try it in the launcher

```bash
cmake --install build --prefix ~/.local
```

That installs the binary, the `.desktop` entry, and the icon for the current
user, so Jot appears in the Omarchy app launcher (`Super + Space`).

## License

MIT. The starter files come from the Omarchy app templates by David Heinemeier
Hansson, under the same license.
