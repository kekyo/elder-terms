# Configuring INI Files

To edit a saved connection, right-click it in the launcher and select "Edit in text editor".
See the [README](../../README.md#configuration-structure) for file locations and the relationship between defaults and connection settings.
This reference covers the settings introduced in the README.

## Inheritance

A theme is a group of settings shared by multiple connections.
Omitting a connection setting inherits the first defined value from the selected theme, connection defaults, or built-in defaults, in that order.
Application-wide settings belong in `global.ini`.
See the individual guides for settings specific to a connection, including icons, macros, and link rules.

![Settings showing values inherited from a theme and built-in defaults](../../images/configuration-structure.png)

An empty value and an omitted key can have different meanings. For example, `font_families=` explicitly selects the built-in font list.

## Named Themes

![Named theme editor and color preview](../../images/named-themes.png)

Themes are stored in `theme.ini` beside `global.ini`. Each has a reference ID and a display name. Renaming a theme in the editor keeps its ID.

```ini
; theme.ini
[theme.red]
name=Red theme

[theme.red.general]
exterior_background=#7A2222
background=#281818
```

Reference the ID, rather than the display name, in the connection INI:

```ini
[general]
theme=red
```

Put only the settings to share under `[theme.ID.original-section]`. Types and ranges match connection settings. Explicit connection values take precedence over the theme. Omitting a key inherits it; `false`, zero, empty strings, and color `none` remain explicit values where the setting allows them. An explicit value equal to its inherited value is still an independent override.

Connections save only the reference and their own overrides. Theme values are not expanded into connection INI files. Theme names must be nonblank and unique. IDs allow ASCII letters, digits, hyphens, and underscores. Duplicate IDs, unknown keys, and invalid values produce diagnostics. A missing file means an empty catalog; an unreadable or malformed file is never overwritten as an empty catalog.

With a startup INI, precedence is: built-in values → `global.ini` → selected theme → connection INI → startup INI → runtime Apply. Omitting `theme` from the startup INI keeps the connection's selection; `theme=` removes it. A connection with an unresolved reference cannot start. Correct its ID or use `theme=` to clear the reference.

See [Sharing Named Themes](../../README.md#sharing-named-themes) for editing, update timing, and partial-save behavior.

## The New Window Connection

Set the name of a saved terminal connection in the `[general]` section of `global.ini`.

```ini
[general]
new_window=Local terminal
```

Renaming the connection in the launcher updates this setting.
Deleting it or changing it to a file transfer connection clears the selection.
Without a selection, the terminal uses its default settings. Startup fails if the selected connection is missing, unreadable, or not a terminal connection.

## Windows and Notifications

```ini
[general]
auto_close=false
compact_mode=true
show_border=true
border_width=4
show_indicators=true
indicator_color=#3584E4
indicator_off_color=#808080
receive_effect=strong

[terminal]
visual_bell=disabled
```

| Key | Values |
| --- | --- |
| `auto_close` | `true` closes the window when a session ends normally; `false` keeps it open |
| `compact_mode` | `true` enables compact mode; built-in default: `false` |
| `show_border` | `true` shows borders; built-in default: `false` |
| `border_width` | 1–1000 pixels; built-in default: 4 |
| `show_indicators` | Show the connection, activity and serial signal lamps. Defaults to `true` |
| `indicator_color`, `indicator_off_color` | An RGB color in `#RRGGBB` format, or `default` for the original green and gray respectively |
| `receive_effect`, `visual_bell` | `disabled`, `weak`, `medium`, or `strong`; built-in default: `medium` |

Invalid indicator colors produce a warning and use a valid inherited value or the built-in default.
For `icon`, see [connection icon settings](connection-icons.md#ini-settings).

## Terminal Controls

```ini
[terminal]
accessibility_enabled=true
return_code=crlf
send_break_key=F12
scrollback_lines=20000
bell_sound=/home/user/.local/share/sounds/terminal-bell.oga
block_copy_trim_trailing_spaces=false
```

| Key | Values |
| --- | --- |
| `accessibility_enabled` | `true` exposes terminal text to screen readers; built-in default: `false` |
| `return_code` | `auto`, `cr`, `lf`, or `crlf` |
| `send_break_key` | The BREAK shortcut key combination; empty disables it |
| `scrollback_lines` | Number of history lines, from 1,000 to 1,000,000. Defaults to 1,000,000 |
| `scrollback_compression` | History storage format. Choose `none` for uncompressed rows, `packed` for custom compression (default), or `deflate` for DEFLATE level 1. Changes also apply to existing history |
| `docking_enabled` | `true` enables terminal docking (default). Set to `false` to exclude the window as both a docking source and a destination |
| `move_tab_up_key` | Move the selected tab up one position. Defaults to `ctrl+shift+Page_Up` |
| `move_tab_down_key` | Move the selected tab down one position. Defaults to `ctrl+shift+Page_Down` |
| `previous_tab_key` | Switch to the previous tab. Defaults to `ctrl+Page_Up` |
| `next_tab_key` | Switch to the next tab. Defaults to `ctrl+Page_Down` |
| `undock_key` | Detach the selected tab into a separate window. Defaults to `ctrl+shift+u` |
| `bell_sound` | `default` uses the desktop beep; a custom sound is an absolute path to an Ogg Vorbis or WAV (PCM) file |
| `block_copy_trim_trailing_spaces` | `false` preserves trailing spaces in block copies; built-in default: `true` |

Tab shortcuts follow the selected terminal's settings. Leave a value empty to disable an action, for example `next_tab_key=`. When the tab list is hidden, the terminal receives the keystrokes.

See [selection and copying](text-selection.md) for whitespace and clipboard behavior.

## Fonts and Character Width

```ini
[terminal]
font_size_dip=14.5
font_zoom_mode=preserve-window
padding_dip=4
grid_vertical_alignment=auto
ambiguous_width=wide
font_families=DejaVu Sans Mono;Noto Sans Mono CJK JP;Monospace;
```

Text size uses DIPs, based on 1/96 inch. The built-in default is 12 DIP.

`font_zoom_mode` selects what Ctrl+wheel and the zoom shortcuts preserve.

| Value | Behavior during zoom |
| --- | --- |
| `preserve-grid` | Keeps the row and column counts and resizes the window to fit the text. Built-in default |
| `preserve-window` | Keeps the window size and reports the new visible row and column counts to the connection |

Omit the key to inherit from the connection's selected theme or the global settings. Invalid values produce a warning and use a valid inherited value or the built-in default.
Applying the mode leaves the current text and window sizes unchanged; it takes effect on subsequent zoom input.
You can still edit the text size, rows, or columns directly and resize the window manually in either mode.
When the window size is constrained, such as when maximized or full screen, both modes fit the row and column counts to the actual display area.

In Terminal Appearance, Terminal padding sets the inset between each edge and the cells. It defaults to 2 device-independent pixels (DIPs).

Drag the edge of a normal window to resize it in whole-cell steps. After a zoom that keeps the window size, the next drag uses the new cell size. For example, at 2× display scale, a row with an odd height in physical pixels gives a two-row vertical step. Maximized, full-screen, and tiled windows use the size assigned by the desktop. [boxrig GTK3 window sizing](https://github.com/kekyo/boxrig/blob/0.20.0/include/boxrig/gtk3/terminal_widget.h#L263-L275)

Vertical grid alignment defaults to Auto (`auto`). Output starts at the top while it fits. On overflow, the last row aligns with the bottom edge. For example, if the terminal contains 24 rows of output and the available height is one pixel short of 24 rows, only the top pixel of the first row is clipped. Top (`top`) shows 23 complete rows from the top and leaves space below them. Both modes report 23 rows to the connection. Only complete columns are visible, with any extra width left on the right.

On Ubuntu 24.04 with GTK3 package `3.24.41-4ubuntu1.3` and Weston 13.0.0, a Wayland window can return to an earlier drag size when you release the mouse button. [boxrig terminal guide](https://github.com/kekyo/boxrig/blob/0.20.0/docs/en/boxrig_term.md#change-fonts-and-appearance)

For `ambiguous_width`, `narrow` means one column, `wide` means two, and `font` means font dependent. The built-in default is `narrow`.
Save and reopen the terminal after changing the width policy.
Invalid width values produce a warning and use a valid inherited value or the built-in default.

`font_families` is a semicolon-delimited list in priority order. Omit the key to inherit, or use `font_families=` to select `Noto Sans Mono`, then `Monospace`.
A connection's list replaces the entire inherited list.
Names are trimmed and must be non-empty and unique, with no commas or control characters.
Escape semicolons and backslashes inside names as `\;` and `\\`, following the [GLib KeyFile rules](https://docs.gtk.org/glib/struct.KeyFile.html).
Invalid lists produce a warning and use a valid inherited value or the built-in default.

## Background and Color Correction

This example combines a vertical cursor, a blurred background, a background image, and text contrast correction.

```ini
[terminal]
cursor_shape=bar
cursor_blink=false
background_mode=blur
background_opacity=40
cell_background_mode=opaque
background_tint_color=#203040
background_tint_opacity=20
background_image=/home/user/Pictures/terminal.png
background_image_opacity=70
background_image_fit=cover
color_filter=oklch
```

Opacity values range from 0 to 100%. Specify an absolute path to a PNG or JPEG image.
Both the file and decoded RGBA image are limited to 64 MiB, with each dimension limited to 16384 pixels.
Keep the image at the same path so it remains available on the next launch.
See the [README background settings](../../README.md#configuring-the-cursor-and-background) for transparency and blur requirements.

`cell_background_mode` controls transparency for backgrounds assigned to individual terminal cells.
The default, `transparent`, applies `background_opacity` to cell backgrounds as well.
`opaque` makes backgrounds specified with 16 colors, 256 colors, or RGB opaque. This includes explicit colors matching the default background, blank cells, and backgrounds left after erasing text.
The default background keeps its existing opacity. SGR 49, the escape sequence that restores the default background, also restores normal transparency.
For inverse text, the color moved into the background becomes opaque. Color correction is applied before displaying that color.

This setting works with background modes and images. Selection, cursor, and IME opacity retain their own settings.
An unset value inherits the connection defaults. Applying a change during a session also updates existing text and history.

`color_filter` accepts the following values. See the [README color filters](../../README.md#reversing-background-and-text-polarity) for how the modes look.

| Value | Correction |
| --- | --- |
| `none` | No correction |
| `oklch` | Improve visibility |
| `reverse-lightness` | Reverse lightness (A) |
| `reverse-contrast` | Reverse contrast ratio (B) |
| `reverse-roles` | Reverse text and background (C) |
| `reverse-cam16` | Reverse appearance (D) |
| `reverse-palette` | Reverse optimized palette (E) |

Color discrimination assistance can be combined with a color filter.

```ini
[terminal]
color_vision=deutan
color_vision_strength=60
color_filter=oklch
```

`color_vision` accepts `none`, `protan`, `deutan`, or `tritan`.
`color_vision_strength` ranges from 0 to 100; 0 disables assistance. The default strength when a profile is selected is 100.
See [terminal link actions](terminal-links.md) for link display settings.

## Local Startup Command

```ini
[local]
command_line=/bin/sh -lc 'exec tmux new-session -A -s elder-terms'
```

Commands run without a shell. Explicitly start a shell as in this example when you need pipes, redirection, or environment-variable expansion.
An empty value inherits the default. The built-in default uses `SHELL`, or `/bin/sh` if `SHELL` is unset or empty.

## Serial Connections

```ini
[serial]
device_match_mode=by-id
device=/dev/serial/by-id/usb-Example_Serial_Device_1234-if00
device_usb_serial=1234
carrier_detect=ignore
```

`device_match_mode` accepts `path`, `by-id`, or `by-path`; omitting it selects `by-id`.
`device_usb_serial` is supplementary information saved when the settings dialog can obtain a USB serial number.
If multiple candidates share that number, the connection waits.
Existing INI files with a device path but no `device_match_mode` continue to use that path.
`carrier_detect=ignore` selects "Ignore (do not monitor)" for the connection monitoring signal.

## Sending and Pasting Text

```ini
[transfer]
text_send_follow_return_code=true
text_send_bytes_per_second=2048
```

`text_send_bytes_per_second` sets the rate in encoded bytes per second for text file sends and pastes. The default is 2,048 B/s. A connection or an inherited setting can specify a different rate.

`true` converts newlines in text sends, pastes, and macro sends according to `return_code`; `auto` uses CR.
`false` preserves the original CR, LF, and CRLF sequences. The built-in default is `true`.

## Connection Types and Automation

See the guides for [FTP/FTPS](ftp-sftp.md), [HTTP](http.md), [WebDAV](webdav.md), [SMB](smb.md), [NFS](nfs.md), and [SSH proxy](ssh-proxy.md).
Examples of macros and custom link rules are in the [terminal links and macros guide](terminal-links.md).
