#!/usr/bin/env python3
"""
LoRa Dashboard - local PC interface for Node B (USB serial -> browser)

Reads STAT lines from Node A receiver (COM4 by default) and serves a live web
dashboard at http://127.0.0.1:8765 showing latency, loss, RSSI/SNR
(both directions) and ultrasonic water/terrain telemetry relayed
from Node B sender over LoRa.

Usage:
    python dashboard.py [--port COM4] [--baud 115200] [--web 8765]
Requires: pyserial  (pip install pyserial)
"""
import argparse
import json
import re
import threading
import time
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

try:
    import serial
except ImportError:
    raise SystemExit("pyserial not installed. Run: pip install pyserial")

STATE = {
    "serial_connected": False,
    "port": "",
    "last_seen_age_s": None,
    "lines": 0,
    "stats": {},
}
HISTORY = deque(maxlen=600)
LOCK = threading.Lock()

KV_RE = re.compile(r"([a-z_]+)=(-?[\d.]+)")


def normalize_water(kv, fresh=True):
    """Fail closed for invalid status/depth, keeping raw distance/echo diagnostics."""
    valid = (fresh and kv.get("us_valid") == 1 and kv.get("us_status") in (2, 3)
             and isinstance(kv.get("us_depth_cm"), (int, float))
             and 0 <= kv["us_depth_cm"] <= 400)
    kv["us_valid"] = int(valid)
    if not valid:
        kv["us_depth_cm"] = None
    if kv.get("us_echo_us", 0) <= 0:
        kv["us_dist_cm"] = None
    return kv


def normalize_analog(kv, fresh=True):
    """Keep diagnostic ADC counts and require a fresh, valid percentage."""
    flags = kv.get("sens_flags")
    flags = flags if type(flags) is int and 0 <= flags <= 255 else 0
    for sensor, bit in (("rain", 0x01), ("soil", 0x02)):
        raw_key, pct_key = f"{sensor}_raw", f"{sensor}_pct"
        raw, percent = kv.get(raw_key), kv.get(pct_key)
        raw_ok = type(raw) is int and 0 <= raw <= 4095
        pct_ok = type(percent) is int and 0 <= percent <= 100
        valid = fresh and bool(flags & bit) and raw_ok and pct_ok
        kv[raw_key] = raw if raw_ok else None
        kv[pct_key] = percent if valid else None
        kv[f"{sensor}_valid"] = int(valid)
    return kv


def normalize_acoustic(kv, fresh=True):
    """Accept only a complete acoustic field pair and current telemetry."""
    db, peak = kv.get("mic_db"), kv.get("mic_peak")
    valid = (fresh and kv.get("mic_valid", 1) == 1
             and type(db) in (int, float) and -120 <= db <= 0
             and type(peak) is int and 0 <= peak <= 100)
    kv["mic_valid"] = int(valid)
    if not valid:
        kv["mic_db"] = kv["mic_peak"] = None
    return kv


def serial_reader(port, baud):
    while True:
        try:
            with serial.Serial(port, baud, timeout=1) as s:
                with LOCK:
                    STATE["serial_connected"] = True
                    STATE["port"] = port
                print(f"[dashboard] connected to {port} @ {baud}")
                last_seq = None
                while True:
                    raw = s.readline()
                    if not raw:
                        continue
                    try:
                        line = raw.decode("utf-8", errors="replace").strip()
                    except Exception:
                        continue
                    if "STAT " not in line:
                        continue
                    kv = {}
                    for k, v in KV_RE.findall(line):
                        try:
                            kv[k] = float(v) if "." in v else int(v)
                        except ValueError:
                            pass
                    if not kv:
                        continue
                    kv = normalize_acoustic(normalize_analog(normalize_water(kv)))
                    with LOCK:
                        STATE["stats"] = kv
                        STATE["lines"] += 1
                        STATE["_last_t"] = time.time()
                        if kv.get("seq") != last_seq:
                            last_seq = kv.get("seq")
                            HISTORY.append({
                                "t": time.time(),
                                "rtt": kv.get("rtt"),
                                "rtt_avg": kv.get("rtt_avg"),
                                "rssi_up": kv.get("rssi_up"),
                                "rssi_down": kv.get("rssi_down"),
                                "snr_up": kv.get("snr_up"),
                                "snr_down": kv.get("snr_down"),
                                "us_dist_cm": kv.get("us_dist_cm"),
                                "us_depth_cm": kv.get("us_depth_cm"),
                                "us_status": kv.get("us_status"),
                                "us_valid": kv.get("us_valid"),
                            })
        except Exception as e:
            with LOCK:
                STATE["serial_connected"] = False
            print(f"[dashboard] serial {port} unavailable ({e}); retrying in 3s")
            time.sleep(3)


