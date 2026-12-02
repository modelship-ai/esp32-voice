"""Which input audio formats does OpenAI's Realtime API accept? Opens sessions and changes settings only.
Usage: python openai_rates.py <file holding the API key>"""

import asyncio, json, sys, urllib.request
from pathlib import Path

import websockets

KEY = Path(sys.argv[1]).read_text().strip().split("=")[-1].strip().strip("\"'")
AUTH = {"Authorization": f"Bearer {KEY}"}


def realtime_models() -> list[str]:
    request = urllib.request.Request("https://api.openai.com/v1/models", headers=AUTH)
    ids = [m["id"] for m in json.load(urllib.request.urlopen(request, timeout=30))["data"]]
    return sorted(i for i in ids if "realtime" in i)


async def try_format(model: str, fmt: dict) -> str:
    async with websockets.connect(f"wss://api.openai.com/v1/realtime?model={model}", additional_headers=AUTH) as ws:
        await asyncio.wait_for(ws.recv(), 20)  # session.created
        await ws.send(json.dumps({"type": "session.update", "session": {"type": "realtime",
            "audio": {"input": {"format": fmt}}}}))
        event = json.loads(await asyncio.wait_for(ws.recv(), 20))
        if event["type"] == "error":
            return f"REFUSED: {event['error'].get('code')} - {event['error'].get('message')}"
        return f"accepted, session says {event['session']['audio']['input']['format']}"


async def main():
    models = realtime_models()
    print("realtime models:", ", ".join(models))
    model = "gpt-realtime" if "gpt-realtime" in models else models[0]
    print("using", model)
    for fmt in ({"type": "audio/pcm", "rate": 24000}, {"type": "audio/pcm", "rate": 16000},
                {"type": "audio/pcm", "rate": 8000}, {"type": "audio/pcmu"}):
        print(f"{json.dumps(fmt):40} {await try_format(model, fmt)}")


asyncio.run(main())
