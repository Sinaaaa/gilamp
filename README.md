# GiLamp

Minimal Scintilla + Qt6 text editor skeleton.

## Dependencies
    sudo apt install build-essential cmake qt6-base-dev qt6-5compat-dev

## Get Scintilla (source, built directly into the binary)
    mkdir -p third_party && cd third_party
    # download the latest Scintilla 5.x source tarball from https://www.scintilla.org/ and extract it so you have:
    #   third_party/scintilla/{include,src,qt/ScintillaEditBase}
    # or: git clone https://github.com/mirror/scintilla third_party/scintilla

## Build & run
    cmake -S . -B build && cmake --build build -j
    ./build/gilamp [file]

## Config
`~/.config/Gilamp/gilamp.conf` (INI), created on first launch:

    [Font]
    family=Monospace
    size=11

## Startup design
`main()` shows the window with menus only; the Scintilla widget, config load,
font and optional file open happen in a 0ms timer right after the first show.
Lexers are intentionally not compiled in yet.
