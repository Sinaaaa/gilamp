# GiLamp

This app is largely inspired by Geany, based on Scintilla just the same, but my app is much more limited, It's not a full IDE.
GiLamp = Geany in Lamp (yes, I know my naming sense is not amazing)

The things I like in Geany are there, the things I don't are not + much better performance in some respects. 

![Screenshot](screenshot.png)

## Dependencies
Debian / Ubuntu:

    sudo apt install build-essential cmake ninja-build git qt6-base-dev qt6-5compat-dev

Arch Linux:

    sudo pacman -S --needed base-devel cmake ninja git qt6-base qt6-5compat

## Install 
    (can delete the build folder for a clean make if needed) 
    git clone https://github.com/Sinaaaa/gilamp
    cd gilamp
    git clone --depth 1 https://github.com/mirror/scintilla.git third_party/scintilla
    git clone --depth 1 https://github.com/ScintillaOrg/lexilla third_party/lexilla
    cmake -S . -B build -G Ninja
    cmake --build build
    sudo cmake --install build

## Config
`~/.config/Gilamp/gilamp.conf` (INI), created on first launch:
`~/.config/Gilamp/themes/`, created on the first time clicking the theme selector in preferences. (generates the ini files for the default themes & obviously you can change the files or add more)

## Features

**Files**
- Opens a file given on the command line; New / Open / Save / Save As with an unsaved-changes prompt.
- Big files load on a background thread: the window stays responsive, the current document stays on screen
  (read-only) until the new one is ready, and a failed open leaves it untouched. Opening something else, or
  File > New, while a load is running simply supersedes it.
- Own lightweight file picker for Open and Save As: no icons or MIME lookups (fast cold start), hidden files always
  shown, places are only Home and mounted drives, Backspace / Alt+Up goes to the parent folder, you can type or paste
  a path, overwriting asks for a second press on "Overwrite". It uses the theme colours and never blocks the window.
- If the file changes on disk behind your back, a "Read Only Mode!" banner appears and Save is hidden, so you can't
  overwrite the newer version by accident.
- Prompts and dialogs are non-modal and never grab focus or raise themselves: the window manager decides.
- Brief on-screen toasts for "File Saved" and replace counts.

**History** (the History menu)
- File History: the last 15 opened or saved files.
- Search History: the last 15 searches per file, with their results restored exactly as they were shown.
- Both are shared between all running GiLamp windows, kept in RAM (`/dev/shm`), survive closing GiLamp and are gone
  after a reboot.

**Editing**
- Undo / Redo / Cut / Copy / Paste / Select All, plus Delete Word Before Cursor (Ctrl+K).
- Toggle Line Commentation (Ctrl+E) and Comment / Uncomment in the right-click menu. It knows each language's comment
  syntax (line comments or block comments) and tells you when commenting isn't possible. (works differently from Geany's same option, this one is not an inversion, it's an actually useful toggle)
- Per-language indentation: tab width, spaces or real tabs (real tabs for Makefile and Go), indentation guides.
- Word wrap toggle in the View menu (on by default only for plain `.txt` files), indentation guides toggle.

**Search** (Find Ctrl+F, Replace Ctrl+H)
- Find with Next / Previous, regular expressions, escape sequences, case sensitive, whole word, match from start of word.
- In Selection and In Document searches: In Document lists every matching line in a bottom results bar; click a line
  to jump to the match. The bar can be closed or dragged to any height.
- Replace one, in selection or in the whole document, with regular expressions.

**Display**
- Syntax highlighting through Lexilla for about 40 languages, folding where the lexer supports it (see Highlighting). Outside of those 40 added a general lexxer that should work for a great many
things, including & not limited to basic txt files with numbers, quotes or brackets in them. 
- Gutter with line numbers and a fold strip, resizable and hideable by dragging its edge (see Margins).
- Themes: The most popular vscode themes I don't hate are built in, basically. (it's not accurate & not everything is the same, but there are attractive options for everyone, including some light themes)
- "Hot swap" option: recolours any theme's green to orange and purple to a faded pink. (I'm not a fan of green being used for the important stuff & this is prettier to me with a great many themes)
- Rubberband auto-scroll when drag-selecting past the edge of the view, with configurable speed and two speed ups first after 3 & then after 5 seconds. I have wasted a lot energy on this, actual human effort to think up ways to scroll pixel by pixel instead of line & by line & then find ways to make it faster. (Scintilla only supports line by line) Anyway I'm fairly satisfied with the end result.
The minutia can be configured in preferences. The defaults are 120fps at 20 lines / second. (and 2x speed up for gear 2 & 5x for gear 3) On wayland if you have a 60hz display setting 60fps will work well & is recommended. On xorg if the hardware can take it even 240fps has a bit of a smoothness benefit, depending on which compositor or especially if no compositor is used. Rubberband scrolling is a surprisingly challenging problem btw. Even if in theory your code is perfect, vsync may completely ruin the feel, horizontal lines going up or down is the worst case for typical vsync methods. 

**Preferences**
- Fonts and sizes for the text, the gutter, the menus and the search results bar; menu text margins; results bar max height after a search; rubberband speed and multiplier; theme and hot swap.
- The mouse wheel never changes a value by accident: it scrolls the dialog.

## Highlighting
Languages are defined in `src/Languages.cpp` (extension -> Lexilla lexer, keyword sets,
style id -> colour category). Currently: C/C++, JS/TS/Java/C#, Python, Shell, Rust, JSON,
CMake, INI/conf, YAML, Markdown, HTML, XML. Light/dark colours follow the Qt palette.
Highlighting is skipped for files over 8 MB. To add a language, add a style map + a row in `kLangs`.

