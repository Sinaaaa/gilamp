# GiLamp

Minimal Scintilla + Qt6 text editor skeleton.

## Dependencies
    sudo apt install build-essential cmake qt6-base-dev qt6-5compat-dev

## Get Scintilla + Lexilla (source, built directly into the binary)
    mkdir -p third_party && cd third_party
    git clone --depth 1 https://github.com/mirror/scintilla scintilla
    git clone --depth 1 https://github.com/ScintillaOrg/lexilla lexilla
    # layout: third_party/scintilla/{include,src,qt/ScintillaEditBase}
    #         third_party/lexilla/{include,lexlib,lexers,src}
    # (tested with Scintilla 5.5.2 + Lexilla 5.6.0)

## Build & run
    cmake -S . -B build && cmake --build build -j
    ./build/gilamp            # empty window
    ./build/gilamp some.cpp   # open (or create) a file

## Config
`~/.config/Gilamp/gilamp.conf` (INI), created on first launch:

    [Font]
    family=Monospace
    size=11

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
`main()` shows the window with menus only; the Scintilla widget, config load,
font and optional file open happen in a 0ms timer right after the first show.
The lexer is only created once a file with a known extension is opened.
