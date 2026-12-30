# Getting started with Glide on Omarchy

Glide listens to English speech and shows short replies in purple bubbles over your desktop. It uses your default microphone and can guide you or operate apps with your existing Omarchy shortcuts.

![Live reply and clear button](docs/live.png)

**Check your sharing preferences before starting.** A fresh install uses **Control** and **Display**. Starting Live authorizes screenshots of the focused display and automatic clicks, typing and app shortcuts. Other people or background audio can trigger actions. For a first conversation, choose **Chat** in settings to keep the screen private and disable desktop actions.

## 1. Install

Use a current x86-64 Omarchy desktop with Hyprland's Lua configuration and a compatible Codex CLI signed in with ChatGPT. Glide uses GPT-6.1 Terra Fast for Live by default. Other Live choices are GPT-6.2 Sol Fast, GPT-6.3 Astra Fast and standard Astra. The optional command bar uses standard Astra. Check your account with `codex login status`. If needed, run `codex login` and choose ChatGPT. Your plan must have access to the model.

Download [Glide 0.9.0](https://github.com/omob2022-commits/Glide/releases/download/v0.9.0/glide-0.9.0.tar.gz) and extract it, or clone the release.

```sh
git clone --branch v0.9.0 --depth 1 https://github.com/omob2022-commits/Glide.git
cd Glide
```


Run the following from the extracted or cloned source directory. These Arch package names match the tested installation. Skip packages you already have. The speech library needs the streaming Silero functions available in whisper-cpp 1.9.5.

```sh
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-svg qt6-wayland \
  layer-shell-qt wayland libxkbcommon grim wtype pipewire-audio wireplumber xdg-utils whisper-cpp ggml curl tar bzip2
bin/install
glide --version
```

The installer downloads the local CPU speech runtime and models, runs the offline tests and installs the app and launcher under `~/.local`. Allow roughly 650 MiB of downloads on a fresh installation and 2 GiB of free space during installation. The primary English model is NVIDIA Parakeet. For a second check on ambiguous close commands, Glide reuses Whisper base.en from `~/.local/share/voxtype/models` if present. Otherwise it downloads its own copy. No Voxtype service, NVIDIA GPU or separate speech account is needed. Make sure `~/.local/bin` and `codex` are on the desktop session's PATH. You can open Glide from **Super + Space** by searching for **Glide**.

### Getting faster replies

For a faster first request, run `glide --warm` before your session. Glide loads the speech model in the background. The microphone stays off and the desktop remains private until you start Live. Speech weights stay in memory until `glide --quit`.

Press **Super + Shift + G** during Live to choose **Live model** and check usage. Start with **Terra Fast**. Fast options request priority processing through your existing login and can spend your allowance faster. Sol Fast uses Low reasoning through Codex and counts toward your allowance. Try **Astra** if priority access is unavailable. Changing models keeps recent conversation text.

![Live controls with Terra Fast, Normal speech pause and automatic hiding selected](docs/live-controls.png)

The controls show elapsed minutes, the percentage of your shared five-hour allowance used since the session began and the percentage remaining. The figures refresh when you open controls and can lag. For a one-hour session from a full allowance, check after ten minutes. Around 16% used or less is on pace if activity stays similar. Other sessions count too. Direct commands skip the model. **Chat** skips image uploads. The command bar's pacing controls apply only to that bar.

## 2. Set up global shortcuts

Run `omarchy menu keybindings --print` first. **Super + Shift + G may already launch an app.** If a key is taken, pick a different combination or move the previous app to a free key first. To intentionally replace an Omarchy default, use `o.rebind` on that line. Keep the descriptions as shown so Glide can display your keys.

Back up `~/.config/hypr/bindings.lua` and add these lines once. When upgrading, edit the existing Glide lines instead of appending duplicates.

```lua
o.bind("SUPER + SHIFT + Z", "Glide: start or end live session", "glide --voice")
o.bind("SUPER + SHIFT + G", "Glide: show or interrupt", "glide --toggle")
o.bind("SUPER + ALT + ESCAPE", "Glide: stop and hide", "glide --stop")
```

Run `hyprctl reload` and then `hyprctl configerrors`. The second command should print no errors. Verify the three entries with `omarchy menu keybindings --print | grep Glide`. The installer leaves your key assignments untouched.

## 3. Try a conversation

1. Press **Super + Shift + G**. Open settings with **Ctrl + ,** or the sliders icon. Select **Chat** for text-only reasoning, **Guide** for on-screen help or **Control** for automatic actions.
2. Press **Super + Shift + Z** once. Ask “Name two planets”, then “Which one is bigger?” No button press is needed between questions. A pause ends each utterance. Speaking again interrupts a pending response.
3. **Say “clear text on screen”** or click **Clear text**. Both bubbles disappear and the conversation remains available. “Clear text” works too. This is a built-in local command. You can also run `glide --clear` or bind it to an unused key. It never sends a delete or backspace key to your app.
4. During Live, **Super + Shift + G** opens the controls and pauses capture. Adjust text size, top or bottom placement, transcript visibility, mode and sharing, or type a follow-up and press Enter. Hover over controls for hints. Choose **Resume** to return to the desktop.
5. **Super + Alt + Esc** stops capture and pending work immediately. **Super + Shift + Z** also ends Live. Actions already sent cannot be undone by stopping.

| Say this | Effect |
| --- | --- |
| “Clear text on screen” | Hide the text and keep listening |
| “Show me your last reply” | Redisplay the most recent saved reply without repeating any action |
| “Stop” | Cancel the current turn |
| “Mute” | Turn off the microphone until you unmute it from controls |
| “Pause sharing” | Continue in text-only mode and clear the current conversation context |
| “Resume sharing” | Restore the configured sharing mode |
| “End session” | Stop Live and discard the session context |

### Follow up without starting over

| After saying | Try saying |
| --- | --- |
| “Scroll down” then “zoom in” | “Keep scrolling twice” or “reverse the zoom” |
| “Next tab” | “Another three” or “previous one” |
| “Scroll up” | “Go much further” or “just a bit more” |
| “Click the middle button” | “Click the one below that” |
| “Explain these options” | “Explain the second one” or “make that shorter” |

In Control, Glide remembers the last direction per navigation activity for up to a minute. Named follow-ups check the original window. A fresh visual request can include those direction labels and the position of a click or point from the past 30 seconds in the same window and geometry. The model uses the latest view to locate a relative target. Moving content or changing tabs can make an old position ambiguous.

For a reply revision, Glide sends the current request and the earlier question and answer through text chat. This step cannot operate the desktop. Use **Recent → Forget** to clear these references. Ending Live or changing the sharing scope also clears them.

### Fix a request or recover a reply

Press **Super + Shift + G** while Live is running. This pauses capture and interrupts pending work. In the text field, press **↑** to recall your last request. Keep pressing **↑** for older requests or **↓** to return to your draft. Edit the words, check which app is focused, then press **Enter** to send. The correction is a new request. It cannot reverse an input already sent.

**Recent** or **Ctrl + H** opens the last 12 eligible exchanges. **Edit** loads a request into the text field. **Copy** puts the full reply on the system clipboard. **Forget** clears this list, conversation memory and the repeatable action while leaving Live open. The list lives in memory. Switching sharing scope or Live mode, pausing or resuming sharing, or ending the session clears it. Local typing, find and search commands are omitted. Clipboard history is managed separately by your desktop.

![Recent requests with Edit and Copy buttons](docs/recent.png)

### Tune the microphone and bubbles

| Setting | When to use it |
| --- | --- |
| **Speech pause → Quick** | You give short commands and want Glide to act sooner. Pauses can split a sentence. |
| **Normal** | The default balances short commands and conversational pauses. |
| **Patient** | Glide cuts you off before you finish. It waits for about 0.9 seconds of detected silence. |
| **Hide replies → Auto** | Routine confirmations hide after four seconds. Other finished replies stay for 12–45 seconds depending on length. |
| **8 s** | Hide finished replies after eight seconds. |
| **Manual** | Keep the last reply until you speak again or clear it. |

### Browser and video commands

In **Live Control**, focus the browser and try these phrases. They work by voice or from the Live controls. Glide sends the shortcut immediately after recognition, without asking the model to choose an action. It still checks the active window. To interrupt, start talking or use **Super + Alt + Esc**.

| Say this | What Glide sends |
| --- | --- |
| “Open TikTok” | Your named Omarchy launcher, if configured |
| “Scroll for me” or “swipe down” | Scroll down in the focused window. In the TikTok web app this advances one video with Down. |
| “Scroll up a little” | One wheel step up, or Up in the TikTok web app |
| “Next video” or “previous video” | Down or Up, including in a normal browser tab |
| “Close this tab” | Ctrl + W in a recognized browser |
| “Close two tabs” | Ctrl + W twice, starting with the current tab. Counts from two through five work. |
| “Reopen the last tab” | Ctrl + Shift + T |
| “Open a new tab”, “next tab” or “previous tab” | Ctrl + T, Ctrl + Tab or Ctrl + Shift + Tab |
| “Go back” or “go forward” | Alt + Left or Alt + Right |
| “Close all tabs in this window” | Ctrl + Shift + W, closing the entire focused browser window |
| “Close this window” | Your Omarchy close-window shortcut |

**Closing the last tab can close the window.** With a count, Glide stops if focus leaves the original window. Recovery depends on the browser. An app may intercept shortcuts or ask about unsaved work. Glide does not dismiss those prompts. For scrollable panels, leave the pointer over the panel you want to scroll. If the pointer is outside the app, Glide moves it to the center.

A playing video does not stop a scroll. A switch to another window still stops pending input. In **Guide**, **Chat** or with sharing paused, Glide will not operate the desktop. Outside Live, the command bar keeps its own review settings.

### Repeating an action

Live Control accepts counts and timing by voice or in the Live controls. Try “Could you scroll down five times?” and then “Do that once every second for five seconds.” The second request sends five more scrolls, starting immediately. “Sent 3 of 5” means Glide dispatched three inputs. An app can ignore an input or react to it in its own way.

| Say this | Result |
| --- | --- |
| “Would you mind closing the tab for me?” | Close the active browser tab |
| “Shut this window down” | Use the focused window’s close binding |
| “Take me a little further down the page” | Scroll down a small amount |
| “Hit the down arrow five times” | Send five separate key presses |
| “Click here every 500 milliseconds for three seconds” | Send six clicks at the pointer |
| “Do that twice” | Repeat the last eligible input twice in the same window |

Glide remembers a repeatable action for up to a minute within the session. Keep the same window focused and the pointer still for clicks. Starting a new utterance, pausing sharing or opening controls cancels pending inputs. Press **Super + Alt + Esc** to end Live. A change of window or lock screen also stops a sequence.

Counts apply to a single operation. They work with scrolling, common navigation keys, clicks, zoom and volume steps. Glide accepts 1–100 repetitions with intervals of 0.1–60 seconds over at most ten minutes. Timing is approximate. Use an explicit count for closing up to five tabs. Glide never replays a close with “again” and won't close a series of windows.

After “scroll down,” try **“just a bit more”**, then **“no, the other way twice.”** Direction changes also work for tab navigation, zoom, arrow keys and volume steps. They cannot turn a click into another click.

Glide can ask the selected model to interpret unfamiliar phrasing using the latest request and app class. A correction like “we overshot it, back up a touch” can also include a label such as `scroll_down` from the same window. This request includes no screenshot or earlier transcript. If the task needs visual context, normal screen sharing applies. An uncertain target may need clarification.

### More immediate commands

| Try saying | Result |
| --- | --- |
| “Click here”, “double click here”, “right-click here” | Click at the pointer inside the active app, even through a bubble or **Clear text**. Keep the mouse still. |
| “Select all”, “copy”, “paste”, “save”, “undo that”, “redo” | Send the matching editing shortcut |
| “Type Hello there” | Type the recognized words into the focused field, including recognized punctuation. No Enter is added. |
| “Press Enter” or “press Escape” | Send that key immediately. Enter can submit a form or send a message. |
| “Zoom in”, “zoom out”, “reset zoom” | Change zoom using the app's shortcuts |
| “Find on this page settings” | Open browser Find and type the query |
| “Google Omarchy shortcuts”, “search YouTube for jazz” | Send that query to the named service via your default browser |
| “Swipe down twice”, “pause the video”, “resume the video” | Repeat a scroll or send Space to toggle playback. The player needs focus. |
| “Volume up”, “volume down”, “mute audio”, “unmute audio” | Adjust the default output with WirePlumber. “Mute” by itself still mutes Glide’s microphone. |

If a bubble covers a button, name the button as usual. Glide briefly hides its overlay to see and click the app underneath. You can still click **Clear text** yourself to hide the conversation.

For a visible target, try “put Hello in the title field”. Glide can now click and type in a single model decision. **Input sent** means the input was dispatched. Check the app for the result. Say **stop** to interrupt a sequence. Explicit typing, pasting and clicking take effect immediately, so check focus first.

## 4. Add your own spoken shortcuts

**Discovery is automatic.** The installer checks for an active Hyprland session. Glide reads the current user's active shortcuts when launched, when opening the shortcut list and before desktop requests. This includes Omarchy defaults, personal overrides and named custom bindings. Glide leaves your Hyprland files alone. The global shortcuts for opening Glide itself are set up separately in [step 2](#2-set-up-global-shortcuts).

Outside Live, open the command bar and press **F1**. Start typing an app name or keys like **Super Shift B**. Press Esc to return. No additional setup is needed for a recognized label.

![Searchable shortcuts using example bindings](docs/shortcut-list.png)

| Say or type | What Glide does |
| --- | --- |
| “What's my shortcut for terminal?” | Show the current keys without pressing them, including in Chat and Guide |
| “Open calculator” | Use this desktop's Calculator shortcut in Control |
| “Open Sparrow” | Match a custom label like Field Notes (Sparrow) |
| “Workspace two” | Use the registered shortcut for switching to workspace 2 |
| “Move this window to workspace three” | Use the corresponding move shortcut |
| “Focus left” | Focus the left window if the action is registered |
| “Run shortcut Theme menu” | Match a complete label in the list |
| “Press Super Shift B” | Send this combination if it appears among the usable shortcuts |

**Add another name** if a label is awkward to pronounce. Select **Add shortcut** on F1, or press **Ctrl + Shift + A** from the command bar.

![Shortcut editor with example bindings](docs/shortcuts.png)

1. Filter the list and select a shortcut. Check what it does first. Desktop bindings can run programs and system actions immediately.
2. Enter a unique spoken name, such as **maths** for Calculator, and press **Add**.
3. In Live Control, say “open maths”. You can also type it in the command bar.
4. To remove a spoken name, press **F1** and click the × next to it. The underlying Hyprland shortcut stays intact.

If a shortcut changes, the automatic entry follows the new mapping. Your extra spoken names are tied to both the old key and label. If either changes, remove the unavailable alias and add it again. An unchanged key and description may still run a different command after you edit your configuration.

**Manual** entries include mouse gestures, conflicting bindings, submaps, long presses, releases, unnamed keys and certain sensitive or destructive actions. Glide lists these for reference. It skips lid-switch events and combines the window-stacking helpers that Omarchy uses with Alt + Tab. If one action has several usable shortcuts, you can select a particular one when adding an alias. Names with ambiguous short forms need the full label. Speech recognition is English and keyboard replay uses a US physical layout.

To inspect your actual shortcuts from a terminal, use the commands below. Neither sends input, starts the microphone or asks the model.

```sh
glide --shortcuts
glide --resolve "open calculator"
```

If an app is missing, give it a named launcher in your own `bindings.lua`. For example, with an unused key and Obsidian installed, you could use the following line.

```lua
o.bind("SUPER + SHIFT + J", "Daily journal", { launch = "obsidian" })
```

After Hyprland reloads, reopen **F1** or try “open daily journal” directly. Glide uses the active bindings reported by `hyprctl -j binds`. It never evaluates the commands behind those shortcuts itself.

## 5. Preferences and privacy

Settings are local to your account in `~/.config/glide/glide.conf`. New installations start with the following preferences. Existing saved values take priority.

| Setting | Default |
| --- | --- |
| Live model | Terra Fast, low reasoning effort |
| Live and sharing | Control, full focused display |
| Replies | Purple, medium text, top right, transcript visible |
| Command bar | Auto, voice commands run directly |
| Capture and pointer | 1024 px maximum image dimension, normal pointer speed |
| Command bar pacing | 105 minutes and 5% reserve. Live has no pacing target or task limit. |

Parakeet, Silero and the short-command Whisper check process microphone audio locally. The selected model receives transcripts, recent context, preferences and enabled screen images. Display sharing can include other windows and notifications. **Active window** narrows capture to the visible rectangle of the focused app, including anything covering it. In both modes the model can see content underneath Glide’s own bubbles. Use Chat or end Live before handling secrets. Speech recognition and automatic actions can make mistakes.

## Troubleshooting

- **No response to a shortcut?** Run `glide --toggle` or `glide --voice` from a terminal. If this works, check for duplicate bindings and verify the launcher path with `command -v glide`.
- **No speech detected?** Check the input meter, default PipeWire source and mute state with `wpctl status`. Run `bin/install` again if weights are missing.
- **Wrong words?** Keep the transcript visible and check the default microphone in PipeWire. Headphones help when nearby video audio reaches the mic. If a short “tab” is missed, try “close the current browser tab”. To cancel an unfinished turn, say “stop”.
- **No model response?** Check `codex login status`, network access and account limits. Local shortcuts and clearing text do not require a model decision.
- **Updating?** End Live, run `glide --quit`, then `bin/install`. Relaunch with your shortcut. To uninstall, remove the Glide bindings and the installed files listed in `build/install_manifest.txt`. Keep shared Whisper weights if another app uses them.
