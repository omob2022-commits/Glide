# Glide 0.9

## Choosing the default model

Both models used Low reasoning and requested priority processing through Codex. Each received the same four command examples and four generated images. Each identified all four intents and located all four buttons. Terra Fast remains the default. The table shows median time to a complete decision and total input plus output tokens across each set of four requests, including cached input.

| Test | Terra Fast | Sol Fast |
| --- | ---: | ---: |
| Text intent | 1.19 s · 2,104 tokens | 2.07 s · 2,144 tokens |
| Visual target | 1.54 s · 8,736 tokens | 2.01 s · 8,832 tokens |

These requests measured network and model time. They did not capture personal screens or audio or operate any apps. Token totals do not measure the percentage of a five-hour allowance. Different prompts, service load and connection quality can change the result. Four separate text-only Terra Fast checks after a simulated scroll identified a small reverse, a small continuation, a reversal and a question that needed screen context.

## Desktop and voice checks

On the installed build, synthetic speech through Silero and Parakeet triggered five scrolls and then five more, starting 0.471 and 0.599 seconds after the last audible blocks. The second sequence had intervals of 1.010, 1.000, 1.000 and 1.000 seconds. Quick mode responded to a short scroll request in 0.434 seconds. Patient mode kept “scroll down” and “five times” together across a 600 ms gap. The first of five events arrived 0.952 seconds after the last audible block. These are individual samples with different wording. They exclude physical microphone buffering.

The isolated Wayland tests used a GTK target, disposable Chrome tabs, simulated Hyprland state and a local model fixture. They covered interruption, direction changes, recall without action replay, editing via the Up key and a window change before a correction. After a confirmation disappeared, clicking at the old Clear text position reached the app without moving the pointer. The two model comparisons above were separate online checks.

# Glide 0.8 conversational controls

The optional `glide_speed --intents` check sent four fixed text examples to the signed-in Terra Fast model. It classified a request to lose the current tab, a request to close the whole browser window and a small scroll correctly. It passed a how-to question back to the normal assistant. These four decisions took 3.12, 2.22, 2.01 and 1.40 seconds respectively. The model received no screen or microphone data and did not operate an app in this check.

In the isolated Wayland test of the installed build, synthetic speech went through Silero and Parakeet into a GTK test window. “Could you just scroll down five times please?” sent five scrolls. “Do that once every second for five seconds” sent five more. Glide sent the first input 0.656 and 0.685 seconds after the last audible block of each request, respectively. The four intervals in the second sequence measured 1.015, 0.997, 0.997 and 1.001 seconds. Both utterances were resolved locally. Personal speech, background noise and performance on other hardware may differ.

The desktop integration tests use a simulated model to check the boundary between intent selection and real input. They cover direct, text-only and screen-based actions, cancellation, focus changes and the existing guard against accidental loops. These tests do not establish general speech or language accuracy.

# Glide 0.7 overlay verification

The overlay test places a green GTK button beneath **Clear text**, the transcript and the purple reply. It inspects the JPEG delivered to a local test responder and checks that the restored overlay covers those coordinates again. It counts button presses for three targeted clicks, “click here” and “double click here”. A final ordinary click on **Clear text** must hide the bubbles without pressing the button a seventh time.

The installed build passed this test on a separate Sway desktop at 100% and 125% scale. All 31 Qt checks passed. The full desktop suite and the Chrome scroll, close and restore checks also passed.

On an isolated Hyprland desktop, the compositor kept the stationary pointer focused on the old layer even after its input region changed. Placing the pointer again at its current position fixed the problem. In the Hyprland check, two targeted clicks, a stationary click and a stationary double-click reached the app. The next ordinary click at the same location cleared the text. The screenshot checks used test images and a local responder. They don't measure the model's ability to identify a particular button by name.

While following a task, Glide samples the desktop locally with the bubbles visible to avoid flashing them every half second. A change hidden entirely behind a bubble may go unnoticed until another change or request. Before sharing an image it captures a fresh view with the bubbles hidden.

# Glide 0.6 shortcut verification

The installer and the installed scanner both detected 233 usable keyboard combinations in one active Omarchy session. These had 222 distinct descriptions. The same machine had 12 manual entries, three Glide controls, eight hardware switch events and two window-stacking helpers. Counts vary with the user's active configuration.

The installed resolver matched every one of the 222 descriptions to a registered combination in a local dry run using the session's keys and labels. No command arguments were included. This checks transcription text through shortcut selection. It cannot establish how well a microphone will recognize each name.

The isolated Wayland test used a mock Hyprland binding table and real virtual keyboard events. It checked that a question did not press a key, a custom label worked without setup, a workspace number used the right physical key and the same action moved from Super + comma to Alt + F8 during one session. The test used no model decisions for these commands. All 31 Qt tests passed, including shortcut search, saved aliases, changed labels, missing entries and collisions. The installed global shortcuts also opened, cleared, resumed and stopped the overlay under Hyprland with a test microphone and responder. A portal warning during the desktop test and a focus warning in the isolated compositor did not interrupt those checks.

