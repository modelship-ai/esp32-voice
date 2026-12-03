import json
from modelship.openai.protocol.realtime import server_event
print(json.dumps(server_event("input_audio_buffer.speech_started", audio_start_ms=1, item_id="type")))
print(json.dumps(server_event("conversation.item.input_audio_transcription.completed", item_id="i", content_index=0, transcript='turn on the "kitchen" light\nplease')))
print(json.dumps(server_event("error", error={"type": "server_error", "code": None, "message": "model isn't ready"})))
usage = {"input_tokens": 0, "output_tokens": 0, "total_tokens": 0}
for status, details in (("failed", {"type": "failed", "error": {"type": "server_error", "code": "rate_limit_exceeded"}}),
                        ("completed", None)):
    print(json.dumps(server_event("response.done", response={"object": "realtime.response", "id": "r", "status": status,
                                                            "status_details": details, "output": [], "usage": usage})))
