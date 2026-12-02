# Jot

[![Test](https://github.com/natedekaka/jot/actions/workflows/test.yml/badge.svg)](https://github.com/natedekaka/jot/actions/workflows/test.yml)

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

## Install on Omarchy

Jot is built with Qt 6 and packaged with the `packaging/PKGBUILD` in this
repository.

Install the build tools, then build and install the package:

```bash
sudo pacman -S --needed base-devel git
git clone https://github.com/natedekaka/jot.git
cd jot/packaging
makepkg -si
```

`makepkg` installs Qt 6 from the package dependencies. Open and Save as use the
desktop's native file dialog through `xdg-desktop-portal`; Omarchy already
provides a portal backend, and the package lists it as an optional dependency.

Remove the package with:

```bash
sudo pacman -Rns jot
```

Your notes are separate from the package and stay in
`~/.local/state/jot/notes.json` until you remove them yourself.

## Build and test

For development, install the dependencies and build in the checkout:

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative
bin/build
bin/test
```

`bin/test` builds everything and runs the test suite offscreen. The tests cover
loading and importing notes, atomic saving, reading and writing text files,
multiple notes, the theme and text size, the translator, the catalogs, and the
real window answering the keyboard.

To install a development build for just your user:

```bash
cmake --install build --prefix ~/.local
update-desktop-database ~/.local/share/applications
```

That puts Jot in the Omarchy app launcher (`Super + Space`). To remove that
user-local install:

```bash
rm -f ~/.local/bin/jot
rm -f ~/.local/share/applications/jot.desktop
rm -f ~/.local/share/icons/hicolor/scalable/apps/jot.svg
rm -rf ~/.local/share/licenses/jot
update-desktop-database ~/.local/share/applications
```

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

## License

MIT. The starter files come from the Omarchy app templates by David Heinemeier
Hansson, under the same license. The portal file picker is adapted from Omacut,
also MIT.
