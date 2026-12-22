package com.bench.dcmeter

import android.annotation.SuppressLint
import android.os.Bundle
import android.webkit.WebSettings
import android.webkit.WebView
import android.webkit.WebViewClient
import androidx.appcompat.app.AppCompatActivity

class MainActivity : AppCompatActivity() {

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val webView = WebView(this).apply {
            settings.javaScriptEnabled = true
            settings.domStorageEnabled = true
            settings.mixedContentMode = WebSettings.MIXED_CONTENT_ALWAYS_ALLOW
            settings.cacheMode = WebSettings.LOAD_NO_CACHE
            webViewClient = WebViewClient()
            loadDataWithBaseURL(
                "http://192.168.4.1/",
                LOGGER_HTML,
                "text/html",
                "UTF-8",
                null
            )
        }

        setContentView(webView)
    }

    private val LOGGER_HTML = """
<!doctype html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <style>
    body { font-family: sans-serif; background: #111; color: #eee; margin: 14px; }
    button { padding: 10px 14px; margin: 4px 6px 8px 0; font-size: 15px; }
    #readout { font-size: 15px; margin: 8px 0; font-variant-numeric: tabular-nums; }
    canvas { width: 100%; height: 200px; background: #1b1b1b; display: block; margin-bottom: 12px; }
    .card { border: 1px solid #333; padding: 8px; margin-bottom: 8px; }
  </style>
</head>
<body>
  <h3>ESP32-C6 DC Meter</h3>
  <button id="playBtn">Play</button>
  <button id="stopBtn" disabled>Stop &amp; Save</button>
  <div id="readout">V: -- | I: -- | P: -- | T: -- | RH: --</div>
  <canvas id="chart" width="600" height="200"></canvas>
  <h4>Sessions</h4>
  <div id="sessions"></div>

<script>
const URL_ENDPOINT = "http://192.168.4.1/telemetry";
let recording = false;
let rows = [];
let timer = null;
const ctx = chart.getContext("2d");

function drawChart() {
  ctx.clearRect(0, 0, chart.width, chart.height);
  if (rows.length < 2) return;
  const maxP = Math.max.apply(null, rows.map(function(r) { return r.p; }).concat([1]));
  ctx.beginPath();
  rows.forEach(function(r, idx) {
    const x = (idx / (rows.length - 1)) * chart.width;
    const y = chart.height - (r.p / maxP) * (chart.height - 20) - 10;
    if (idx === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  });
  ctx.strokeStyle = "#4ade80";
  ctx.lineWidth = 2;
  ctx.stroke();
}

async function poll() {
  try {
    const resp = await fetch(URL_ENDPOINT, { cache: "no-store" });
    const d = await resp.json();
    readout.textContent =
      "V: " + d.v + "V | I: " + d.i + "mA | P: " + d.p + "mW | T: " + d.t + "C | RH: " + d.h + "%";
    if (recording) {
      rows.push({ ts: Date.now(), v: d.v, i: d.i, p: d.p, t: d.t, h: d.h });
      drawChart();
    }
  } catch (err) {
    readout.textContent = "Connect Wi-Fi to DC-Meter-C6 (192.168.4.1)";
  }
}

playBtn.onclick = function() {
  rows = [];
  recording = true;
  playBtn.disabled = true;
  stopBtn.disabled = false;
  poll();
  timer = setInterval(poll, 500);
};

stopBtn.onclick = function() {
  recording = false;
  clearInterval(timer);
  timer = null;
  playBtn.disabled = false;
  stopBtn.disabled = true;
  const sessions = JSON.parse(localStorage.getItem("dc_sessions") || "[]");
  const iso = new Date().toISOString();
  sessions.unshift({ id: iso, rows: rows });
  localStorage.setItem("dc_sessions", JSON.stringify(sessions));
  renderSessions();
};

function downloadCsv(session) {
  const header = "timestamp_ms,voltage_v,current_ma,power_mw,temp_c,hum_pct";
  const lines = session.rows.map(function(r) {
    return r.ts + "," + r.v + "," + r.i + "," + r.p + "," + r.t + "," + r.h;
  });
  const blob = new Blob([[header].concat(lines).join("\n")], { type: "text/csv" });
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob);
  a.download = "dc_session_" + session.id.slice(0, 19) + ".csv";
  a.click();
}

function renderSessions() {
  const sessions = JSON.parse(localStorage.getItem("dc_sessions") || "[]");
  const container = document.getElementById("sessions");
  container.innerHTML = "";
  sessions.forEach(function(s, idx) {
    const div = document.createElement("div");
    div.className = "card";
    div.textContent = "#" + (sessions.length - idx) + " " + s.id.slice(0, 19) + " (" + s.rows.length + " pts) ";
    const btn = document.createElement("button");
    btn.textContent = "CSV";
    btn.onclick = function() { downloadCsv(s); };
    div.appendChild(btn);
    container.appendChild(div);
  });
}

renderSessions();
</script>
</body>
</html>
""".trimIndent()
}