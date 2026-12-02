import json, re
from pathlib import Path
import yaml
from modelship.infer.pipelines.assistant import session_config as sc
from modelship.openai.protocol.realtime import SessionUpdate
from modelship.utils.config_schema import parse_pipeline

src = open(Path(__file__).parents[1] / "components/realtime/realtime_client.cpp").read()
literal = re.search(r"SESSION_UPDATE\[\] =\s*(.*?);\n", src, re.S).group(1)
message = "".join(json.loads(part) for part in re.findall(r'"(?:[^"\\]|\\.)*"', literal))
pipeline = parse_pipeline(yaml.safe_load(open("config/examples/realtime.yaml"))["pipelines"][0])
state = sc.new_session(pipeline, 3600)
update = SessionUpdate.model_validate_json(message).session
print("check_update:", sc.check_update(state, update, pipeline, False))
sc.apply_update(state, update)
print("input format:", state.audio.input.format)
print("turn detection:", state.audio.input.turn_detection.type)