Use the two inspection commands in the [shortcut guide](../GUIDE.md#4-add-your-own-spoken-shortcuts) to check another machine without executing any binding.

# Glide 0.5 verification notes

The tests used the same Ryzen 5 5600U laptop as 0.4, generated screens and either prerecorded or synthesized English. Online tests used the signed-in Codex account. They sent no personal microphone recordings or desktop screenshots.

## Latency

| Test | 0.4 Astra median | 0.5 Terra Fast median | Slowest 0.5 |
| --- | ---: | ---: | ---: |
| Visual request to complete point decision | 3.43 s | 1.52 s | 2.37 s |
| Text request to first four reply characters | 2.59 s | 1.25 s | 2.88 s |
| End of detected speech to first four reply characters, Chat | — | 1.84 s | 6.09 s |

The first two rows use the `glide_speed` benchmark. The 0.4 baseline used four requests per row. The new version used ten. Visual requests located a moving button on a generated 1024 × 576 image. All ten new decisions fell on the button. Text requests used short sums. These two rows include model and network time and exclude speech, desktop capture, pointer travel and rendering. The 0.5 figures include thread reuse, shorter instructions and the priority model change together. They don't establish how much any one change contributed. Actual complex operations can require several decisions.

The third row uses ten prerecorded ALSA samples through Silero and Parakeet, with a real model response to each. Timing starts at the estimated last speech block, including the pause and any remaining local inference time. The first request started immediately after loading the app. It was the slowest and included speech model startup. The next nine took 1.16–2.20 seconds. These are short Chat requests. They exclude physical microphone buffering and display rendering.

In a separate offscreen Qt test with speech preloaded, Glide transcribed “Name two planets”, “Which one is bigger?” and “What about the second one?” and maintained the correct context through all three replies. The first text took 4–6 ms to render after arrival. The benchmark now disconnects its observers before destroying their state. The rerun completed and exited cleanly.

## Speech, control and usage

- The decoder starts after 192 ms of quiet, with 96 ms of additional silence in memory. A completed navigation command can proceed after 352 ms. Other utterances wait for 512 ms. If speech resumes before dispatch the tentative result is discarded. All 24 development clips matched after normalization. The combined utterance with a 392 ms pause stayed together. These regression checks on familiar samples cannot predict personal voice accuracy.
- In the final isolated GTK run, a synthesized “scroll for me” reached the TikTok-class fixture in 0.52 s and “close this tab” in 0.60 s from the last audible block. A development run measured 0.37 s and 0.56 s. Actual timing varies with machine load and how long the speaker pauses. No model decision was needed.
- All 29 Qt tests and the isolated Wayland suite passed. The latter checks local editing and pointer commands, blocked terminal paste, mock volume and search targets, a combined click and text entry with no follow-up model request, thread reuse and rollover, moving content, changed targets, interruption, lock and long action sequences. The installed binary scrolled an animated local Chrome page by 360 pixels, closed the tab and restored it in a disposable profile.
- The installed Live and controls shortcuts, clear action, resume and emergency stop worked under Hyprland with a simulated microphone and local responder. Starting with `--warm` opened no visible layer and made no model request. The agent terminal produced a host portal warning and the isolated desktop logged a keyboard-focus warning. Neither prevented the checks.
- No hour-long account test was run. Shared account usage is rounded, can lag and includes other clients. Live controls display the actual five-hour balance and the change during the session when available. Fast processing, images, response length and the number of actions all affect the result. Local commands require no inference. Background video, personal accents, real microphone noise and a signed-in TikTok feed still need everyday use to evaluate.

# Glide 0.4 verification notes

The installed build runs on an AMD Ryzen 5 5600U. All speech tests used prerecorded speech or synthetic commands. No personal microphone recordings or private screenshots were sent for these checks.

## Choosing the speech recognizer

For a small comparison on human speech, I used one clip from each of the 33 speakers in [LibriSpeech test-other](https://www.openslr.org/12/). For each speaker I took the first sorted FLAC file between 45,000 and 98,000 bytes inclusive. The same 16 kHz mono audio and 608 ms of silence went to all three decoders on four CPU threads. Whisper used Glide 0.3's greedy, shortened-context settings. I lowercased words, split hyphens, removed punctuation and counted insertions, deletions and substitutions against 307 reference words.

| Local decoder | Word errors | Word error rate | Median decode |
| --- | ---: | ---: | ---: |
| Whisper base.en, Glide 0.3 | 47 | 15.3% | 177 ms |
| Whisper small.en Q8 | 38 | 12.4% | 630 ms |
| NVIDIA Parakeet TDT 0.6B v2 INT8 | 12 | 3.9% | 312 ms |

These are exploratory measurements on English read speech. They exclude startup, capture, endpoint detection and network time. They cannot predict recognition for a specific accent, laptop microphone or background video.

On a separate development set of 24 synthetic requests with varied eSpeak voices and speeds, the old listener matched 20 normalized transcripts. The new Parakeet listener matched 23. It missed “close this tab”. A follow-up set revealed that short “tab” endings can sound like “app” or “cab”. The final listener consults Whisper base.en on short, ambiguous close phrases and accepts a correction only when the second transcription matches a whole single-tab command. It matched all 24 after that adjustment. Reusing the development set makes this a regression check. An independent accuracy estimate requires fresh recordings.

Recognition begins after 288 ms of quiet. Glide waits for 608 ms of quiet before acting. Resumed speech invalidates the tentative result. A paced recording of “open TikTok” followed by a 392 ms pause and “scroll down for me” produced one completed utterance containing both parts. Median final decoding time was 164 ms on the 24 short clips. Longer phrases can take longer than the remaining pause.

## Desktop checks

- All 27 Qt tests passed. The isolated Sway suite used a real Wayland keyboard and pointer, fake Hyprland metadata and a dummy model. It covered command bar recording, live recognition, tab close and restore, two successive closes, terminal protection, video keys, wheel direction, interruption, lock, repeated actions and a 17-decision sequence.
- With paced synthetic audio, the disposable GTK target received Ctrl + W about 0.65 s after the last audible block of “close this tab” and Down about 0.58 s after “scroll for me”. The fixture used the TikTok web app class for the latter. Each measurement covers one example and excludes real microphone buffering. A model-requested scroll succeeded after the target changed color. A click in the same situation and a scroll after a focus change were stopped.
- An isolated Chrome profile loaded two local pages. The installed app scrolled a continuously animated page by 360 pixels, closed the tab on the first spoken request, and restored it from the Live controls. The test checked the active page title after each operation. No Astra decision was requested. The test uses local pages, so the behavior of a signed-in TikTok feed remains unverified.
- On Hyprland the installed shortcuts opened Live, showed controls, resumed and stopped the overlay. The special console stayed hidden. Clearing shrank the overlay from 130 to 36 logical pixels. The host portal emitted a registration warning when launched from the agent terminal, without affecting these checks.
- Astra reasoning latency, physical microphone accuracy and a second machine remain unmeasured for this version. Chat, Guide and visual tasks that need Astra still depend on the network.

# Glide 0.3 verification notes

- Verified the installed Super + Shift + Z and Super + Shift + G shortcuts and Super + Alt + Esc on Hyprland with prerecorded input and a dummy responder. Clearing reduced the live layer from 130 to 36 logical pixels in height, with the console hidden throughout.
- Ran 25 offline tests. New coverage checks fresh settings, spoken name persistence, invalid mappings, local clearing and unrelated dictation.
- Ran the isolated Wayland suite with the real shortcut editor, local speech recognition and test fixtures. Selecting Calculator, naming it “maths” and typing “open maths” ran the mapped shortcut. The clear pill caught the test click without activating the app underneath.
- Local Whisper recognized four synthetic clear requests including “clear text on screen”. The whole-phrase matcher operates before a visual request is submitted. No new latency or account benchmark was needed for the overlay changes.
- Tested the installer on the existing Omarchy installation and verified the download metadata for the English weights. A completely clean installation on a second laptop remains untested.

# Glide 0.2 verification notes

Measured on the Ryzen 5 5600U Omarchy laptop using the installed English Whisper base weights, Silero 6.2 and Codex 0.180.0 with GPT-6.3 Astra Low. These are development measurements. Network service latency and microphone conditions vary.

| Check | Result |
| --- | --- |
| Ten short prerecorded ALSA phrases, Chat | Median 3.67 s and slowest 4.00 s from the detector's last speech block to the first four reply characters. Estimated by adding silence, decoder time and request latency. Excludes capture buffering, queue time and rendering. |
| Endpoint and transcription | 608 ms of quiet, then an average 141 ms for these short clips |
| Three connected synthetic questions, real Astra, offscreen Qt | The model resolved both follow-ups about planets. Two final transcripts had word errors. Rendering took 4–5 ms from text arrival to a frame swap. |
| Visual decision on a generated screen | First visible text available at 5.65 s, complete at 6.12 s. The model returned the center of the test button. No real action executed. |
| Physical PipeWire source | 32,000 bytes in one second of 16 kHz mono PCM. Unbuffering reduced measured steady-state packet gaps from 128 ms to at most 43 ms during a two-second check. Audio discarded. |
| Hyprland | Verified the three user shortcuts, restart, controls and passive focus with the special console hidden, a prerecorded sample and a test model. |
| Isolated Wayland | Tests exercise real overlay, keyboard, speech detector, local transcription and pointer injection with a simulated model, session lock and disposable GTK target. |

The two-second median goal remains open. There was no local generative model or llama.cpp runner installed for comparison. The app keeps the user's Astra login and has no paid fallback. The disposable app received all 16 navigation keys in a 17-decision sequence. The interrupt test verifies suppression of a stale action. The isolated compositor logged Qt keyboard leave warnings, and launching from the agent terminal produced a portal registration warning. Neither prevented the tested interactions. Exact physical speech-to-cancellation time and recognition with the user's own voice still need a live trial. No private microphone content or real desktop screenshots were sent in these tests.

For a first trial, start Live in Guide on a harmless settings window. Ask how to change a setting, follow the first instruction, then interrupt with a correction. Check that the transcript is accurate and that typing still goes to the app. Switch to Control via Super + Shift + G to try “open calculator”. Press Super + Alt + Esc when finished.
