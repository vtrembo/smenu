# smenu

A fast, pipe-based Wayland menu written in C. Designed for sub-5ms cold-start with no daemon, no GTK, and no toolkit dependencies beyond Cairo and Pango.

Comparable to rofi/fuzzel/dmenu but built from scratch on raw Wayland + wlr-layer-shell.

## Current Status: Alpha (v0.1.0)

**Working:**
- Pipe mode — reads stdin, outputs selected line to stdout
- Fuzzy search with match highlighting
- Keyboard navigation (arrows, Ctrl+S/N down, Ctrl+W/P up)
- Mouse hover selection, click-to-select, scroll wheel
- Two positioning modes: `--center` (default) and `--at-cursor`
- Configurable theming via config file (Catppuccin Mocha default)
- HiDPI support (wp-fractional-scale + wp-viewporter)
- Clipboard picker wrapper script (`smenu-clipboard`)
- App launcher mode (`--launcher`) — reads .desktop files, shows icons
- Preview icon watermark when search narrows to 5 or fewer matches
- Dynamic and fixed-height modes
- Dim backdrop overlay

**Known Bugs (must fix):**
1. **Items overflow the panel in launcher mode** — see [Bug #1](#bug-1-items-overflow-panel)
2. **App doesn't actually launch from wrapper script** — see [Bug #2](#bug-2-app-doesnt-launch)

## Build

### Dependencies

| Library | Required | Purpose |
|---------|----------|---------|
| wayland-client | yes | Wayland protocol |
| wayland-protocols | yes | xdg-shell, fractional-scale, viewporter XMLs |
| xkbcommon | yes | Keyboard input handling |
| pangocairo | yes | Text layout and rendering |
| cairo | yes | 2D rendering, PNG icon loading |
| librsvg-2.0 | no | SVG icon rendering (recommended for launcher mode) |

System packages (Arch):
```sh
pacman -S wayland wayland-protocols libxkbcommon pango cairo librsvg meson
```

### Compile

```sh
meson setup build
meson compile -C build
```

### Quality checks

```sh
ninja -C build clang-tidy
ninja -C build cppcheck
```

### Install

```sh
meson install -C build
```

Installs: `smenu` binary, `smenu-clipboard` and `smenu-launcher` scripts, and the default theme.

## Usage

### Pipe mode (stdin/stdout)

```sh
echo -e "one\ntwo\nthree" | ./build/smenu
```

```sh
# Clipboard picker (requires cliphist + wl-copy + wtype)
./scripts/smenu-clipboard
```

### App launcher mode

```sh
./build/smenu --launcher --center
```

```sh
# Via wrapper script (launches the selected app)
./scripts/smenu-launcher
```

### CLI Flags

| Flag | Description | Default |
|------|-------------|---------|
| `--center` | Position at screen center | yes |
| `--at-cursor` | Position near mouse pointer | no |
| `--launcher` | App launcher mode (reads .desktop files) | no |
| `--prompt TEXT` | Prompt string before input field | `""` (empty) |
| `--font NAME` | Font family | `JetBrains Mono` |
| `--font-size N` | Font size in points | `13` |
| `--width N` | Menu width in pixels | `600` |
| `--height N` | Fixed menu height in pixels (0 = dynamic) | `0` |
| `--max-visible N` | Max items shown at once | `15` |
| `--timing` | Print first-frame timing to stderr | no |

### Config File

Location: `~/.config/smenu/config` (or `$XDG_CONFIG_HOME/smenu/config`)

```ini
# All keys are optional — unset values use built-in defaults
font = JetBrains Mono
font_size = 13
width = 600
height = 0
max_visible = 15
padding = 12
border_width = 2
border_radius = 12
prompt =
case_insensitive = true

# Colors: #RRGGBB or #RRGGBBAA
background_color = #1e1e2e
text_color = #cdd6f4
prompt_color = #6c7086
input_color = #cdd6f4
selection_bg_color = #313244
selection_fg_color = #b4befe
border_color = #313244
match_color = #89b4fa
```

CLI flags override config file values.

### Keybindings

| Key | Action |
|-----|--------|
| Escape / Ctrl+C / Ctrl+[ | Cancel |
| Enter | Confirm selection |
| Up / Ctrl+W / Ctrl+P | Select previous item |
| Down / Ctrl+S / Ctrl+N | Select next item |
| Backspace | Delete character before cursor |
| Ctrl+A / Ctrl+U | Clear query |
| Mouse click on item | Select and confirm |
| Mouse click outside menu | Cancel |
| Scroll wheel | Navigate items |
| Mouse hover over items | Highlight item |

## Architecture

### Data Flow

```
stdin (pipe mode)         .desktop files (launcher mode)
       │                            │
       ▼                            ▼
  read_stdin_items()          desktop_scan()
       │                            │
       └────────┬───────────────────┘
                ▼
    struct smenu_item[] (text, output, icon_name, icon_path)
                │
                ▼
    fuzzy_update_matches() → struct smenu_match[] (sorted by score)
                │
                ▼
         render_frame() → Cairo surface → wl_surface_attach → display
```

### Rendering Pipeline (render.c:render_frame)

1. Get SHM buffer from double-buffer pool
2. Create Cairo surface over the buffer
3. Scale for HiDPI (fractional scale / 120.0)
4. Clear to transparent, draw dim backdrop (rgba 0,0,0,0.3)
5. Compute menu geometry (position, width, height)
6. `draw_background()` — rounded rect fill + border stroke
7. `draw_preview_icon()` — large watermark icon (launcher mode, ≤5 matches)
8. `draw_input_field()` — prompt + query text + cursor + separator
9. Draw visible items loop — `draw_item()` with icons (launcher) + text + match highlight
10. `draw_scrollbar()` — track + thumb when items overflow max_visible
11. Attach buffer, damage, commit

### Source Files

| File | Lines | Purpose |
|------|-------|---------|
| `src/main.c` | 275 | Entry point, CLI parsing, event loop, stdin reader |
| `src/wayland.c` | 545 | Wayland connection, registry, surface creation, pointer/keyboard/seat listeners |
| `src/render.c` | 409 | Full Cairo rendering pipeline |
| `src/input.c` | 238 | Keyboard handling, key repeat, xkb keymap |
| `src/fuzzy.c` | 117 | Fuzzy matching with scoring (consecutive, boundary, first-char bonuses) |
| `src/config.c` | 216 | Config file parsing, defaults (Catppuccin Mocha) |
| `src/desktop.c` | 292 | .desktop file scanning, field code stripping, dedup |
| `src/icons.c` | 328 | Icon theme detection, path resolution, PNG/SVG loading, lazy cache |
| `src/pool.c` | 105 | Double-buffered SHM pool (memfd_create + mmap) |
| `src/unicode.c` | 51 | UTF-8 cursor movement helpers |
| `src/smenu.h` | 172 | Central state: smenu_item, smenu_config, smenu_wayland, smenu_input, smenu_state |

### Wayland Protocols Used

| Protocol | Source | Purpose |
|----------|--------|---------|
| wlr-layer-shell-unstable-v1 | bundled in `protocols/` | Overlay surface + exclusive keyboard grab |
| xdg-shell | system (wayland-protocols) | Required by layer-shell |
| wp-fractional-scale-v1 | system (wayland-protocols staging) | HiDPI scale factor |
| wp-viewporter | system (wayland-protocols stable) | Logical ↔ buffer size mapping |

## Known Bugs — Details and Fixes

### Bug #1: Items Overflow Panel

**Symptom:** In launcher mode with `--height 400`, items are drawn below the bottom edge of the panel.

**Root cause:** `compute_menu_height()` in `src/render.c:44` returns the fixed height (400) when `config.height > 0`, but `max_visible` (default 15) is never clamped to fit within that height. The render loop at `render.c:382-394` draws `min(match_count, max_visible)` items, which at 15 items far exceeds what fits in 400px.

**Fix location:** `src/render.c` in `render_frame()`, after computing `item_height` and `menu_h`.

**Fix approach:**
1. After `compute_menu_height()` returns, calculate how many items actually fit:
   ```c
   int input_area = item_height + state->config.padding;
   int available = menu_h - input_area - state->config.padding * 2 - state->config.border_width * 2;
   int fits = available / item_height;
   if (fits < 1) fits = 1;
   ```
2. Use `fits` instead of `state->config.max_visible` when computing `vis` (the visible item count):
   ```c
   int effective_max = (state->config.height > 0 && fits < state->config.max_visible) ? fits : state->config.max_visible;
   int vis = state->match_count < effective_max ? state->match_count : effective_max;
   ```
3. Also apply this `effective_max` in `input.c` scroll clamping (line 177) and `wayland.c` pointer hit-testing (lines 107, 133) — anywhere `config.max_visible` is used for layout. Consider storing the effective value in `smenu_state` so it's computed once per frame.

### Bug #2: App Doesn't Launch

**Symptom:** Selecting an app in launcher mode does nothing — the wrapper script `smenu-launcher` exits without launching.

**Likely root causes (investigate in order):**

1. **`exec $selected` needs quoting.** The Exec string may contain spaces or arguments. In `scripts/smenu-launcher` line 5, change:
   ```sh
   exec $selected
   ```
   to:
   ```sh
   exec sh -c "$selected"
   ```
   Because Exec values like `firefox %u` (after field code stripping, becomes `firefox`) are fine, but values like `/usr/bin/my app --flag` need a shell to parse.

2. **Verify output is reaching stdout.** Run:
   ```sh
   selected=$(./build/smenu --launcher --center) && echo "GOT: $selected"
   ```
   If `$selected` is empty, the issue is in the output path in `main.c:238-244`. Check that `state.cancelled` is false and `state.match_count > 0` after the event loop.

3. **setsid for detached launch.** GUI apps may need to be detached from the terminal:
   ```sh
   exec setsid sh -c "$selected" &
   ```

## Roadmap to v1.0

### Priority 1 — Fix Blockers
- [ ] Fix items overflow (Bug #1 above)
- [ ] Fix app launching (Bug #2 above)

### Priority 2 — Polish
- [ ] **Theme file loading via CLI** — `--theme PATH` flag to load a specific theme file
- [ ] **Scrollbar in fixed-height mode** — scrollbar draws correctly but verify behavior when `effective_max < max_visible`
- [ ] **Dynamic height resize on filter** — when `config.height == 0` (dynamic mode), the menu already resizes. Verify it doesn't flicker or jump.
- [ ] **Cursor-mode edge clamping** — cursor mode clamps to screen bounds at 8px margins; verify on multi-monitor setups
- [ ] **Icon fallback chain** — when librsvg is not installed, SVG icons silently fail. Consider logging a warning once.

### Priority 3 — Features
- [ ] **Multi-selection mode** — hold Ctrl+click or Ctrl+Enter to select multiple items, output all on newlines
- [ ] **Custom key bindings** — configurable via config file
- [ ] **Desktop actions** — parse `Actions=` from .desktop files, show sub-menu
- [ ] **Flatpak/Snap support** — scan additional .desktop directories
- [ ] **Icon theme from CLI** — `--icon-theme NAME` override
- [ ] **Password/hidden input mode** — `--password` flag to mask query text
- [ ] **Locale-aware sorting** — use `strcoll` instead of `strcasecmp` for item sorting

### Priority 4 — Performance
- [ ] **Benchmark cold start** — target <5ms for pipe mode, <50ms for launcher mode on ~500 .desktop files
- [ ] **Lazy icon resolution** — resolve icons in background thread or on first visible draw instead of all upfront
- [ ] **Reduce allocations** — arena allocator for items/matches

## Project Structure

```
smenu/
├── meson.build                              # Build system
├── protocols/
│   └── wlr-layer-shell-unstable-v1.xml      # Bundled protocol
├── src/
│   ├── smenu.h          # Central types and state
│   ├── main.c           # Entry point and event loop
│   ├── wayland.c/.h     # Wayland connection and listeners
│   ├── render.c/.h      # Cairo rendering
│   ├── input.c/.h       # Keyboard handling
│   ├── fuzzy.c/.h       # Fuzzy matching
│   ├── config.c/.h      # Config file parsing
│   ├── desktop.c/.h     # .desktop file scanner
│   ├── icons.c/.h       # Icon resolution, loading, caching
│   ├── pool.c/.h        # SHM buffer pool
│   └── unicode.c/.h     # UTF-8 helpers
├── scripts/
│   ├── smenu-clipboard  # Clipboard picker wrapper
│   └── smenu-launcher   # App launcher wrapper
└── data/
    └── themes/
        └── catppuccin-mocha.conf
```

## Quality Gate

After every code change:
```sh
meson compile -C build && ninja -C build clang-tidy && ninja -C build cppcheck
```

All three must pass with zero warnings on user code. The build uses `-Werror` and `warning_level=2`.
