![Glide following a task on screen](docs/live.png)

# Glide 0.9

[Download v0.9.0](https://github.com/omob2022-commits/Glide/releases/tag/v0.9.0) · [Install Glide](GUIDE.md#1-install) · [Set up global keys](GUIDE.md#2-set-up-global-shortcuts) · [Add spoken shortcuts](GUIDE.md#4-add-your-own-spoken-shortcuts)

A voice-first desktop assistant for Omarchy and Hyprland. Press **Super + Shift + Z** once to start Live. Talk naturally in English and pause for a reply. Glide streams silent text above your work. Start talking again to interrupt. The purple reply and transcript float over the desktop. Only the **Clear text** button accepts clicks. Say **“clear text on screen”** to hide both bubbles locally while keeping your conversation. The shorter “clear text” and `glide --clear` work too.

**Starting Live authorizes the configured session.** The initial setting is **Control · Display**. This shares the focused display and allows automatic actions without review. Use **Super + Shift + G** before starting and open settings to select another mode. During Live, **Super + Shift + G** opens controls and pauses capture. Use it again to resume. **Super + Alt + Esc** stops everything and hides Glide. Toggling **Super + Shift + Z** also ends Live.

Glide can see and click controls under its own reply, transcript and **Clear text** button. Name the control or say **“click here”** with the pointer in place. Your own click on **Clear text** still hides the conversation.

## What’s new in 0.9

- Pick up a task after a detour. Try **“scroll down”**, **“zoom in”**, then **“keep scrolling twice”**. Glide keeps separate directions for each activity.
- Refer to a recent click or point with **“click the one below that”**. Glide asks the model to find it on the current screen.
- Say **“make that shorter”** or **“translate your answer into Hebrew”**. Glide can revise its last answer without uploading another screenshot, even after intervening local actions.

- Say **“a little more”**, **“no, the other way twice”** or **“we overshot it, back up a touch”** after navigating. Glide can use your last direction in the same window for up to a minute.
- To fix a misheard command, press **Super + Shift + G** and **↑**. Edit the words and press **Enter** to send. Use **Recent** or **Ctrl + H** to read or copy full replies.
- Choose a **Speech pause** to match your speaking pace. **Patient** gives you more time to finish a thought.
- Short confirmations disappear after four seconds by default. Say **“show your last reply”** to bring the latest saved reply back. Choose **Manual** under **Hide replies** to leave them visible.
- **Sol Fast** is available beside Terra Fast and Astra. [See the timing comparison](docs/live-checks.md#glide-09).

## Natural commands and repetition

In Live Control, try **“Would you mind closing the tab for me?”** or **“Take me a little further down the page.”** Glide handles common requests locally. For unfamiliar desktop phrasing, the selected model can identify the operation from the utterance and focused app class in a separate text request. A correction can also include a short direction label such as `scroll_down`. Requests that need the screen can still use visual assistance.

Say **“Scroll down five times”** or **“Do that once every second for five seconds.”** Glide schedules the inputs locally, shows progress and checks the target window each time. Start speaking to interrupt. See the [repeat controls and limits](GUIDE.md#repeating-an-action).

## Your desktop shortcuts

Glide reads the signed-in user's active Hyprland keybindings on startup, when you open **F1** and before handling a desktop request. The installer reports the number detected when a Hyprland session is available. There is no personal shortcut file to copy between machines.

Try **“what's my shortcut for terminal?”** in any Live mode. In Control, say **“open terminal”**, **“workspace two”**, **“focus left”** or **“run shortcut”** followed by the exact label in F1. You can also ask for a registered key combination such as **“press Super Shift B”**. These commands use the local shortcut index. Glide sends the physical key combination to Hyprland. Existing shortcuts can run commands or change desktop settings. Check the active label before using a shortcut.

The F1 list is searchable by label or keys. **Manual** marks entries that Glide can display but cannot safely replay as one keyboard shortcut. The [shortcut guide](GUIDE.md#4-add-your-own-spoken-shortcuts) explains aliases, limitations and diagnostics.

## Speed and usage

Live defaults to **Terra Fast**. Switch to **Sol Fast**, **Astra Fast** or **Astra** under **Live model** without ending the session. Fast requests use priority processing and may spend your allowance faster. The optional command bar still uses standard Astra. Open Live controls to see session minutes, the change in your account's five-hour usage and the percentage left. Other usage of the same account counts too.

Run `glide --warm` to load Parakeet quietly before starting Live. This leaves Glide in memory with no capture or model requests. Closing Live keeps the speech weights ready. Use `glide --quit` to release them.

[Timing tests](docs/live-checks.md) measured a median of 1.52 seconds for a visual decision, down from 3.43 seconds. Speech, desktop work and multiple actions add time. Direct commands like “zoom in”, “paste”, “click here” and “find on this page settings” skip model inference. “Search YouTube for jazz” opens an encoded search in your browser.

## Live controls

| Mode | What happens |
| --- | --- |
| Chat | Local speech recognition. Only text goes to Codex. No screen capture or desktop actions. |
| Guide | Adds images for screen guidance. Glide can follow visible progress and show the next hint. No automated input. |
| Control | Adds clicks, scrolling, typing and shortcuts. Try “open calculator” or “close this window” to use your Omarchy bindings locally. |

- Select **Active window** or **Display**. The window option follows focus across apps and tabs. It never falls back to a whole monitor. With no window, you can still talk and launch apps. Display includes everything visible on the focused monitor. Pointer actions stay within the focused app.
- Ask “how do I change this?” and follow the on-screen hint. When **Following** appears, Glide checks for a substantial visual change about twice a second and can send a fresh view for guidance. Background follow-ups cannot trigger desktop actions. Animated pages can cause extra requests. A small change can go unnoticed.
- Say “stop” to interrupt, “pause sharing” to continue with text alone, “resume sharing” to restore the selected view, “mute” to stop microphone input, or “end session” to exit. Use the controls to unmute, move the bubbles up or down, adjust reply text size and show or hide your transcript. You can also type a follow-up there. **Resume** closes controls. The command-line equivalents are `glide --interrupt`, `--pause-sharing`, `--mute`, `--voice`, `--toggle` and `--stop`.
- In Live there is no transcript submission, per-image approval, task step limit, pacing target or reserve gate. Actual account and service limits apply. Glide stops a stalled sequence and stays available. It cannot undo input already sent.
- The microphone uses the default PipeWire source. Select it in your desktop audio settings. The indicator shows input level. There is no wake word or speaker identification. Nearby speech and background audio can be mistaken for commands. Only enable Control when appropriate. Use Guide or Chat for sensitive work.

## Browser and video controls

In **Live Control**, say **“close this tab”**, **“reopen the last tab”**, **“scroll for me”**, **“swipe up”** or **“next video”**. These phrases take a local shortcut, so there is no wait for a model decision. The [command list](GUIDE.md#browser-and-video-commands) includes multi-tab commands and the distinction between tabs and windows. The optional command bar retains its review settings.

Live scrolling and common navigation keys work through changing frames. Glide still checks which window owns the action. A different window, lock screen or protected surface stops the input. For a model-directed click Glide checks the target area again, so video elsewhere can keep playing. “Click here” uses your current pointer. A model can click a field and type in one decision. “Input sent” confirms that Glide sent the requested input. Check the app for the result.

## What leaves the laptop

Silero and NVIDIA Parakeet run locally. Short, ambiguous close requests get a second local transcription with Whisper base.en. Live keeps short audio buffers, recent dialogue and screenshots in memory. It sends recognized text, recent conversation, custom instructions and, when enabled, scaled images and relevant desktop context to the selected model through the signed-in Codex app server. No microphone audio is sent. Glide ignores Hyprland command arguments. Only relevant launcher names from the shortcut index are included in visual requests. Recent conversation and images may also reveal shortcuts you just used. The Recent view holds up to 12 exchanges locally. Glide uses up to eight exchanges for model context and reuses temporary Codex threads for up to eight text turns or three visual decisions for the same target. A new thread can include recent text context. Direct search, type and find requests are excluded from that text history. Searches go to the named provider via your default browser, and a later screen image can still show the result. Ending Live clears the session state. Pausing sharing also clears that context.

A screen sample is prepared locally during a speech pause. The target is rechecked before upload. Glide briefly hides its bubbles and **Clear text** for screen captures and pointer actions. The model can see the app underneath them within the selected sharing area. Window images include overlapping pixels such as notifications. Some protected windows are filtered by title and class. This cannot detect every sensitive surface or malicious instruction. Model decisions can be wrong, and automatic clicks and keystrokes can change or submit data. Switch modes or stop before handling secrets. Session lock or display sleep ends Live. Codex and workspace data policies still apply.

## Optional command bar

Press **Super + Shift + G**, type **open calculator** and press Enter. To close the focused app, ask **close window** and approve with **Ctrl + Enter**. In Assist and Auto, these direct commands use your live Omarchy shortcuts without a model call. Press **F1 → Add shortcut** to give a trusted, named Omarchy binding a spoken name. You can also use **Ctrl + Shift + A**. A changed mapping is marked unavailable until you add it again.

For a visual task, focus the app, summon Glide and ask **Where is the search field?** Check the preview before choosing **Share for task**. A yellow circle marks proposed click locations. **Edit** interrupts and returns the request to the bar. You can revise it and resubmit with a new preview. Hide the bar with Esc when you're done so the underlying app gets the keyboard.

### Command bar shortcuts

| Shortcut | Result |
|---|---|
| Super + Shift + G | Show, hide, or interrupt to edit |
| Super + Shift + Z | Start or end Live |
| Super + Alt + Esc | Stop work and hide the bar |
| Enter | Submit text |
| Ctrl + Enter | Approve the visible request |
| Ctrl + M | Toggle voice in the bar |
| Ctrl + , | Settings |
| F1 or Ctrl + ? | Searchable keyboard help and discovered desktop shortcuts |
| Esc | Back, stop, or hide |
| Ctrl + W | Stop and hide from the focused bar |
| Ctrl + Q | Quit from the focused bar |

The bar is a Wayland layer. It keeps keyboard focus while editing, planning and reviewing. Only desktop actions that need input release it. Use the global stop shortcut while another app has focus. Stop cancels pending steps. Actions already sent cannot be undone by stopping.

Voice uses the same local English decoder as Live. Both modes keep audio in memory. Finish by pressing the shortcut again within 60 seconds. **Run directly** is the default. It submits automatically and can misinterpret speech. Choose **Review text** to edit the transcript first. If a voice command interrupts another task, it starts a new request.

### Command bar modes

- **Guide** answers or moves the pointer to show a location. It sends no clicks or keystrokes.
- **Assist** asks before clicks, typing, closing, and sensitive shortcuts. Navigation keys, scrolling, and app launches can happen automatically.
- **Auto** is the default. It can also click without review. Clicks can submit forms, grant permissions or change data. Only use it in a trusted, low-risk window while watching. Approve text and sensitive keys separately.

Glide can move, click, double-click, right-click, scroll, type a single line of up to 500 characters, and use a limited set of navigation or app shortcuts. It checks the foreground window and looks for visual changes before acting. Moving the pointer during planning or movement can stop it. Use the global stop shortcut for deliberate takeover. The desktop can change between checks. Review every action carefully, especially in editors and terminals.

### Command bar privacy and pacing

The interface, shortcut lookup, voice recognition and execution run locally. Visual reasoning uses your signed-in Codex app server with GPT-6.3 Astra Low. It requires a supported ChatGPT login, internet access, and a readable five-hour allowance. It checks that the server confirms a tool-free ephemeral thread before sending the image. No API key is needed. Glide doesn't replay the previous screenshot history or expose a shell to the model.

If Hyprland reports no focused app, Glide waits briefly for focus to return. If there is still no app, **Share once** offers a preview of the entire focused monitor. Review it before proceeding. This approval covers one image. Glide can answer, point, open an app by shortcut or propose a click to focus an app. Desktop clicks always need review. Typing, closing and app keystrokes require a focused window. If an app gains focus, Glide asks separately before sharing it.

For a focused app the preview is a scaled capture of **the visible rectangle of the active window**. Overlapping windows, notifications and other overlays there can be included. Approval covers updated views of the same window for the task, including tab changes. New windows require approval. Requests include text, preferences, app class, relevant named launchers and recent actions. Don't share secrets or sensitive windows. The protected-window check only recognizes some apps and titles. Codex and workspace privacy policies still apply.

Glide holds images in memory. Voice files live under the private session runtime directory and are removed after transcription or cancellation. The app stores preferences, including custom instructions in plain text, and pacing counters in `~/.config/glide/glide.conf`. It does not keep a task history on disk.

The command bar defaults to a **105 minute** pacing target and a **5%** reserve within the shared five-hour allowance. Choose 90, 105 or 120 minutes and a reserve of 5, 10 or 20 percent. Active time excludes idle and review. The estimate adapts to your remaining allowance and a moving average of input, cached and output tokens. It initially budgets 18,000 input equivalents per percentage point and weights cached input by 0.05 and output by 5. These are planning assumptions. Other Codex and ChatGPT usage, weekly limits, changing model rates and large outputs affect runtime. The reserve is checked before requesting a decision and can be overshot by a pending request. The token counter covers the running process. The active-time counter follows the five-hour reset. The app stops after 15 decisions per request, on repeated actions, or if it can't verify the allowance.

## Build and install

Requires x86-64 Linux, CMake, C++17, whisper.cpp 1.9.5 with libwhisper, ggml and a CPU backend, Qt 6 Quick/Controls, SVG and Wayland, layer-shell-qt, wayland-scanner and libxkbcommon. Runtime utilities are hyprctl (Lua version), grim, wtype, pw-record, stdbuf and codex. Direct searches use xdg-open and volume controls use wpctl. Installation needs curl, tar, bzip2 and sha256sum. The shortcuts use the US keyboard map. The launcher and shortcut environment must include `~/.local/bin` and Codex in PATH.

```sh
bin/install  # Check tools, fetch missing speech models, test and install locally
glide --help
```

The first build prepares [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx/releases/tag/v2.0.4) and its CPU runtime. The installer fetches the [sherpa-onnx INT8 export](https://k2-fsa.github.io/sherpa/onnx/pretrained_models/offline-transducer/nemo-transducer-models.html) of [NVIDIA Parakeet TDT 0.6B v2](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v2), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The model README stays beside the weights. Glide checks the pinned release hashes before extraction. For a cached installation, pass the matching local archives to `bin/speech runtime path/to/sdk.tar.bz2` and `bin/speech model path/to/model.tar.bz2`. Speech models and binaries are separate downloads from this source archive.

Check for conflicts with `omarchy menu keybindings --print` before adding [share/glide.lua](share/glide.lua) to `~/.config/hypr/bindings.lua`. Pick a free key if a combination is taken. See [the guide](GUIDE.md) for detailed instructions. Run `hyprctl reload` and `hyprctl configerrors`. No login service is required. After rebuilding, quit the old process with `glide --quit` before reopening.

## Verification
See [live measurements and remaining checks](docs/live-checks.md).

- `bin/test` runs offline Qt tests, including cancellation, shortcuts, policy, pacing, translations and the real QML window.
- `tests/headless/run` tests the overlay on a separate headless Sway desktop with fake Codex and Hyprland responses. It drives actual keyboard, capture, click, and stop controls with an isolated GTK target. Requires Sway, GTK4, Python GObject, grim and wtype. If the local model exists, it also exercises the speech pipeline using the system ALSA voice sample in place of microphone input.
- `cmake --build build --target glide_probe && ./build/glide_probe` uses a **real** allowance check and one billable-to-your-plan model decision on a generated image. It never captures the desktop or executes the response.
- `glide_focus_test` is an optional live Hyprland test. Quit Glide first, build this target explicitly, and run with the mock `codex` from the headless test directory on PATH (keep the real hyprctl). It exits at the local preview without approving it.
- `glide_input_test` is a separate opt-in developer tool that emits real keystrokes. It is excluded from builds and installation by default.

The optional tests below use prerecorded or synthetic speech. The online benchmarks use the signed-in plan. They use fixed questions or generated images and never capture your desktop.

```sh
cmake --build build --target glide_listen glide_dialog glide_speed
build/glide_speed --ten  # ten generated images, add --chat for text or --astra for standard Astra
PATH="$PWD/tests/audio:$PATH" build/glide_listen
PATH="$PWD/tests/audio:$PATH" build/glide_listen --online  # ten short text requests via Terra Fast
pip install --target build/test-voice --no-deps espeakng-loader==0.2.4
tests/audio/prepare-dialog  # generate test audio with ffmpeg and local eSpeak
tests/headless/run  # includes spoken browser commands and command bar capture after preparation
tests/headless/run --overlay  # requires ImageMagick to check pixels behind the bubbles
tests/headless/run --context  # task changes, relative targets and text revisions
tests/headless/run --pauses  # synthetic speech with a 600 ms pause
tests/headless/run --natural  # timed actions, speech fixtures, cancellation and target changes
build/glide_speed --intents  # four fixed text requests, add --sol-fast for Sol
build/glide_speed --adjustments  # four contextual requests after scrolling down
GLIDE_TEST_SCALE=1.25 GLIDE_TEST_BACKEND=rhi tests/headless/run --overlay
tests/headless/run --browser  # real google-chrome-stable and jq, throwaway profile, two local pages
PATH="$PWD/build/dialog:$PATH" build/glide_dialog --warm  # three connected questions via Terra Fast
```

To remove Glide, quit it, remove only the Glide lines in your personal bindings file, reload Hyprland and remove the per-user files listed in `build/install_manifest.txt`. Glide keeps its models under `~/.local/share/glide`. Leave shared Voxtype weights and unrelated shortcuts in place.
