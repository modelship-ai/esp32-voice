"""Does what the firmware does, against a running server: a question spoken by its tts, heard as a 16 kHz
microphone would, converted to 24 kHz by the firmware's own converter and sent.
Usage: python fake_device.py <host:port> <converter_test binary> (needs numpy and websockets)"""

import asyncio, base64, io, json, subprocess, sys, time, urllib.request, wave

import numpy as np
import websockets

HOST, CONVERTER = sys.argv[1], sys.argv[2]


def question() -> bytes:
    body = json.dumps({"model": "kokoro", "input": "What is the capital of France?", "response_format": "wav"}).encode()
    request = urllib.request.Request(f"http://{HOST}/modelship/v1/audio/speech", body, {"Content-Type": "application/json"})
    with wave.open(io.BytesIO(urllib.request.urlopen(request, timeout=60).read())) as wav:
        pcm = np.frombuffer(wav.readframes(wav.getnframes()), np.int16).astype(np.float32)
        rate = wav.getframerate()
    samples = int(len(pcm) * 16000 / rate)
    resampled = np.interp(np.arange(samples) * rate / 16000, np.arange(len(pcm)), pcm).astype(np.int16)
    heard = resampled.tobytes() + bytes(2 * 16000 * 2)  # then 2 s of silence
    return subprocess.run([CONVERTER, "--convert", "16000"], input=heard, capture_output=True, check=True).stdout


async def main():
    audio = question()
    async with websockets.connect(f"ws://{HOST}/modelship/v1/realtime?model=assistant", max_size=None) as ws:
        await ws.send(json.dumps({"type": "session.update", "session": {"type": "realtime",
            "audio": {"input": {"format": {"type": "audio/pcm", "rate": 24000}},
                      "output": {"format": {"type": "audio/pcm", "rate": 24000}}}}}))

        async def send():
            for start in range(0, len(audio), 1920):  # 40 ms
                chunk = base64.b64encode(audio[start : start + 1920]).decode()
                await ws.send(json.dumps({"type": "input_audio_buffer.append", "audio": chunk}))
                await asyncio.sleep(0.04)

        sender = asyncio.create_task(send())
        stopped, first_audio, largest, reply = 0.0, None, 0, 0
        while True:
            raw = await asyncio.wait_for(ws.recv(), 60)
            event, largest = json.loads(raw), max(largest, len(raw))
            kind = event["type"]
            if kind == "input_audio_buffer.speech_stopped":
                stopped = time.monotonic()
            if kind == "response.output_audio.delta":
                reply += len(base64.b64decode(event["delta"]))
                first_audio = first_audio or time.monotonic() - stopped
            if kind.endswith(("speech_started", "speech_stopped", "transcription.completed", "transcript.done", "error", "response.done")):
                print(kind, event.get("transcript") or event.get("error", {}).get("message", ""))
            if kind in ("response.done", "error"):
                break
        sender.cancel()
        print(f"first audio {first_audio and round(first_audio, 2)} s after speech stopped, largest message {largest} bytes, reply {reply / 48000:.1f} s")


asyncio.run(main())
