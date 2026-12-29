"""Paced microphone fixture for the isolated desktop. No microphone access."""
from pathlib import Path
from array import array
import os
import subprocess
import time

trigger = Path(os.environ["XDG_RUNTIME_DIR"]) / "speak"
samples = ["Front_Center", "Rear_Left"] if not trigger.with_name("heard").exists() else ["Rear_Left"]
trigger.with_name("heard").touch()
trigger.with_name("capture-pid").write_text(str(os.getpid()))
start = time.monotonic()
frame = 0
pcm = b""
while True:
    command = trigger.with_name("command.raw")
    if command.exists():
        pcm = command.read_bytes()
        command.unlink()
        # Timestamp the final block above 1% of full scale in this known clip.
        last = max(i for i, sample in enumerate(array("h", pcm)) if abs(sample) >= 328)
        with trigger.with_name("voice-timing").open("a") as log:
            print(time.monotonic() + (last // 512) * .032, file=log)
    elif trigger.exists():
        trigger.unlink()
        sample = samples.pop(0) if len(samples) > 1 else samples[0]
        pcm = subprocess.check_output(
            ["ffmpeg", "-loglevel", "error", "-i", "/usr/share/sounds/alsa/" + sample + ".wav",
             "-ac", "1", "-ar", "16000", "-f", "s16le", "-"])
    os.write(1, pcm[:1024].ljust(1024, b"\0"))
    pcm = pcm[1024:]
    frame += 1
    time.sleep(max(0, start + frame * .032 - time.monotonic()))