HTML = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<title>LoRa Dashboard - Node B</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
  body { font-family: Segoe UI, Arial, sans-serif; background:#0f1419; color:#e6edf3; margin:20px; }
  h1 { font-size:22px; margin:0 0 4px 0; }
  .sub { color:#8b949e; font-size:13px; margin-bottom:16px; }
  .cards { display:flex; flex-wrap:wrap; gap:12px; }
  .card { background:#1a222c; border:1px solid #30363d; border-radius:10px; padding:14px 18px; min-width:170px; flex:1; }
  .card .label { color:#8b949e; font-size:12px; text-transform:uppercase; letter-spacing:.5px; }
  .card .value { font-size:30px; font-weight:700; margin-top:4px; }
  .card .unit { font-size:14px; color:#8b949e; font-weight:400; }
  .badge { display:inline-block; padding:3px 10px; border-radius:20px; font-size:13px; font-weight:700; }
  .up { background:#1f6f43; } .down { background:#8b2432; }
  .water { background:#1f5fa8; } .terrain { background:#1f6f43; }
  .noecho { background:#8b2432; } .disabled { background:#484f58; }
  canvas { background:#1a222c; border:1px solid #30363d; border-radius:10px; width:100%; height:180px; }
  .charts { display:flex; gap:12px; flex-wrap:wrap; margin-top:12px; }
  .chartbox { flex:1; min-width:320px; }
  .chartbox .label { color:#8b949e; font-size:12px; margin:6px 0; text-transform:uppercase; }
  table { border-collapse:collapse; margin-top:16px; font-size:14px; }
  td, th { border:1px solid #30363d; padding:5px 12px; }
  th { background:#1a222c; text-align:left; color:#8b949e; }
  td { font-family: Consolas, monospace; }
</style></head><body>
<h1>LoRa Dashboard <span id="link" class="badge down">DOWN</span></h1>
<div class="sub">Node B via USB serial (<span id="port">-</span>) &middot; updates every 0.7s &middot; last packet <span id="age">-</span></div>
<div class="cards">
  <div class="card"><div class="label">Latency RTT (last)</div><div class="value"><span id="rtt">-</span> <span class="unit">ms</span></div></div>
  <div class="card"><div class="label">RTT avg / min / max</div><div class="value" style="font-size:20px" id="rttstats">-</div></div>
  <div class="card"><div class="label">Packet loss (Node A)</div><div class="value"><span id="loss">-</span> <span class="unit">%</span></div></div>
  <div class="card"><div class="label">Raw distance (ultrasonic)</div><div class="value"><span id="dist">-</span> <span class="unit">cm</span></div></div>
  <div class="card"><div class="label">Water depth</div><div class="value"><span id="depth">-</span> <span class="unit">cm</span></div></div>
  <div class="card"><div class="label">Relative rain plate wetness</div><div class="value"><span id="rainpct">-</span> <span class="unit">%</span></div><div class="label" id="rainstatus">No telemetry</div></div>
  <div class="card"><div class="label">Relative soil moisture</div><div class="value"><span id="soilpct">-</span> <span class="unit">%</span></div><div class="label" id="soilstatus">No telemetry</div></div>
  <div class="card"><div class="label">Sound level</div><div class="value"><span id="micdb">-</span> <span class="unit">dBFS</span></div></div>
  <div class="card"><div class="label">Ultrasonic status</div><div class="value" style="font-size:20px"><span id="usstatus" class="badge disabled">DISABLED</span></div></div>
</div>
<div class="charts">
  <div class="chartbox"><div class="label">Latency history (ms)</div><canvas id="rttchart" width="800" height="180"></canvas></div>
  <div class="chartbox"><div class="label">RSSI up/down (dBm)</div><canvas id="rschart" width="800" height="180"></canvas></div>
</div>
<table><tr><th>Field</th><th>Value</th></tr><tbody id="table"></tbody></table>
<script>
const $ = id => document.getElementById(id);
function fmt(v, d=1) { return (v === undefined || v === null) ? "-" : Number(v).toFixed(d); }
function drawChart(id, series, color) {
  const c = $(id), ctx = c.getContext("2d");
  ctx.clearRect(0,0,c.width,c.height);
  const data = series.filter(s => s && s.length > 1);
  if (!data.length) return;
  let mn = Infinity, mx = -Infinity;
  data.forEach(s => s.forEach(v => { if (v !== null && v !== undefined) { mn = Math.min(mn,v); mx = Math.max(mx,v); } }));
  if (mn === mx) { mx = mn + 1; }
  const pad = (mx - mn) * 0.15 || 1; mn -= pad; mx += pad;
  ctx.strokeStyle = "#30363d"; ctx.beginPath();
  for (let i = 0; i <= 4; i++) { const y = c.height - (c.height-10)*i/4 - 5; ctx.moveTo(0,y); ctx.lineTo(c.width,y); }
  ctx.stroke();
  const colors = ["#58a6ff", "#3fb950", "#d29922"];
  data.forEach((s, si) => {
    ctx.strokeStyle = colors[si % colors.length]; ctx.lineWidth = 2; ctx.beginPath();
    s.forEach((v, i) => {
      if (v === null || v === undefined) return;
      const x = c.width * i / (Math.max(...data.map(d=>d.length)) - 1);
      const y = c.height - 5 - (v - mn) / (mx - mn) * (c.height - 10);
      i === 0 ? ctx.moveTo(x,y) : ctx.lineTo(x,y);
    });
    ctx.stroke();
  });
  ctx.fillStyle = "#8b949e"; ctx.font = "12px Consolas";
  ctx.fillText("max " + mx.toFixed(0), 6, 14); ctx.fillText("min " + mn.toFixed(0), 6, c.height - 6);
}
async function refresh() {
  try {
    const r = await fetch("/api/stats"); const d = await r.json();
    const s = d.stats || {};
    const age = d.last_seen_age_s;
    const up = d.serial_connected && age !== null && age < 3;
    $("link").textContent = up ? "LINK UP" : "LINK DOWN";
    $("link").className = "badge " + (up ? "up" : "down");
    $("port").textContent = d.port || "-";
    $("age").textContent = age === null ? "-" : age.toFixed(1) + "s ago";
    $("rtt").textContent = s.rtt !== undefined ? s.rtt : "-";
    $("rttstats").textContent = (s.rtt_avg||"-") + " / " + (s.rtt_min||"-") + " / " + (s.rtt_max||"-") + " ms";
    const sent = s.a_sent || 0, lost = s.a_lost || 0;
    $("loss").textContent = sent ? (100*lost/sent).toFixed(1) : "-";
    const usNames = {0:"DISABLED",1:"NO ECHO",2:"VALID EMPTY",3:"VALID WATER",4:"UNCALIBRATED",5:"OUT OF RANGE",6:"INSUFFICIENT / UNRELIABLE"};
    const usClass = {0:"disabled",1:"noecho",2:"terrain",3:"water",4:"noecho",5:"noecho",6:"noecho"};
    const st = s.us_status || 0;
    $("usstatus").textContent = up ? (usNames[st] || ("STATUS " + st)) : "STALE / NO TELEMETRY";
    $("usstatus").className = "badge " + (up ? (usClass[st] || "disabled") : "noecho");
    $("dist").textContent = s.us_dist_cm != null ? fmt(s.us_dist_cm) : "-";
    $("depth").textContent = up && s.us_valid ? fmt(s.us_depth_cm) : "-";
    for (const sensor of ["rain", "soil"]) {
      const valid = up && s[sensor + "_valid"] === 1 && s[sensor + "_pct"] != null;
      $(sensor + "pct").textContent = valid ? s[sensor + "_pct"] : "-";
      $(sensor + "status").textContent = !up ? "No current telemetry" : valid ? "Valid" : "Unavailable";
    }
    $("micdb").textContent = up && s.mic_valid === 1 && s.mic_db != null ? s.mic_db : "-";
    const h = d.history || [];
    drawChart("rttchart", [h.map(x => x.rtt)], "#58a6ff");
    drawChart("rschart", [h.map(x => x.rssi_up), h.map(x => x.rssi_down)], "");
    const labels = {seq:"Seq", rtt:"RTT last (ms)", rtt_avg:"RTT avg (ms)", rtt_min:"RTT min (ms)", rtt_max:"RTT max (ms)",
      a_sent:"A sent", a_ok:"A ok", a_lost:"A lost", rssi_up:"RSSI A->B (dBm)", snr_up:"SNR A->B (dB)",
      rssi_down:"RSSI B->A (dBm)", snr_down:"SNR B->A (dB)", turn:"B turnaround (ms)", b_rx:"B received",
      b_missed:"B missed est.", b_loss:"B loss est. %", us_status:"Status (0=off,1=no echo,2=empty,3=water,4=uncalibrated,5=range,6=samples)",
      us_valid:"Ultrasonic valid", us_dist_cm:"Raw distance (cm)", us_depth_cm:"Water depth (cm)", us_echo_us:"Echo (us)",
      rain_raw:"Last rain raw ADC", rain_pct:"Relative rain plate wetness %", rain_valid:"Rain valid",
      soil_raw:"Last soil raw ADC", soil_pct:"Relative soil moisture %", soil_valid:"Soil valid", sens_flags:"Received sensor flags",
      mic_db:"Sound level (dBFS)", mic_peak:"Mic peak %", mic_valid:"Mic valid"};
    $("table").innerHTML = Object.keys(labels).map(k =>
      "<tr><td>" + labels[k] + "</td><td>" + (s[k] != null ? s[k] : "-") + "</td></tr>").join("");
  } catch (e) { /* server retry next tick */ }
}
setInterval(refresh, 700); refresh();
</script></body></html>
"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.path.startswith("/api/stats"):
            with LOCK:
                age = None
                if "_last_t" in STATE:
                    age = round(time.time() - STATE["_last_t"], 2)
                fresh = STATE["serial_connected"] and age is not None and age < 3
                payload = {
                    "serial_connected": STATE["serial_connected"],
                    "port": STATE["port"],
                    "last_seen_age_s": age,
                    "lines": STATE["lines"],
                    "stats": normalize_acoustic(normalize_analog(normalize_water(dict(STATE["stats"]), fresh), fresh), fresh),
                    "history": list(HISTORY),
                }
            body = json.dumps(payload).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/" or self.path.startswith("/index"):
            body = HTML.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        else:
            self.send_response(404)
            self.end_headers()


def main():
    ap = argparse.ArgumentParser(description="LoRa Node B PC dashboard")
    ap.add_argument("--port", default="COM4")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--web", type=int, default=8765)
    args = ap.parse_args()
    port_name = args.port
    t = threading.Thread(target=serial_reader, args=(port_name, args.baud), daemon=True)
    t.start()
    server = ThreadingHTTPServer(("127.0.0.1", args.web), Handler)
    print(f"[dashboard] web interface: http://127.0.0.1:{args.web}  (serial: {port_name})")
    print("[dashboard] Ctrl+C to stop")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("[dashboard] stopped")


if __name__ == "__main__":
    main()
