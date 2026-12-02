import json
from modelship.openai.protocol.realtime import server_event
print(json.dumps(server_event("input_audio_buffer.speech_started", audio_start_ms=1, item_id="type")))
print(json.dumps(server_event("conversation.item.input_audio_transcription.completed", item_id="i", content_index=0, transcript='turn on the "kitchen" light\nplease')))
print(json.dumps(server_event("error", error={"type": "server_error", "code": None, "message": "model isn't ready"})))