## Margins
- Line numbers (right-aligned) + fold strip form one gutter. Its right edge is a visible 2px line:
  drag it to resize the numbers column (never narrower than the digits need). Drag it past
  halfway to the left to hide numbers and fold strip together; drag the line (left edge) back to
  show them again. Not persisted yet.
- Fold strip with Geany-style `[+]`/`[-]` boxes and tree lines. Click a box to fold a block into one
  line (` ... `); folded text is still part of the document, so selecting/copying over it includes it.
  Blocks unfold automatically when you edit inside them or jump to a hidden line.
  Folding comes from the Lexilla lexer (braces, indentation, tags), so it appears for known file types.

## Startup design
`main()` only creates the window; everything heavy is deferred so the window appears as fast as possible:
- The config, theme and menus are set up before the first show, so the very first frame is already in its final colours.
- The Scintilla widget, fonts and the optional file open are built only after the window has really been exposed
  and its first frame handed to the display server.
- The startup file is read and turned into a Scintilla document on a worker thread, then swapped in, so even a very
  large file doesn't delay the window.
- The icon-theme lookup, the file watcher, the file-history bookkeeping and the lexer all happen lazily (the lexer is
  only created once a file with a known extension is opened).

Credits
=======

Editor component
----------------

gilamp's editing component and syntax lexers are Scintilla and Lexilla,
created by Neil Hodgson.

License for Lexilla, Scintilla, and SciTE

Copyright 1998-2021 by Neil Hodgson <neilh@scintilla.org>

All Rights Reserved

Permission to use, copy, modify, and distribute this software and its
documentation for any purpose and without fee is hereby granted,
provided that the above copyright notice appear in all copies and that
both that copyright notice and this permission notice appear in
supporting documentation.

NEIL HODGSON DISCLAIMS ALL WARRANTIES WITH REGARD TO THIS
SOFTWARE, INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY
AND FITNESS, IN NO EVENT SHALL NEIL HODGSON BE LIABLE FOR ANY
SPECIAL, INDIRECT OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER
TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE
OR PERFORMANCE OF THIS SOFTWARE.

Colour themes
-------------

None of the built-in colour themes were created by the author of gilamp.
Each theme's palette and design are the work of its original creator(s)
below, adapted here for gilamp's syntax categories. The themes remain
the copyright of their respective creators and are used under the
licences noted. Theme names belong to their respective projects; no
endorsement by any of them is implied.

Tokyo Night Storm, Tokyo Night, Tokyo Night Moon, Tokyo Night Light
    Enkia (Tokyo Night for Visual Studio Code, MIT) and
    Folke Lemaitre (tokyonight.nvim, Apache-2.0; Moon palette and
    italic rules)
    https://github.com/enkia/tokyo-night-vscode-theme
    https://github.com/folke/tokyonight.nvim

Catppuccin Latte, Catppuccin Frappe, Catppuccin Macchiato, Catppuccin Mocha
    The Catppuccin project and its contributors (originally created
    by Pocco81); palette and Visual Studio Code port by Catppuccin, MIT
    https://github.com/catppuccin/catppuccin
    https://github.com/catppuccin/vscode

Ayu Dark, Ayu Mirage, Ayu Light
    Ike Kurghinyan (ayu for Visual Studio Code); original Ayu theme
    by dempfi, ayu-colors palette by Konstantin Pschera, MIT
    https://github.com/ayu-theme/vscode-ayu

Bluloco Dark
    Umut Topuzoğlu (uloco), LGPL-3.0
    https://github.com/uloco/theme-bluloco-dark

Cobalt2
    Wes Bos, MIT
    https://github.com/wesbos/cobalt2-vscode

Dracula
    Zeno Rocha and the Dracula Theme contributors, MIT
    https://github.com/dracula/dracula-theme

Everforest
    Sainnhe Park (sainnhe) and contributors, MIT
    https://github.com/sainnhe/everforest

GitHub Dark
    GitHub's Primer team, MIT
    https://github.com/primer/github-vscode-theme

Gruvbox
    Pavel Pertsev (morhetz), MIT/X11
    https://github.com/morhetz/gruvbox

Kanagawa
    Tommaso Laurenzi (rebelot), MIT
    https://github.com/rebelot/kanagawa.nvim

Monokai
    Monokai and Monokai Pro colour schemes created by
    Wimer Hazenberg (Monokai); community-edition adaptation via
    Kate's Monokai-Pro-CE theme, after Subtheme's Monokai Pro
    adaptation (MIT). Monokai Pro colours are copyright Monokai.
    https://monokai.pro

Nightfox
    EdenEast, MIT
    https://github.com/EdenEast/nightfox.nvim

Noctis, Noctis Azureus, Noctis Bordo, Noctis Hibernus, Noctis Lilac,
Noctis Lux, Noctis Minimus, Noctis Obscuro, Noctis Sereno, Noctis Uva,
Noctis Viola
    Liviu Schera and contributors, MIT
    https://github.com/liviuschera/noctis

Nord
    Sven Greb and Arctic Ice Studio, MIT
    https://github.com/nordtheme/nord

One Dark Pro
    Binaryify, MIT; based on Atom's One Dark theme
    https://github.com/Binaryify/OneDark-Pro

One Monokai
    Joshua Azemoh (azemoh), MIT
    https://github.com/azemoh/vscode-one-monokai

Rose Pine
    The Rosé Pine project (mvllow) and contributors, MIT
    https://github.com/rose-pine/rose-pine-theme

Full licence texts for the themes above are available from their
respective project pages linked here.
  
