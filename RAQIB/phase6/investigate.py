"""Read-only deployment inventory; never report credentials or private values."""
from pathlib import Path
import hashlib
import json
HERE=Path(__file__).resolve().parent
REF=HERE.parents[2]/"sentine-master/sentine-master"
EXCLUDE={".venv",".pio","node_modules","__pycache__"}
SAFE=("version","board","test_mode","radio_confirmed","frequency_mhz","bandwidth_khz","spreading_factor",
      "coding_rate","sync_word","preamble_symbols","crc","invert_iq","tx_dbm","expected_interval_seconds",
      "stale_seconds","humidity_unit","raindrop_unit","water_unit","rain_sound_unit","haris_enabled")
def main():
    docs=[];configs=[]
    for path in sorted(REF.rglob("*")):
        if not path.is_file() or EXCLUDE.intersection(path.relative_to(REF).parts):continue
        if path.suffix.lower() in (".md",".json",".ini"):
            data=path.read_bytes();name=path.relative_to(REF).as_posix()
            docs.append(dict(path=name,sha256=hashlib.sha256(data).hexdigest()))
            if path.suffix.lower()==".json" and "private" not in name.lower():
                try:value=json.loads(data.decode("utf-8-sig"))
                except (ValueError,UnicodeError):continue
                if isinstance(value,dict) and any(k in value for k in SAFE):
                    configs.append(dict(path=name,values={k:value[k] for k in SAFE if k in value},
                        authoritative_active=False,reason="example or fixture, not an operator-confirmed deployed profile"))
    expected=["config/local.json","config/private.json","firmware/include/local_config.h"]
    result=dict(documents_read=docs,config_candidates=configs,
                active_file_presence={name:(REF/name).exists() for name in expected},
                conclusion="No authoritative active deployment profile found; live build logs explicitly use synthetic settings in VALIDATION.md")
    assert not any(result["active_file_presence"].values()),"Reassess deployment evidence before proceeding"
    (HERE/"deployment-evidence.json").write_text(json.dumps(result,indent=2),encoding="utf-8")
    print(f"Read {len(docs)} project documentation/configuration files; no active local/private/header profile found.")
if __name__=="__main__":main()
