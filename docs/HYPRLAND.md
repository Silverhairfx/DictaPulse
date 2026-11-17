# DictaPulse on Hyprland

DictaPulse detects the desktop at runtime. Under KDE Plasma it keeps using KGlobalAccel,
KStatusNotifierItem and KWin. Under Hyprland (and other wlroots-style Wayland
compositors) it uses the pieces below instead. Nothing is forked: both paths live in the
same binary.

## What you need

- `wtype` (virtual keyboard, used to type Unicode text, including Arabic)
- `wl-clipboard` (`wl-copy`, used when text has to go through the clipboard)
- `layer-shell-qt` (the listening overlay is a layer-shell surface)
- A StatusNotifierItem tray host (DankMaterialShell, waybar, KDE, ...) for the tray icon

## Key binds

Hyprland has no global-shortcut service of its own, so keys are bound by the compositor to
small commands that talk to the running instance over a per-user local socket
(`$XDG_RUNTIME_DIR/dictapulse/control.sock`):

| Command | Effect |
|---|---|
| `dictapulse --toggle` | start dictation, or stop and insert |
| `dictapulse --ptt-press` | start dictation (hold-to-talk, key down) |
| `dictapulse --ptt-release` | stop and insert (hold-to-talk, key up) |
| `dictapulse --cancel` | discard the current dictation |
| `dictapulse --status` | print the current state |
| `dictapulse --show` | open the settings window |
| `dictapulse --quit` | quit the running instance |

Example for a Lua configuration (tested on Hyprland 0.57):

```lua
local dp = os.getenv("HOME") .. "/.local/bin/dictapulse"
hl.bind("SUPER + CTRL + SHIFT + A", hl.dsp.exec_cmd(dp .. " --toggle"))
hl.bind("SUPER + Pause", hl.dsp.exec_cmd(dp .. " --ptt-press"))
hl.bind("SUPER + Pause", hl.dsp.exec_cmd(dp .. " --ptt-release"),
        { release = true, ignore_mods = true, non_consuming = true })
hl.bind("SUPER + CTRL + SHIFT + X", hl.dsp.exec_cmd(dp .. " --cancel"))
```

The same thing in hyprlang:

```ini
bind   = SUPER CTRL SHIFT, A, exec, dictapulse --toggle
bind   = SUPER, Pause, exec, dictapulse --ptt-press
bindrni = SUPER, Pause, exec, dictapulse --ptt-release
bind   = SUPER CTRL SHIFT, X, exec, dictapulse --cancel
```

The release bind ignores modifiers so that letting go of SUPER before the hold key still
ends the recording. Use a hold key that is not a text key (Pause, Scroll Lock, an F-key):
a release bind that ignores modifiers also matches the plain key, so on a letter it would
run `dictapulse --ptt-release` after every ordinary keystroke of that letter. A tap shorter
than a quarter of a second is treated as accidental and discarded.

On KDE the global shortcut only reports presses, so "hold while speaking" there behaves as
before (press again to stop); the hold-to-talk commands need a compositor that reports key
releases.

## Where the text goes

- When dictation starts, the focused window is recorded from Hyprland's IPC
  (`j/activewindow`: address, class, title).
- The window is identified by address, process id, process start time and class, because
  an address alone can be reused after a window closes. Anything that cannot be
  revalidated counts as a different window.
- When the text is ready it is typed in small pieces. Before every piece, and before Enter,
  the focused window is queried again and Hyprland's event stream (`.socket2.sock`) is
  drained. **If focus moved, nothing more is typed.** The text is put on the clipboard and a
  notification says "Focus changed, text copied". If the event stream cannot be opened the
  insertion is refused.
- Residual risk, stated plainly: keystrokes from a virtual keyboard are not addressed to a
  window, they go to whichever window has focus when they arrive. Focus can still change in
  the few milliseconds between the last check and one small piece reaching the compositor.
  That is why Enter is off by default and why pieces are short.
- A dictation is one operation from start to insertion. Cancelling it, or starting another,
  can never make an earlier transcript appear; a new dictation cannot start until the
  previous one has been inserted or dropped. The destination is the window captured when
  that dictation started.
- Text is typed through the virtual keyboard (`wtype`), which carries its own keymap, so
  Arabic and English come out correctly whatever keyboard layout is active.
- Line breaks are never typed as Enter. In a terminal they become spaces. In other
  applications multi-line text is pasted. DictaPulse presses Enter only when
  `output/pressEnterAfterInsert=true` is set in the settings file, and then only once,
  after a successful insertion into the original window.
- Paste (`output/mode=copy-paste`, or multi-line text in a GUI application) uses `ctrl+v`.
  The previous clipboard is put back after a successful paste, but only if nothing else was
  copied meanwhile. `wl-copy` offers one MIME type per selection, so a clipboard that held
  several formats is restored as its richest single one (an image, else plain text). The
  transcript stays on the clipboard only for `clipboard` mode, a focus refusal or a failure.
- Terminal emulators (recognised by window class or, for a custom class, by process name:
  kitty, foot, alacritty, wezterm, konsole, ghostty, ...) always get typed text instead of
  a paste. Their paste shortcut is `ctrl+shift+v`, but a virtual keyboard cannot apply
  Shift on Hyprland (the application sees a plain `v`), so the shortcut would silently do
  nothing.

Terminal emulators the built-in list does not know can be added with
`output/terminalClasses` (comma separated window classes).

## Microphone

The system default input is never changed. DictaPulse picks the first input whose id or
description contains an entry of `audio/preferredMicrophones` (comma separated,
case-insensitive, default `boya,by-cm3`), otherwise the system default. Monitor sources
(desktop audio) are never chosen automatically; if only monitors exist DictaPulse reports
that there is no microphone. Set `audio/inputDevice` to an exact device id to force one,
including a monitor.

## Models in place

Models already on disk can be used without copying them: add the directory to the
`models/extraDirs` setting (or `DICTAPULSE_MODEL_DIRS`, colon separated). A file named
`whisper-large-v3-q8_0.gguf` there appears as "Large v3 Q8 (multilingual, local file)".
Referenced models are read-only: DictaPulse only deletes files it downloaded itself into its
own models directory, and the list shows the others as "Referenced, read-only".

## API keys

Keys for remote cleanup are kept in the system keyring through QtKeychain, never in a
plaintext file. Without a keyring service, or in a build without QtKeychain, a key is used
for the current session only and the settings page says so.

## Testing without a microphone

Builds configured with `-DDICTAPULSE_ENABLE_TEST_HOOKS=ON` (never release builds) honour
`DICTAPULSE_TEST_AUDIO=/path/to/file.wav`, which replaces the microphone with a recorded
16-bit PCM WAV file (size and chunk lengths are validated), and
`DICTAPULSE_CONTROL_SOCKET=/path/to/sock`, which runs a second, isolated instance. `ctest`
covers the focus guard, paste chord selection, the Arabic text path,
the no-Enter default, the IPC parser and the control socket.
