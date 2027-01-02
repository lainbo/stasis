<div align="center">

<img src="resources/logo.svg" width="104" height="104" alt="Stasis" />

# Stasis

**Native screenshot, annotation, screen recording, and image collage utility for macOS and Windows.**

<p>
  <a href="https://github.com/lainbo/stasis/releases/latest"><img src="https://img.shields.io/badge/release-v1.24.0-d84a2e?style=flat-square" alt="Release v1.24.0" /></a>
  <img src="https://img.shields.io/badge/macOS-15.2%2B%20Apple%20Silicon-282b33?style=flat-square" alt="macOS 15.2+ Apple Silicon" />
  <img src="https://img.shields.io/badge/Windows-10%202004%2B%20%7C%2011%20x64-282b33?style=flat-square" alt="Windows 10 2004+ / 11 x64" />
  <img src="https://img.shields.io/badge/C%2B%2B20-Qt%206-3a3a3c?style=flat-square" alt="C++20 / Qt 6" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-3a3a3c?style=flat-square" alt="MIT License" /></a>
</p>

**English** · [简体中文](README.zh-Hans.md)

[Features](#features) · [Installation](#installation) · [Capture & Annotation](#capture-and-annotation) · [Recording](#screen-recording-and-trimming) · [Shortcuts](#shortcuts) · [Building](#building-from-source)

</div>

<br />

Stasis is a menu-bar / system-tray capture utility written in C++20 and Qt 6. It runs natively on Apple Silicon Macs (macOS 15.2+) and 64-bit Windows 10 (2004+) / Windows 11, with English and Simplified Chinese UI ([Language](#general-and-updates)).

![A screenshot with numbers, a highlight, an arrow, a rectangle, and text drawn on it. The toolbar and the arrow options are below the selection](resources/screenshots/en/annotate.webp)

## Features

- **Capture** — Region, full-screen, multi-monitor, delayed, and vertical/horizontal scrolling capture; automatic window and UI element detection; pixel magnifier and HEX/RGB color picker.
- **Annotate & Redact** — Arrows, lines, rectangles, ellipses, spotlights, text, auto-incrementing numbered steps, freehand pen, highlighter, plus pixelate, noise, barcode, and local OCR-powered smart redaction with custom PCRE rules.
- **Local OCR & QR** — Offline text extraction (Chinese, English, Japanese, and 46 Latin-script languages) and QR code decoding directly from selections or long captures.
- **Record & Trim** — MP4, WebM, and GIF screen recording with system audio, microphone mixing, click effects, keystroke overlay, pause/resume, and a built-in timeline trimmer for MP4/MOV/M4V.
- **Pin, History & Collage** — Pin screenshots or clipboard images above all windows with live re-editing; persistent screenshot history; re-editable recent captures; multi-image collage with automatic overlap merging.
- **Flexible Output** — Copy to clipboard, save as PNG, WebP, JPG, or AVIF (with optional silent direct save and copy-and-save).

| Window & element detection, color picker | Smart redaction |
|:---:|:---:|
| ![A blue frame around a chart on a web page. The magnifier next to the mouse shows coordinates and a color](resources/screenshots/en/pick-window.webp) | ![The email, phone number, address, and other details in a customer profile are covered with blocks](resources/screenshots/en/smart-mosaic.webp) |
| **Spotlight** | **Scrolling capture** |
| ![A dimmed screenshot with only two areas left bright](resources/screenshots/en/spotlight.webp) | ![Scrolling a web page inside the selection. The preview on the right shows the long image so far](resources/screenshots/en/long-capture.webp) |

See [Appearance](#appearance) for light/dark themes, and [Screen Recording](#screen-recording-and-trimming), [Pinned Images](#pinned-images), and [Image Collage](#image-collage) for their respective UIs.

## Installation

Download the latest release from [GitHub Releases](https://github.com/lainbo/stasis/releases/latest). Subsequent versions download and install automatically ([Updates](#general-and-updates)).

- **macOS (Apple Silicon, 15.2+)**: Open the `.dmg`, drag Stasis into “Applications”, and launch it from there. Because the app is not Apple-notarized, macOS blocks the first launch — go to “System Settings → Privacy & Security” and click “Open Anyway”.
- **Windows (x64, Win 10 2004+ / Win 11)**: Run `-Setup.exe`. It installs per-user without administrator privileges and follows your Windows display language (English or Chinese). Because the installer is unsigned, click “More info” → “Run anyway” on the SmartScreen prompt. Quit Stasis before manually upgrading or uninstalling. Uninstall via “Settings → Apps → Installed apps” (settings are preserved).

## Capture and Annotation

This section documents macOS defaults; for Windows shortcuts and behavioral differences, see [Windows Differences](#windows-differences).

Press `Ctrl+Opt+A` (Control + Option + A) or click the menu bar icon → “Take screenshot” to freeze the screen. The menu bar menu also provides “Image collage…”, “Trim video…”, “Screenshot history…”, “Settings…”, “Restart Stasis”, and “Quit Stasis”. Most shortcuts can be customized in [Shortcuts](#shortcuts).

### Selection and Color Picking

| Action | Trigger / Behavior |
|---|---|
| Select region | Drag with the left mouse button (works across displays). |
| Pick window / UI element | Hover before selecting to frame the window or element (shows pixel origin and size; empty space frames the full screen). Click to select, double-click to copy immediately. Scroll up/down to step out/in a level; press `Tab` to toggle whole-window-only mode. Element detection requires an extra permission ([Detect elements in windows](#detect-elements-in-windows)). |
| Restore last selection | Press `Space` (before or after selecting) to reuse the previous copied/saved/pinned selection rect. |
| Adjust / extend / reselect | Drag edges or corners anytime; drag inside (no tool open) to move — both cross-screen. Click outside (no tool open) to extend to that point; drag outside (no annotations, no tool open) to draw a new selection. |
| Exact pixel dimensions | Click the width or height label at top-left, enter pixels (odd values supported), and press Return / `Tab` or click away (`Esc` cancels). Out-of-bounds values highlight red with the maximum allowed. Disabled while dragging or after stopping a scrolling capture. |
| Lock aspect ratio | Click “Free” next to W×H and select `1:1`, `4:3`, `3:2`, `16:9`, `3:4`, or `9:16`. Applies to the current capture; auto-computes the paired dimension on manual input. |
| Magnifier & color picker | Shown while selecting or resizing edges/corners. Displays zoomed pixels, coordinates (px), and color. Press `C` to copy color and exit, `Shift` to toggle `#530a5b` / `rgb(83, 10, 91)`, `P` to toggle main-screen vs. current-screen origin (both choices persist). |
| Nudge cursor (1 px) | Press `W`/`A`/`S`/`D` or arrow keys (1 logical px; 2 physical px on Retina). Hold to repeat or hold two keys for diagonal movement. With `Shift` held, use the arrow keys. Works while holding LMB during selection, drawing, handle dragging, recording-frame resizing, or pin adjustments. |
| Toggle mouse pointer | Press `` ` `` (left of `1`) before or after selecting to include the pointer as captured. Hidden by default; renders below annotations and redactions; unavailable in scrolling captures and recordings. |
| Step back / exit | Right-click drops the selection (or exits if none), never discarding a selection with annotations or scrolled content; stops an active scrolling capture while keeping the image. `Esc` exits immediately. |

<details>
<summary>Multi-monitor scaling, selection restoration, and precision details</summary>

- **Cross-screen compositing**: Multi-display captures follow your OS display arrangement; empty gaps between monitors are filled black. With mixed scale factors, lower-DPI displays are scaled up to the highest factor. The toolbar opens on the display containing the cursor.
- **Restoring selections**: Existing annotations stay anchored to screen content (those outside the new rect are hidden until expanded). Unavailable with scrolling captures. If the original display was disconnected or its position/resolution changed, Stasis falls back to an earlier capture. Forgotten on quit or restart.
- **Dimension clamping & ratio**: Manual width/height keeps the top-left corner fixed, shifting back only when hitting the right or bottom screen edge. Changing aspect ratio preserves width and adjusts height immediately (shrinking if needed to fit).
- **Keyboard focus**: When LMB is not held, keys go to active text/number inputs and arrow keys continue adjusting the last-used slider.
- **Extension direction**: Clicking left/right of the selection changes width only; above/below changes height only; diagonally changes both. Works with existing annotations once no tool is active.

</details>

### Output, OCR, and QR Codes

After copying, saving, or pinning, the overlay closes and focus returns to your previous app for immediate pasting.

These three and OCR also work without selecting first: while a window or element is framed, press the shortcut (Return also copies; middle-click also pins) to use the framed area. If you “Cancel” saving, that area stays selected.

| Action | Trigger / Behavior |
|---|---|
| Copy to clipboard | Click the copy button, press `Cmd+C` or Return, or double-click the selection. |
| Save as image | Click the save button or press `Cmd+S` to choose folder and format ([File Formats](#direct-save-and-file-formats)). “Cancel” returns to the selection with annotations intact. Opens in the last-used folder (Desktop initially), named e.g. `Screenshot 2026-12-21 09.30.15.png`. Supports silent [direct save](#direct-save-and-file-formats). |
| OCR (“Copy recognized text”) | Click the OCR button (T in four corners) or press `O`. Closes immediately and copies extracted text locally (~0.3 s for a dozen lines, ~1.5 s for 40 long lines, several seconds for a full screen of small text). Supports scrolling captures; reads Chinese, English, Japanese, and 46 Latin-script languages; skips redacted regions. Notifies and preserves clipboard if nothing is found. |
| QR code decoding | Displays a centered blue dot on detected QR codes inside the selection (local decoding; also works on stopped scrolling captures). Hover to inspect, click “Copy” or “Open link” (for `http://`/`https://` in your default browser), then capture closes. Hidden while an annotation tool is open. |

### Annotation Tools

Click a tool button to open it and click again to close; use the small arrow on the right to switch variants. Content drawn outside the selection is clipped until the selection is enlarged.

| Tool | Variants & Usage |
|---|---|
| Arrow / Line | First toolbar button: even/tapered arrow, straight/wavy line. Hold `Shift` for horizontal, vertical, or 45° angles (also while dragging endpoints). |
| Rectangle / Ellipse | Shape button: outlined or filled. Hold `Shift` for square/circle. Stroke draws inward so outer bounds match your drag; thick strokes fill completely; shapes under 3 px wide/high are discarded. Round rectangle corners via “Corners” or inner corner dot handles. |
| Spotlight | Under the shape button: rectangular or elliptical. First spotlight dims the rest of the selection (“Dimming” 0–100); multiple spotlights share one dim layer. Other annotations render above the dim layer. Deleting the last spotlight removes dimming. |
| Text | Click for an auto-expanding box, or drag for a fixed-width wrapping box. Return inserts a newline; `Esc` or clicking empty space finishes. Double-click (or click selected text) to edit. Choose fonts with fuzzy search and adjust 1–10 px outlines in options. |
| Numbered steps | Click to place auto-incrementing markers (hold and drag to position). Choose badge style (filled circle, double circle, outlined circle, number only, or filled square), set “Next” (0–999), and pick numbering (`1.2.3`, `I.II.III`, `a.b.c`, `A.B.C`, `一.二.三`). Deleting a middle number renumbers subsequent ones. |
| Pen | Smoothed freehand strokes. Hold `Shift` for straight segments at any angle, release to resume freehand (repeatable within one stroke). Starting on an existing annotation draws a new stroke. |
| Highlighter | Tints light backgrounds while keeping dark text clear. Hold `Shift` for 0°/45°/90° lines. |
| Smart redact | Under redact options (checkered button with a star): runs local OCR and covers phone numbers, emails, Chinese ID numbers, bank cards, Chinese license plates, addresses, IPs, access keys, passwords, and QR codes using the current style. Click a missed line to cover it, then drag end handles. Works on scrolling captures and pins. Extensible via [Smart redact rules](#smart-redact-rules). |
| Pixelate / Noise / Barcode | Under redact options: Pixelate (rect or brush), Noise (rect or brush, unrecoverable), Barcode (sharp-corner rect only, unrecoverable random stripes blended into surrounding background). Use Noise or Barcode for passwords and ID numbers. |

<details>
<summary>Detailed tool mechanics (text wrapping, fonts, corner radius, numbering, and redaction)</summary>

- **Rectangle corners**: All four corners change uniformly and clamp to half the shorter side. Corner handles disappear when the shorter side is under 40 px (use the “Corners” input instead).
- **Text box boundaries & editing**: Stays within the selection while placing and typing — shifts left at the right edge before wrapping at ~10× font size, and shifts up at the bottom edge. Drag L/R or corners to adjust wrap width, T/B for height; drag the border while editing to move. While editing, `Cmd+C` copies selected characters (or the screenshot if none are selected).
- **Font picker & outline**: Type any substring to filter installed fonts (e.g., `helneu` → Helvetica Neue, closest match first), navigate with `↑`/`↓`, confirm with Return/click, cancel with `Esc`/click outside. Under a Chinese system locale, fonts with Chinese names display Chinese on the left and English on the right (searchable by either). Hover the outline icon in tool options for the width (1–10 px) and color popup (opens below or above); editing either auto-enables the outline if “Plain text” was selected.
- **Numbering segments**: Changing “Next” does not alter placed markers and resets to 1 on your next screenshot. Deleting a marker renumbers only its contiguous segment if “Next” was changed mid-sequence.
- **Smart redact behavior**: Click a missed line to cover it or drag a rectangle manually. Covered regions behave like regular rectangles (move, resize, delete); one undo removes all auto-generated regions.
- **Pixelate OCR safety**: After releasing the mouse over text, local OCR runs (~0.1–0.2 s, longer for large areas) and assigns randomized shades keeping only background/text colors, independent of the original characters. Copy/save waits for completion. Non-text areas average original pixels. Very small or blurry text may be missed, so use Noise or Barcode for sensitive credentials.
- **Barcode background matching**: Stripe gaps interpolate from the surrounding area, blending seamlessly into solid colors and gradients (smooth average over patterns; white if covering the entire selection). Cannot use rounded corners or brush painting.

</details>

### Editing, Styles, and Undo

| Action | Trigger / Behavior |
|---|---|
| Select & move | Annotations auto-select after drawing; click any annotation to select (close/switch away from Pen first; select spotlights via their edge, or drag their bright area when Spotlight is active). Drag strokes (or anywhere inside filled shapes) to move. |
| Resize & rotate | Drag endpoints (arrow, line, highlighter) or corner/side handles (rectangle, ellipse, spotlight; hold `Shift` at corners for square/circle). Pen strokes have no handles and cannot be reshaped. Hover just outside a corner of a rectangle, ellipse, or spotlight (bent double-arrow cursor) and drag to rotate around its center. |
| Change style & color | Tool options open below the toolbar (selecting an annotation switches options to match). Applies to the selected annotation and subsequent ones (click empty space first to affect only new ones). Filled shapes have no line width. Click the color wheel for custom colors (`#d84a2e` or `216, 74, 46` + Return) and “Recent” swatches. |
| Adjust width / size / dimming | Drag the slider, or scroll vertically (wheel / two-finger trackpad) with a tool open — up increases, down decreases (affects width, font/number size, or spotlight dimming; no-op for filled shapes). After dragging or scrolling, press `↑`/`→` (+1) or `↓`/`←` (−1) to fine-tune; clicking the canvas or closing the tool restores arrows to cursor nudging. |
| Delete | Select annotation and press `delete`. |
| Undo / redo | Toolbar buttons or `Cmd+Z` / `Cmd+Shift+Z`. Covers drawing, moving, resizing, rotating, styling, and deleting. |

<details>
<summary>Persisted defaults, color palette, cursor indicators, and undo granularity</summary>

- **Persisted settings**: Stasis remembers each tool's color, width, style, and corner radius, text font/size/outline, spotlight dimming, and the last 8 custom colors (shared across tools and text outline).
- **Initial defaults**: Arrow, line, pen, rectangle, ellipse, and text default to `#e43c3b`; highlighter defaults to `#ffff00`. Preset palette: orange `#e77412`, green `#25a351`, blue `#2a76f1`, white `#ffffff`, black `#000000` (highlighter omits white and black). Text defaults to system font, 20 px, 2 px white outline.
- **Drawing cursors**: Arrow, line, pen, and highlighter show a crosshair with a center dot reflecting current width and color (translucent for highlighter), collapsing to four short ticks while drawing. Rectangles, ellipses, spotlights, and numbers show a cross centered on the start corner or number center.
- **Undo granularity**: Pen and mosaic brush strokes undo one stroke at a time. A single slider drag or continuous scroll counts as one step. While typing text, undo reverts text edits before earlier annotations. Drawing after an undo clears the redo stack. Selection changes are excluded; reselecting resets undo history.

</details>

### Scrolling Capture

1. Select an area, click the scrolling capture button or press `L`, and scroll up or down inside the selection. The side preview updates live with current pixel dimensions. Click “Horizontal” for left/right scrolling (resets from the current frame). If warned that you scrolled too fast, scroll back slightly and continue.
2. **Trim endpoints**: Drag the selection edge handles outward to capture adjacent content, or inward to trim excess. At a screen edge with no outward room, overscroll first and drag inward.
3. **Annotate**: Click any annotation tool (or click the scrolling capture button again) to stop scrolling and view the stitched image. Scroll or click/drag the preview to navigate; adjust tool width via slider and arrow keys only. Click the scrolling capture button again to resume scrolling — annotations remain anchored to their content.

### Delayed and Full-Screen Capture

- **Delayed capture**: Select an area, press `T`, pick 3, 5, 10, or 30 seconds (5 s initially; remembers last choice), and click “Start”. The button is hidden by default and can be added in [Toolbar](#toolbar). The overlay hides with a blue frame and countdown square so you can open menus or hover states. Pre-countdown annotations are not kept. Hover the countdown square and click the cross, or press `Esc` (intercepted exclusively by Stasis during countdown), to cancel.
- **Full-screen capture**: Assign a global shortcut to “Capture full screen” in [Shortcuts](#shortcuts) (unset by default). Pressing it pre-selects the display under the cursor — press Return to copy, or annotate/adjust first.

### Screenshot History

Copied, saved, and pinned screenshots (including scrolling captures) are archived automatically as flattened PNGs and persist across restarts.

- **Open**: Press `Ctrl+Opt+H` or click the menu bar icon → “Screenshot history…”. A horizontal strip opens at the top of the cursor's display (newest left, showing dimensions and timestamp; scroll horizontally).
- **Copy & paste**: Click an item to copy and dismiss without stealing focus from your active app (`Esc`, clicking outside, or `Ctrl+Opt+H` also closes it).
- **Keep open**: Click the upright pushpin at top-right to batch-copy multiple items (shows “Copied” and stays open across app switches; click again to unpin or click the adjacent close button; resets to off next time).
- **Item actions** (hover an item):

| Button | Action |
|---|---|
| Pin to screen | Pins the image to the center of the current screen ([Pinned Images](#pinned-images)). |
| Save as a file | Saves via dialog, or straight to disk when “Save directly, without a dialog” is enabled. |
| Delete from history | Deletes immediately without confirmation. |

- **Retention & storage**: Defaults to 7 days / 100 items (configurable to 1–365 days and 1–500 items under “Settings… → Screenshots”; lowering deletes excess immediately). Disabling “Keep screenshots you copy, save, or pin” hides “Screenshot history…” from the menu while keeping existing items until expiry; click “Clear…” next to “Clear screenshot history” to purge immediately. Stored unencrypted at `~/Library/Application Support/Stasis/History` — clear history before uninstalling Stasis if desired.

### Re-editing Past Screenshots

Press `,` during a screenshot to reopen the previous capture with its full screen, selection, and editable annotations intact (you can even expand the selection outside its original bounds). Press `.` to step forward back to the current screen without losing your current selection or annotations.

- Both keys work before selecting an area, and are customizable.
- Keeps the last 3 copied/saved/pinned captures by default (configurable 1–20 under “Settings… → Screenshots” → “Edit past screenshots”; lowering drops excess immediately).
- Full pre-redaction screens are stored as temporary files on disk (~56 MB per 5K display × display count; larger for scrolling captures) rather than RAM, and deleted on quit or restart (on Windows, abnormal exits clean up on next launch).

## Screen Recording and Trimming

Select an area and click the record button (or press `R`). The screen becomes live with a resizable blue frame and recording toolbar. Click “Start recording” or press Return (frame and menu bar icon dot turn red). You can interact normally inside or outside the frame and drag other windows into it; the frame and toolbar are excluded from the recording, while pinned images are included. Click the leftmost record button before starting to return to screenshot mode with your adjusted region and annotations intact (annotations are not recorded).

![Before recording starts, the window to record has a blue frame, and the recording toolbar is at its lower right](resources/screenshots/en/recording.webp)

| Option | Details |
|---|---|
| Selection / Full screen | Record the selected area or its entire display (single display only; not remembered across sessions). |
| MP4 | 30 fps, up to 3840×2160 (larger screens scaled down). Plays inline in chat apps like WeChat. |
| WebM | 30 fps, up to ~2560×1440. Often half the size of MP4; plays in Chrome, Edge, Firefox, IINA, VLC (not QuickTime). |
| GIF | 12 fps, no audio, up to ~1M pixels (e.g. 1364×768). Best for short clips. |
| System audio | Captures system output without extra permissions. |
| Microphone | Prompts on first use. Mixes with system audio — wear headphones to avoid speaker feedback. |
| Ripple / Dent | Mutually exclusive click effects rendered only in the recording (click again to disable). |
| Keystrokes | Renders pressed keys at bottom-left (e.g. `Cmd+C`). Requires Input Monitoring ([Show keystrokes in recordings](#show-keystrokes-in-recordings)). |

All options except Selection/Full screen are remembered.

- **During recording**: Drag the toolbar by its elapsed timer to move it on the same screen. Click “Pause” / “Resume” (blue frame & icon dot) to pause in place within the same file (video, audio, clicks, and keystrokes during pause are omitted).
- **Finish, copy, or discard**: Click “Done” to save and open the output folder, “Copy” to stop and copy a temporary file for direct pasting (cleaned by the OS after a few days), or the trash icon to discard (works while paused). Quitting or restarting mid-recording stops and saves first.
- **Output settings**: Saved to “Movies” by default as e.g. `Recording 2026-12-21 09.30.15.mp4`. Configure the folder and “Open the folder when a recording is saved” under “Settings… → Recordings” (prompts for another folder if unwritable, e.g. disconnected drive).

### Video Trimming

Supported for MP4, MOV, and M4V (WebM and GIF cannot be trimmed).

- **Open**: Click “Done and trim” while recording/paused (MP4 only), or click the menu bar icon → “Trim video…” anytime to drag/open a file or click “Open last recording”.
- **Edit timeline**: Drag start/end handles (0.01 s precision) to trim head/tail; drag across any middle segment and release to cut it out. Drag cut boundaries to adjust, click “Restore”, or press `Cmd+Z` to undo.
- **Preview & export**: Press `Space` to play, drag the playhead track below the waveform or click the timeline to seek, and press `←`/`→` to step one frame. “Save” re-encodes a new timestamped copy alongside the original (e.g. `Recording 2026-12-21 09.30.15 trimmed 20261221-093512.mp4`), leaving the original untouched and the window open for additional exports (~5 s per 1 min of 1080p on Apple M6).

## Pinned Images

Click the pushpin button, press `F`, or middle-click during capture to pin the selection (including annotations and scrolling captures) above all windows across desktops. Before selecting, `F` or middle-click pins the window or element currently framed. Multiple pins are supported and appear in subsequent normal screenshots. Cross-screen captures open on one display; images larger than the screen scale down initially.

![Two screenshots pinned above a document window, one of them being annotated](resources/screenshots/en/pins.webp)

- **Pin from clipboard (`Ctrl+Opt+V`)**: Pins the last copied screenshot at its original position (even if you copied text since; remembered until quit/restart), or pins an image / image file copied from another app at the cursor (clipboard image takes priority; multi-file selection pins the first image; animated images pin frame 1; rendered 1:1 physical pixels so drag edges to scale on Retina). Pressing `Ctrl+Opt+V` again does not duplicate an already-open pin until closed.

| Action | Trigger / Behavior |
|---|---|
| Move | Drag the image. |
| Resize | Scroll the wheel or swipe with two fingers on the trackpad to zoom around the pointer. Scroll up to zoom in and down to zoom out. Drag edges or corners to resize proportionally, or hold `Shift` while dragging to stretch freely. |
| Precision nudge / resize | Hold the image or an edge/corner and press `W`/`A`/`S`/`D` or arrow keys (1 px per press). |
| Opacity | Hold `Cmd` (`Ctrl` on Windows) and scroll with the wheel or two fingers to adjust opacity from 10% to 100%. The percentage at the top left disappears 2 seconds after scrolling stops. |
| Reset | Middle-click to restore zoom and opacity to 100% while keeping any aspect ratio set by dragging with `Shift`. |
| Copy / Save | Right-click → “Copy image” or “Save image…” (“Save image” with [direct save](#direct-save-and-file-formats)). Includes annotations; ignores proportional scaling and opacity, preserves `Shift`-stretched aspect. |
| Add to collage | Right-click → “Add to collage” (includes annotations; see [Image Collage](#image-collage)). |
| Flip / Rotate | Right-click → “Flip horizontally”, “Flip vertically”, “Rotate left 90°”, or “Rotate right 90°” (repeatable). |
| Annotate | Right-click → “Annotate” for the full annotation toolbar (ignores [Toolbar](#toolbar) customization) while other windows remain interactive. Finish via “Done annotating”, Return, or `Esc`. Re-editable anytime even after flipping, rotating, or resizing. |
| Close | Double-click the image, or right-click → “Close”. |

## Image Collage

Combine multiple images or [merge overlapping screenshots](#merging-overlapping-screenshots). Open via menu bar → “Image collage…”, or right-click a pinned image → “Add to collage” (appends if already open). Layout: image list (left), live preview canvas with pixel dimensions below (center), and settings (right).

![The image collage window, with the list of images on the left, three phone screenshots side by side in the middle, and the settings on the right](resources/screenshots/en/collage.webp)

| Action | Trigger / Behavior |
|---|---|
| Add images | Click “Add images…”, press `Cmd+V` (image or files), or drag files into the window (release on blue highlight). Unreadable files are reported while valid ones load. |
| Layout & alignment | Choose “Column”, “Row” (native sizes; align left/center/right or top/center/bottom), or “Free” (arbitrary positioning & overlap; lower in list = higher z-order). Switching from adjusted Free layout to Column/Row prompts before rearranging. |
| Reorder & remove | Drag rows in the list, or drag images directly on the canvas in Column/Row (preserves custom gaps; auto-scrolls near edges). Hover row `×` or select + `Delete` to remove. |
| Spacing | Set global spacing on the right, or drag an individual gap on the canvas to override it. Click “Set all to 10 px” (reflects current spacing) to unify. |
| Free move, resize & snap | In Free mode, drag to move and drag corners to resize (`Shift` stretches). “Snap” (on by default) aligns to edges/centers and to 0 / global spacing on gaps — zoom in or disable for tiny gaps. |
| Canvas size, margins & background | Enable “Fixed width” / “Fixed height” (up to 20000 px, e.g. 100×4000; scales proportionally without distortion). Margins are uniform unless “Same on all sides” is unchecked. Background supports transparent, white, black, or custom color (save transparent collages as PNG, WebP, or AVIF — JPG lacks alpha). |
| Zoom & undo | Canvas buttons, pinch, or `Cmd`+scroll (“Fit” / “1:1”, view only). Undo/redo via buttons or `Cmd+Z` / `Cmd+Shift+Z`. |
| Copy, save & close | “Copy image” (`Cmd+C`) or “Save image…” (`Cmd+S`), sharing screenshot format/folder and [direct save](#direct-save-and-file-formats). Closing (`Cmd+W`, close button, quit, or restart) prompts if unsaved or modified. |

### Merging Overlapping Screenshots

Add consecutive scrolling screenshots of the same page and Stasis automatically compares adjacent pairs. When overlap is detected, a top banner offers “Images 1 and 2 overlap and can be merged into one” — click “Merge” to deduplicate the overlap and chain through remaining images.

- Click “Not now” to dismiss; you can still click “Merge” between two items in the left list later.
- Works for vertical and horizontal scrolls in either order.
- Requires pixel-identical overlap (JPG or resized images may not match; see [Known Limitations](#known-limitations)).

## Configuration

Open settings from the menu bar icon → “Settings…” (or right-click the system tray icon on Windows).

### Shortcuts

Tool shortcuts toggle tools open/closed after selecting an area (also work when annotating pinned images). “Restore last selection”, “Include mouse pointer”, past-screenshot editing, “Pin to screen”, “Copy recognized text”, “Save”, and “Copy” work immediately upon starting capture; “Frame whole windows only” works before selecting. Hover any toolbar button to inspect its shortcut.

| Action | Default (macOS) | Scope |
|---|---|---|
| Take screenshot | `Ctrl+Opt+A` | Global |
| Capture full screen | Not set | Global |
| Pin copied image | `Ctrl+Opt+V` | Global |
| Screenshot history | `Ctrl+Opt+H` | Global |
| Restore last selection | `Space` | Before/after selection |
| Frame whole windows only | `Tab` | Before selection |
| Include mouse pointer | `` ` `` | Before/after selection |
| Back to previous / Forward to next screenshot | `,` / `.` | Before/after selection |
| Arrow, Line, Rectangle, Ellipse, Spotlight, Text, Number, Highlighter, Redact | `1` – `9` | After selection / pins |
| Pen | `0` | After selection / pins |
| Scrolling capture / Record screen / Delayed capture | `L` / `R` / `T` | After selection |
| Pin to screen / Copy recognized text | `F` / `O` | Before/after selection |
| Save / Copy | `Cmd+S` / `Cmd+C` | Before/after selection |

- **Remapping**: Open “Settings… → Shortcuts” (“Screenshots” or “Annotation” tab), click a field, and press the new shortcut (immediate; `Esc` cancels; click “Clear” to unbind).
- **Restoring defaults**: A changed row shows a circular arrow. Click it to restore just that shortcut; hover to see the default key. If the default key is already used elsewhere, Stasis explains why it can’t be restored. “Restore all defaults” at the top right restores every shortcut.
- **Constraints**: Global shortcuts require `Cmd`, `Ctrl`, `Opt`, or an F-key. Duplicate bindings are prevented. If an update adds a feature whose default key you already use, the new feature shows “Not set”. Adding `Shift` makes a separate shortcut, so `C` and `Shift+C` can be used independently. Fixed keys cannot be changed: `W`/`A`/`S`/`D`, arrow keys (also with `Shift`), `Esc`, Return, `delete`, `Cmd+Z`, and `Cmd+Shift+Z`.

### Toolbar

- **Move**: Drag the toolbar by its six-dot left handle or gaps between buttons anywhere on the same screen. Position persists across tool switches and selection edits, resetting on a new selection or capture. Works identically on pinned images (following the image when moved).
- **Customize (“Settings… → Toolbar”)**: Applies to the next capture. Click or drag items out of “On the toolbar” to remove (“Copy” and “Exit screenshot” can move but not be removed); click or drag from “More buttons” to add; drag to reorder (blue insertion line); add unlimited separators; click “Restore defaults” for an immediate reset. Removed buttons keep their shortcuts (e.g. `L` still displays scrolling controls while active).

### Direct Save and File Formats

Configure both under “Settings… → Screenshots”. Direct save options default to off and share one destination folder (“Pictures” by default; click “Change…” once either is enabled).

| Direct Save Option | Behavior |
|---|---|
| Save directly, without a dialog | Save button, `Cmd+S`, pinned “Save image”, and collage “Save image” write straight to the target folder. |
| Also save when copying | Copying a screenshot (button, `Cmd+C`, Return, or double-click) also writes a copy to disk. |

All saves close the overlay immediately and encode in the background (≤ ~2 s for 5K; Stasis finishes pending writes before quitting). Direct saves run silently and auto-append `(2)` on name collisions. Unwritable targets (e.g. unplugged drives) prompt for a fallback folder.

Choose “Default format” (default: PNG; overridable per save in the dialog):

| Format | Compression | Limits & Caveats |
|---|---|---|
| PNG | Lossless | Universal compatibility. |
| WebP | Lossless | Much smaller than PNG for text/flat colors. Switches to a faster encoder if encoding exceeds 2 s (e.g. photo-heavy 5K: photos ~10% larger, mixed >2× larger). Omits DPI metadata (Retina captures appear 2× in Preview). Max 16383×16383 px (longer captures fall back to PNG). |
| JPG | Lossy (slight) | Universal compatibility; larger than PNG on text-heavy screenshots. Max 65500×65500 px. |
| AVIF | Lossy (slight) | Smallest for photos; slight softening on small colored text; older apps may not open it. >16384 W or >8704 H fails in built-in Windows apps; >32768 px fails in browsers. |

### Smart Redact Rules

Add custom patterns in “Settings… → Smart redact” (one PCRE regular expression per row, active immediately alongside built-in rules). The initial example follows your UI language until edited (`Employee ID:\s*(\w+)` in English, `工号[:：]\s*(\w+)` in Chinese).

- **Literal & pattern syntax** (JS-like): `Alice|Bob` matches either name; `EMP-\d{6}` matches `EMP-` + 6 digits.
- **Capture groups**: Parentheses redact only the captured substring (e.g. `Employee ID:\s*(\w+)` covers only the ID). Use `(?:…)` for non-capturing groups.
- **Flags & delimiters**: Omit surrounding `/` and trailing flags like `i` or `g`. Case-insensitive by default — prepend `(?-i)` for case sensitivity.
- **Line scope & OCR tolerance**: Each line (and widely separated segments on the same line) is matched independently; rules cannot span lines. Invalid rules show an inline error and are skipped. Because OCR can confuse `O`/`0` or alter spaces, slightly looser patterns miss less.

### General and Updates

- **Language (“Settings… → General”)**: “Match system” (default) walks OS preferred languages and falls back to English (Traditional Chinese uses Simplified Chinese). Applies immediately to settings, menus, pin context menus, and subsequent filenames; reopen an open collage window to refresh. See [Translating](#translating).
- **Launch at login (“Settings… → General”)**: Off by default; launches silently to the menu bar. Syncs with “System Settings → General → Login Items & Extensions” (if disabled there, Stasis prompts with “Open system settings”).
- **About (“Settings… → About”)**: Displays version, GitHub repository link, license, and open-source software list.
- **Auto-updates (“Settings… → Updates”)**: Checks on startup, daily, and via “Check for updates”. Both options below are enabled by default:

| Option / Button | Behavior |
|---|---|
| Download updates automatically | Downloads new releases in the background once detected. Turning this off also disables auto-install. |
| Install updates automatically | Installs and restarts after 5 minutes idle (no active capture/recording, and no settings, collage, trim, history, or pinned windows open). |
| Restart to update | Shown when already downloaded (also reachable from menu bar → “Update to 0.2.0…” with release notes). Restarts immediately. |
| Update now | Shown when not yet downloaded, downloading, or after a failed update. Downloads if needed, then restarts. |

<details>
<summary>Update lifecycle, verification, and edge cases</summary>

- **Pre-install behavior**: Re-checks GitHub Releases before installing and jumps to any newer release (if offline, auto-update retries after a few minutes; manual update installs the already-found version). Active captures or recordings finish first; unsaved collages prompt (“Cancel” defers restart until closed).
- **State across updates**: Permissions, settings, and screenshot history are preserved. Like any restart, pinned images, editable past screenshots, and the last copied screenshot's pin position are cleared.
- **Security & requirements**: Downloads from [GitHub Releases](https://github.com/lainbo/stasis/releases) via system proxy settings. Only releases signed with the author's key are accepted. macOS also verifies that the code signature matches the running app. Failure reasons display in “Updates”; if an installed version leaves the old one running, auto-install pauses until you click “Update now”. Copies launched directly from a `.dmg` or without write permission to “Applications” (use an administrator account) cannot self-update.

</details>

### Appearance

Set “Match system” (default), “Light”, or “Dark” under “Appearance” in “Settings… → General”. Applies immediately to settings, alerts, toolbars, and menus.

“Screenshot toolbar” below it switches between “Island” (default) and “Classic”, with a sample toolbar shown below it. It sets the look of toolbars, their submenus, dropdown menus, and tooltips while capturing, annotating a pinned image, recording, and taking a scrolling capture, as well as the pinned image’s context menu. Island uses white or dark-gray rounded panels with a shadow, a blue button with a white icon for the selected tool, and a labeled “Copy” button; Classic is the earlier look.

Toolbar and tool options (light left, dark right):

![The toolbar in light and dark, with the options for arrow, rectangle, text, highlighter, redact, and spotlight](resources/screenshots/en/menus.webp)

Settings window (“Toolbar” in light, “Shortcuts” in dark):

![The settings window in light and dark](resources/screenshots/en/settings.webp)

### Backup

Back up your settings under “Settings… → Backup” and restore them on a new computer or after reinstalling. A backup contains only settings: the shortcuts, toolbar, appearance, saving options, smart redact rules, and annotation tool styles you’ve changed. It doesn’t include screenshot history, recordings, launch at login, or the server address and password.

- **To a file**: Click “Export…” to save a `.json` file, and “Import…” to restore it.
- **To WebDAV**: Enter the WebDAV address, username, and password of your cloud storage or NAS, then click “Connect”. Stasis creates a `Stasis` folder at that address with a single `stasis-settings.json` inside. Each click on “Back up now” replaces the previous backup. Click “Restore…” to use the settings on the server.
- **Password**: Stored in the macOS Keychain (Credential Manager on Windows) and deleted when you click “Disconnect”. On macOS, servers on the internet must use `https://`; servers on your local network can use `http://`.
- **Restoring**: All current settings are replaced immediately. This can’t be undone. Settings that aren’t in the backup return to their defaults. If the backup comes from another version, only settings that exist in your version are restored; removed settings and options are skipped, as are save folders that don’t exist on this computer.
- **Mac and Windows**: The same backup works on both. Shortcuts are kept as a separate set for each system, so backing up on a Mac doesn’t change the Windows set, and the other way around. The first time you restore on a system that hasn’t been backed up yet, global shortcuts stay as they are, and shortcuts used while capturing come from the other system. Those that use the Mac Control key or the Windows logo key, or that match a global shortcut already set on this computer, return to their defaults. The folders for saving screenshots and recordings are also kept per system and stay as they are when you restore on a system that hasn’t been backed up yet.

## Windows Differences

| Area | Windows Behavior |
|---|---|
| Shortcuts | `Ctrl` replaces `Cmd` (`Ctrl+C`, `Ctrl+S`). Redo: `Ctrl+Y` or `Ctrl+Shift+Z`. Global defaults: `Ctrl+Alt+A` (capture), `Ctrl+Alt+V` (pin clipboard), `Ctrl+Alt+H` (history). |
| System tray | Left-click takes a screenshot; right-click opens the menu (check `^` overflow if hidden). |
| Permissions | Capture, recording, UI element detection, and keystrokes work out of the box; only Microphone requires Windows desktop app permission. |
| Elevated apps | Element detection falls back to whole windows for administrator apps; keystroke overlay does not capture keys while an elevated window has focus. |
| Multi-monitor | Cross-screen selection requires identical display scaling; mixed scales confine selection to the starting display. Restoring a selection from another display requires deleting annotations first. |
| Scrolling capture | Middle and right clicks are not passed through to the underlying window. |
| Recording | Saves to “Videos” by default. Keystroke overlay includes characters typed into password fields. |
| Screenshot history | Stored in `%LOCALAPPDATA%\Stasis\History`. No blurred-glass backdrop prior to Windows 11 22H2. |
| AVIF | Max 8704×8704 px; longer captures fall back to PNG if AVIF is the default. |
| Updates | Quits silently during install and relaunches when done. Installer has no Windows code signature; its checksum comes from the signed release information and is checked again right before installing. Requires an installer-based installation to self-update. |

## Known Limitations

<details>
<summary>View all 20 known limitations (grouped by module)</summary>

**Capture & Selection**
- UI element detection relies on accessibility data reported by each app; apps reporting nothing (or busy >0.25 s) fall back to whole-window frames.
- Detecting web-page elements keeps browser accessibility active (slightly higher memory) until the browser quits.
- Scrolling capture and recording are single-display only; both buttons stay disabled while a selection spans screens.
- If another app hid the cursor at capture time, `` ` `` has no pointer to show (cursors hidden only while typing work fine).
- Once a scrolling capture stops, selection cannot be resized until you click the scrolling capture button to resume scrolling.
- Active scrollbars and playing videos appear in scrolling captures; completely blank or uniform-row areas cannot track scroll distance.
- On macOS, middle/right clicks during scrolling capture pass through to the app below (middle-click may open links; right-click menus close immediately, though terminals configured for right-click paste still paste).
- Pinned images are excluded from scrolling captures so they do not obscure scrolling content.
- Re-editing a past scrolling capture cannot resume scrolling; past captures whose display was disconnected or changed position/resolution are skipped.

**OCR, Redaction & Text**
- OCR joins text on the same line with spaces — select multi-column layouts one column at a time. New captures wait until OCR finishes (several seconds for very long images).
- Smart redact can miss items or over-redact — review before sharing. It does not detect faces or names (add custom rules for names).
- Standalone “1” or “一”, very tight identically aligned short lines, and vertical or slanted text may not be recognized.
- Text annotations cannot be rotated; text taller than the selection clips at the bottom edge until the selection expands.

**Recording, Pins & Collage**
- You cannot take a screenshot while recording; stop recording first.
- Full-screen video playback may drop WebM below 30 fps — use MP4 instead.
- Pinned images are not persisted across quit or restart.
- Collages are not saved as project files after closing the collage window.
- Collage overlap merging requires pixel-identical overlap and matching widths (vertical) or heights (horizontal); JPG or resized images may not be detected.

**Shortcuts**
- Global shortcuts bind by ANSI key position; non-ANSI layouts may trigger on a different physical key than displayed.
- macOS usually does not report global shortcut conflicts with other apps or the system — if a shortcut does nothing or triggers another app, pick another.

</details>

## Building from Source

**Requirements (macOS)**: Apple Silicon Mac (macOS 15.2+), Xcode Command Line Tools 26+ (`xcode-select --install`; full Xcode not required), and Homebrew.

Install dependencies (`cmake`, `ninja`, `qtbase`, `qtimageformats`, `qtsvg`):

```bash
brew bundle
```

Create a persistent local code-signing certificate (one-time setup):

```bash
./scripts/create-local-signing-identity.sh
```

Build and run all checks (lint, E2E UI tests, coverage):

```bash
cmake --workflow --preset debug
```

Launch:

```bash
open build/debug/Stasis.app
```

<details>
<summary>First-build downloads and test suite details</summary>

- **Verified downloads on first build**: PaddleOCR models from Hugging Face (31 MB), ONNX Runtime from GitHub (33 MB), plus source builds of SVT-AV1 and libwebm (WebM recording), ZXing-C++ (QR codes), libwebp (WebP), libavif (AVIF), and mldsa-native (update signatures).
- **Automated checks**: `scripts/lint.py` (code conventions), `tests/e2e` (headless UI E2E tests including per-language text overflow checks — leaves your screen, clipboard, and settings untouched), and `tests/coverage.py` (UI code coverage).

</details>

### Packaging Installers

**macOS**:

```bash
./scripts/package.sh
```

Produces a self-contained `build/Stasis-<version>.dmg` (no Homebrew needed on target Apple Silicon macOS 15.2+ machines; first run downloads official Qt, 32 MB). Run `cmake --workflow --preset debug` beforehand — this script skips tests.

**Windows**: Build on Windows with Visual Studio 2022 Build Tools (“Desktop development with C++”), CMake, Ninja, PowerShell 7, and official Qt 6.12.1 (MSVC 2022 64-bit + Qt Image Formats). From “x64 Native Tools Command Prompt for VS 2022” in the repo root (adjusting the Qt path):

```bat
set CMAKE_PREFIX_PATH=C:\Qt\6.12.1\msvc2022_64
pwsh scripts\package.ps1
```

Produces `build\Stasis-<version>-Setup.exe` for 64-bit Windows 10 (2004+) and Windows 11 (first run downloads Inno Setup, 14 MB).

### Signing and macOS Permissions

macOS binds “Screen & System Audio Recording” to an app's code signature. Local builds sign with the “Stasis Local Development” keychain certificate so permissions survive rebuilds. If the certificate is missing or the login keychain is inaccessible (e.g. inside an AI coding tool sandbox), the build aborts without modifying existing `Stasis.app` — build from a host terminal instead.

For test-only builds without keeping `Stasis.app` permissions, use an ad hoc signature in a separate build directory:

```bash
cmake --preset debug -B build/adhoc -DSTASIS_CODESIGN_IDENTITY=-
```

On first capture, click “Open system settings”, enable Stasis under “Privacy & Security → Screen & System Audio Recording”, and reopen when prompted. The steps appear next to System Settings, as they do for the two permissions below. To reset and retest the flow:

```bash
tccutil reset ScreenCapture com.stasis.Stasis
```

#### Detect Elements in Windows

Whole-window detection uses only Screen Recording permission. For buttons, text, and images inside windows, click the menu bar icon → “Allow detecting buttons and images in windows…” (hidden once granted), which opens the matching permission page:

- **macOS 27.3+**: Click “+” under “Privacy & Security → System & App Protection Override” to add Stasis, then click “Override System Protections” and confirm each item to detect elements in every app. macOS grants Stasis full-Mac control as a result.
- **Earlier macOS**: Enable Stasis under “Privacy & Security” → “Accessibility” (named “Device Control and Data Access” on macOS 27.0–27.2).

#### Show Keystrokes in Recordings

Enabling “Keystrokes” prompts on first use: click “Open system settings”, enable Stasis under “Privacy & Security → Input Monitoring”, and reopen when prompted. Stasis listens only while recording with the option enabled and renders keys solely in the video. macOS never reports keystrokes in password fields.

## Translating

No coding required. UI strings live in `translations/` as one JSON file per language, using `translations/en.json` as the reference:

1. Copy `translations/en.json` to `translations/<BCP-47>.json` (e.g. `fr.json`, `zh-Hant.json`), or edit an existing file.
2. Translate values only (never keys). Set `language.name` to the native language name (e.g. `Français`) shown in Settings.
3. Preserve placeholders (`%1`, `%2`, …); you may reorder them in the sentence.
4. Delete untranslated lines (they fall back to English), keeping `language.name`.
5. Run `cmake --workflow --preset debug` ([Building from Source](#building-from-source)) to validate JSON syntax, keys, placeholders, and per-language UI fit (shorten strings if clipped). Preview via `open build/debug/Stasis.app` → “Settings… → General”.
6. Open a pull request (mention if you could not run local checks).

**Translating the README**: Copy `README.md` to `README.<tag>.md`, add its link to the top line of every README, and keep identical heading levels, code blocks, and image order (English screenshots are fine initially). Update `settings.about.openSource.file` in your JSON file to your license anchor (e.g. `README.fr.md#licence`), or delete that key if not translating the README.

## Troubleshooting

- **Crash reports**: `~/Library/Logs/DiagnosticReports/Stasis-*`.
- **Qt logs & warnings**: Run `build/debug/Stasis.app/Contents/MacOS/Stasis` directly from a terminal.
- **Global shortcut conflicts**: Stasis lists failed bindings on startup with “Open Stasis settings” to rebind them; menu bar capture remains available.

## License

Released under the [MIT License](LICENSE). Third-party components:

| Component | Purpose | License |
|---|---|---|
| Qt 6 (dynamically linked) | Application framework & UI | LGPLv3 |
| [PaddleOCR](https://github.com/PaddlePaddle/PaddleOCR) (PP-OCRv6) | Offline OCR models | Apache-2.0 |
| [ONNX Runtime](https://github.com/microsoft/onnxruntime) | OCR model inference | MIT |
| [SVT-AV1](https://gitlab.com/AOMediaCodec/SVT-AV1) | WebM & AVIF encoding | BSD-3-Clause-Clear |
| [libwebm](https://github.com/webmproject/libwebm) | WebM muxing | BSD-3-Clause |
| [Opus](https://opus-codec.org) | WebM audio encoding (Windows) | BSD-3-Clause |
| [ZXing-C++](https://github.com/zxing-cpp/zxing-cpp) | Local QR code decoding | Apache-2.0 |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | WebP encoding | BSD-3-Clause |
| [libavif](https://github.com/AOMediaCodec/libavif) | AVIF encoding (with SVT-AV1) | BSD-2-Clause |
| [mldsa-native](https://github.com/pq-code-package/mldsa-native) | Update signature verification | MIT |
