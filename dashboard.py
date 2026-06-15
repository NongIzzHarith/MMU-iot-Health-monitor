"""
Health Monitoring System - Local dashboard (ACE6263 Embedded IoT project)

Local monitor for the ESP32 wearable. Connects DIRECTLY to the device over HTTP
(no Blynk, no simulation). Polls the ESP32 web server every second and displays the
vitals, overall status and actuator states exactly as the firmware reports them.

Sensors:   DS18B20 (body temp), MAX30102 (HR + SpO2 + pulse waveform)
Actuators: Active buzzer, WS2812 NeoPixel (status LED), coin vibration motor
Alert logic and thresholds live in firmware/health-monitor/health-monitor.ino.

Set the ESP32 base URL in the sidebar (the IP the board prints to Serial on boot).
The device serves: GET /data -> {"hr","spo2","temp","status","buzzer","vibration",..}
"""

import streamlit as st
import sys
import time
import os
import numpy as np

# Workaround for an intermittent plotly/abc RecursionError when figures are rebuilt
# rapidly (numbers.Number isinstance check in plotly's colour validation).
sys.setrecursionlimit(10000)
import pandas as pd
import plotly.graph_objects as go
from datetime import datetime

try:
    import requests
except Exception:  # requests is optional (only needed for live ESP32 polling)
    requests = None

# set_page_config MUST be the first Streamlit command in the script
st.set_page_config(layout="wide", page_title="Health Monitoring System", page_icon="🩺",
                   initial_sidebar_state="expanded")

# --- CONFIGURATION ---
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
DATA_PATH = os.path.join(SCRIPT_DIR, 'data', 'vitals_log.csv')

STATUS_COLORS = {'NORMAL': '#16a34a', 'WARNING': '#f59e0b', 'ALERT': '#dc2626'}
STATUS_ORDER = {'NORMAL': 0, 'WARNING': 1, 'ALERT': 2}
PERSISTENCE = 3          # consecutive bad samples before escalating (brief: ~3s @ 1Hz)

# Default thresholds (from the ACE6263 brief). Live-tunable in Controls, pushed to the device.
DEFAULT_THRESHOLDS = {
    'hr_low_alert': 40, 'hr_low_warn': 50, 'hr_high_warn': 100, 'hr_high_alert': 120,
    'spo2_alert': 90, 'spo2_warn': 95,
    'temp_low_alert': 30.0, 'temp_low_warn': 30.0, 'temp_high_warn': 37.5, 'temp_high_alert': 38.5,
}


# ----------------------------------------------------------------------------------
# Theme (light, simple, red accent)
# ----------------------------------------------------------------------------------
st.markdown("""
    <style>
    @import url('https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600;700&display=swap');

    .stApp { background-color: #f8fafc; }
    [data-testid="stAppViewContainer"] { background-color: #f8fafc; }
    [data-testid="stHeader"] { background-color: #ffffff; border-bottom: 1px solid #e2e8f0; }
    .block-container { padding-top: 2rem !important; }
    [data-testid="stMainBlockContainer"] { padding-top: 2rem !important; }

    body, .stApp, .stMarkdown, p, span { color: #1e293b !important; font-family: 'Inter', sans-serif !important; }

    h1 { font-family: 'Inter', sans-serif !important; color: #0f172a !important; font-weight: 700 !important; }
    h2, h3 { font-family: 'Inter', sans-serif !important; color: #1e293b !important; font-weight: 600 !important;
             border-left: 3px solid #ef4444; padding-left: 10px; }
    h4, h5, h6 { color: #1e293b !important; font-family: 'Inter', sans-serif !important; }

    [data-testid="metric-container"] {
        background: #ffffff; padding: 18px; border-radius: 10px; border: 1px solid #e2e8f0;
        box-shadow: 0 1px 3px rgba(15, 23, 42, 0.06);
    }
    [data-testid="stMetricValue"] { font-family: 'Inter', sans-serif !important; color: #0f172a !important; font-weight: 600 !important; }
    [data-testid="stMetricLabel"] { font-family: 'Inter', sans-serif !important; color: #64748b !important; }

    [data-baseweb="tab-list"] { background-color: transparent; gap: 8px; display: flex; width: 100%; }
    [data-baseweb="tab"] {
        flex: 1 !important; justify-content: center !important;
        background: #ffffff !important; color: #ef4444 !important; border: 1px solid #fecaca !important;
        border-radius: 10px !important; font-family: 'Inter', sans-serif !important; font-size: 14px !important;
        font-weight: 500 !important; padding: 11px 8px !important;
    }
    [data-baseweb="tab"]:hover { border-color: #ef4444 !important; background: #fef2f2 !important; }
    [data-baseweb="tab"][aria-selected="true"] { background: #fef2f2 !important; color: #dc2626 !important;
        border-color: #ef4444 !important; font-weight: 600 !important; }
    [data-baseweb="tab-highlight"] { display: none !important; }
    [data-baseweb="tab-border"] { display: none !important; }

    .stButton > button {
        background: #ef4444 !important; color: #ffffff !important; border: 1px solid #ef4444 !important;
        border-radius: 8px !important; padding: 9px 22px !important; font-family: 'Inter', sans-serif !important; font-weight: 500 !important;
    }
    .stButton > button:hover { background: #dc2626 !important; border-color: #dc2626 !important; }
    .stButton > button p, .stButton > button span, .stButton > button div { color: #ffffff !important; }

    .stSelectbox label, .stSlider label, .stRadio label { color: #334155 !important; font-family: 'Inter', sans-serif !important; font-weight: 500; }

    .stSuccess { background: #f0fdf4 !important; border: 1px solid #bbf7d0 !important; border-left: 4px solid #16a34a !important; }
    .stError   { background: #fef2f2 !important; border: 1px solid #fecaca !important; border-left: 4px solid #dc2626 !important; }
    .stWarning { background: #fffbeb !important; border: 1px solid #fde68a !important; border-left: 4px solid #f59e0b !important; }
    .stInfo    { background: #fef2f2 !important; border: 1px solid #fecaca !important; border-left: 4px solid #ef4444 !important; }

    hr { border-color: #e2e8f0 !important; }
    [data-testid="stSidebar"] { background: #ffffff !important; border-right: 1px solid #e2e8f0 !important; }
    [data-testid="stSidebarContent"] { background-color: #ffffff !important; }
    .stDataFrame { border: 1px solid #e2e8f0 !important; }
    .stCheckbox label { color: #1e293b !important; }
    .stTextInput input, .stNumberInput input {
        background-color: #ffffff !important; border: 1px solid #cbd5e1 !important; color: #1e293b !important; font-family: 'Inter', sans-serif !important;
    }
    .stTextInput input:focus, .stNumberInput input:focus { border-color: #ef4444 !important; box-shadow: 0 0 0 2px rgba(239, 68, 68, 0.2) !important; }
    </style>
""", unsafe_allow_html=True)


# ----------------------------------------------------------------------------------
# Classification (matches the brief's threshold table)
# ----------------------------------------------------------------------------------
def classify_hr(v, t):
    if v < t['hr_low_alert'] or v > t['hr_high_alert']:
        return 'ALERT'
    if v < t['hr_low_warn'] or v > t['hr_high_warn']:
        return 'WARNING'
    return 'NORMAL'


def classify_spo2(v, t):
    if v < t['spo2_alert']:
        return 'ALERT'
    if v < t['spo2_warn']:
        return 'WARNING'
    return 'NORMAL'


def classify_temp(v, t):
    # Fever only — low-temp alerting removed
    if v > t['temp_high_alert']:
        return 'ALERT'
    if v > t['temp_high_warn']:
        return 'WARNING'
    return 'NORMAL'


def worst(statuses):
    return max(statuses, key=lambda s: STATUS_ORDER[s])


# ----------------------------------------------------------------------------------
# Charts
# ----------------------------------------------------------------------------------
def create_gauge(value, title, unit, vmin, vmax, status, normal_lo, normal_hi, normal_color='#16a34a'):
    # When NORMAL, use the per-gauge accent colour; warning/alert keep amber/red
    color = normal_color if status == 'NORMAL' else STATUS_COLORS[status]
    r, g, b = int(normal_color[1:3], 16), int(normal_color[3:5], 16), int(normal_color[5:7], 16)
    band = f'rgba({r}, {g}, {b}, 0.15)'
    fig = go.Figure(go.Indicator(
        mode="gauge+number",
        value=value,
        number={'suffix': f" {unit}", 'font': {'size': 32, 'color': '#0f172a', 'family': 'Inter'}},
        title={'text': f"<span style='font-size:15px;color:#64748b;font-family:Inter'>{title}</span>"
                       f"<br><span style='font-size:13px;color:{color};font-family:Inter'>{status}</span>"},
        gauge={
            'axis': {'range': [vmin, vmax], 'tickcolor': '#94a3b8',
                     'tickfont': {'color': '#64748b', 'size': 10, 'family': 'Inter'}},
            'bar': {'color': color, 'thickness': 0.7},
            'bgcolor': '#f1f5f9', 'borderwidth': 1, 'bordercolor': '#e2e8f0',
            'steps': [{'range': [normal_lo, normal_hi], 'color': band}],
        }
    ))
    fig.update_layout(height=265, margin=dict(l=25, r=25, t=95, b=10),
                      paper_bgcolor='#ffffff', plot_bgcolor='#ffffff',
                      font=dict(color='#1e293b', family='Inter'))
    return fig


def pulse_beat(n):
    """One PPG (optical pulse) beat sampled to length n: systolic peak + dicrotic wave."""
    t = np.linspace(0, 1, n)

    def g(center, amp, width):
        return amp * np.exp(-((t - center) ** 2) / (2 * width ** 2))

    return g(0.22, 1.00, 0.050) + g(0.50, 0.40, 0.075)  # systolic + dicrotic


def pulse_window(hr, seconds=4, fs=125, phase=0.0):
    """Build a rolling pulse (PPG) strip for the current heart rate from the MAX30102."""
    hr = max(float(hr), 20.0)
    beat_len = max(int(fs * 60.0 / hr), 8)
    n_total = int(seconds * fs)
    template = pulse_beat(beat_len)
    reps = int(np.ceil((n_total + beat_len) / beat_len)) + 1
    strip = np.tile(template, reps)
    start = int(phase * beat_len) % beat_len
    strip = strip[start:start + n_total]
    strip = strip + np.random.normal(0, 0.01, size=strip.shape)  # sensor noise
    return strip


def pulse_figure(hr, status, phase):
    y = pulse_window(hr, phase=phase)
    line_color = STATUS_COLORS[status] if status != 'NORMAL' else '#dc2626'
    fig = go.Figure(go.Scatter(y=y, mode='lines', line=dict(color=line_color, width=1.8),
                               fill='tozeroy', fillcolor='rgba(220, 38, 38, 0.06)'))
    fig.update_layout(
        height=230, margin=dict(l=40, r=20, t=36, b=24),
        title=dict(text='Pulse waveform (MAX30102)', font=dict(size=14, color='#1e293b', family='Inter')),
        paper_bgcolor='#ffffff', plot_bgcolor='#ffffff',
        xaxis=dict(showticklabels=False, gridcolor='#fee2e2', zeroline=False),
        yaxis=dict(gridcolor='#fee2e2', zeroline=False, range=[-0.15, 1.3],
                   tickfont=dict(color='#64748b', family='Inter')),
        font=dict(color='#1e293b', family='Inter'))
    return fig


# ----------------------------------------------------------------------------------
# Data acquisition - direct ESP32 only (no simulation)
# ----------------------------------------------------------------------------------
STATUS_FROM_INT = {0: 'NORMAL', 1: 'WARNING', 2: 'ALERT'}


def poll_esp():
    """Poll the ESP32 /data endpoint directly. Returns the parsed dict, or None if offline."""
    s = st.session_state
    if requests is None:
        s.device_online = False
        return None
    try:
        d = requests.get(s.esp_ip.rstrip('/') + '/data', timeout=0.5).json()
        s.device_online = True
        return d
    except Exception:
        s.device_online = False
        return None


def esp_cmd(params):
    """Send a control command to the ESP32 (direct HTTP)."""
    s = st.session_state
    if requests is None:
        return False
    try:
        requests.get(s.esp_ip.rstrip('/') + '/cmd', params=params, timeout=1.0)
        return True
    except Exception:
        return False


# ----------------------------------------------------------------------------------
# Session state init
# ----------------------------------------------------------------------------------
def init_state():
    s = st.session_state
    defaults = {
        'readings_count': 0, 'alert_history': [], 'pulse_phase': 0.0,
        'last_update': datetime.now(), 'device_online': False,
        'esp_ip': 'http://192.168.1.50', 'prev_status': 'NORMAL',
        'silent_mode': False, 'led_brightness': 80, 'live': True,
        'last_hr': 0, 'last_spo2': 0, 'last_temp': 0, 'dev_brightness': 80,
        'refresh_s': 0.5,
    }
    for k, v in defaults.items():
        if k not in s:
            s[k] = v
    for k, v in DEFAULT_THRESHOLDS.items():
        if k not in s:
            s[k] = v


def thresholds():
    return {k: st.session_state[k] for k in DEFAULT_THRESHOLDS}


def ensure_csv():
    if not os.path.isfile(DATA_PATH):
        os.makedirs(os.path.dirname(DATA_PATH), exist_ok=True)
        with open(DATA_PATH, 'w') as f:
            f.write("timestamp,hr,spo2,temp,status\n")


init_state()
ensure_csv()

# ----------------------------------------------------------------------------------
# Sidebar controls
# ----------------------------------------------------------------------------------
with st.sidebar:
    st.markdown("### 🩺 Device")
    st.toggle("Live monitoring", key='live', help="Poll the ESP32 every second")
    st.toggle("🔕 Silent mode", key='silent_mode', help="Suppress buzzer; keep LED + vibration")
    st.text_input("ESP32 base URL", key='esp_ip',
                  help="The IP the ESP32 prints to Serial on boot, e.g. http://192.168.1.50")
    st.caption("🟢 Connected" if st.session_state.device_online
               else "🔴 Offline — waiting for ESP32 at /data")
    st.slider("Refresh rate (s)", 0.2, 2.0, key='refresh_s', step=0.1,
              help="How often the dashboard polls the ESP32. Device computes vitals ~1/s.")
    st.divider()
    st.markdown(
        "<div style='text-transform:capitalize;'>"
        "<div style='text-align:center;'><b>Health Monitor</b></div>"
        "<span style='color:#64748b;font-size:0.85rem;'>"
        "Nong Izz Harith Bin Nong Yahaya<br>"
        "Parvin A/L Ramesh<br>"
        "Adam Haiqal Bin Mohd Azman<br>"
        "Fatin Najihah Binti Amran Sani"
        "</span></div>",
        unsafe_allow_html=True)


# ----------------------------------------------------------------------------------
# Acquire + classify this cycle
# ----------------------------------------------------------------------------------
t = thresholds()
data = poll_esp()

# OFFLINE = the ESP32 is not responding. Freeze: hold last values, no logging, no alerts.
offline = not st.session_state.device_online

if offline or data is None:
    offline = True
    hr = st.session_state.last_hr
    spo2 = st.session_state.last_spo2
    temp = st.session_state.last_temp
    hr_status = spo2_status = temp_status = escalated = 'NORMAL'
    buzzer_on = vibration_on = False
else:
    # All values come straight from the device. A metric with no live signal
    # (no finger / sensor disconnected) reports *_valid=0 -> show 0, no alert.
    hr_ok = bool(int(data.get('hr_valid', 1)))
    spo2_ok = bool(int(data.get('spo2_valid', 1)))
    temp_ok = bool(int(data.get('temp_valid', 1)))

    hr = round(float(data.get('hr', 0))) if hr_ok else 0
    spo2 = round(float(data.get('spo2', 0))) if spo2_ok else 0
    temp = round(float(data.get('temp', 0)), 1) if temp_ok else 0

    # Per-metric colour (classified only when the reading is real)
    hr_status = classify_hr(hr, t) if hr_ok else 'NORMAL'
    spo2_status = classify_spo2(spo2, t) if spo2_ok else 'NORMAL'
    temp_status = classify_temp(temp, t) if temp_ok else 'NORMAL'

    # Overall status + actuator states are reported BY the device (firmware owns the logic)
    escalated = STATUS_FROM_INT.get(int(data.get('status', 0)), 'NORMAL')
    buzzer_on = bool(int(data.get('buzzer', 0)))
    vibration_on = bool(int(data.get('vibration', 0)))
    st.session_state.dev_brightness = int(data.get('brightness', st.session_state.led_brightness))

    st.session_state.last_hr, st.session_state.last_spo2, st.session_state.last_temp = hr, spo2, temp

    # Log + counters
    st.session_state.readings_count += 1
    st.session_state.last_update = datetime.now()
    st.session_state.pulse_phase += 0.35
    if st.session_state.live:
        ts = st.session_state.last_update.strftime('%Y-%m-%d %H:%M:%S')
        try:
            with open(DATA_PATH, 'a') as f:
                f.write(f"{ts},{hr:.0f},{spo2:.0f},{temp:.1f},{escalated}\n")
        except Exception:
            pass
        # Log an event on transition into ALERT
        if escalated == 'ALERT' and st.session_state.prev_status != 'ALERT':
            st.session_state.alert_history.insert(0, {
                'time': ts, 'HR': f"{hr:.0f}", 'SpO2': f"{spo2:.0f}", 'Temp': f"{temp:.1f}",
                'HR_st': hr_status, 'SpO2_st': spo2_status, 'Temp_st': temp_status,
            })
            st.session_state.alert_history = st.session_state.alert_history[:50]
        st.session_state.prev_status = escalated

led_color = escalated


# ----------------------------------------------------------------------------------
# Header + status bar
# ----------------------------------------------------------------------------------
st.markdown("""
<div style="text-align: center; padding: 6px 0 12px 0;">
    <h1 style="font-family:'Inter',sans-serif; font-size:2.35rem; font-weight:700; color:#0f172a; margin:0;">
        🩺 Health Monitoring System</h1>
</div>
""", unsafe_allow_html=True)

dev_text = "ONLINE" if st.session_state.device_online else "OFFLINE"
dev_color = "#16a34a" if st.session_state.device_online else "#dc2626"
src_text = "ESP32 (direct)"
overall_color = STATUS_COLORS[escalated]

st.markdown(f"""
<div style="display:flex; justify-content:space-around; align-items:center; background:#ffffff;
     border:1px solid #e2e8f0; border-radius:10px; padding:14px 20px; margin-bottom:14px;
     box-shadow:0 1px 3px rgba(15,23,42,0.06);">
    <div style="text-align:center;">
        <span style="color:#64748b; font-size:0.75rem; text-transform:uppercase; letter-spacing:0.5px;">Device</span>
        <div style="color:{dev_color}; font-weight:600;">{dev_text}</div></div>
    <div style="width:1px; height:36px; background:#e2e8f0;"></div>
    <div style="text-align:center;">
        <span style="color:#64748b; font-size:0.75rem; text-transform:uppercase; letter-spacing:0.5px;">Source</span>
        <div style="color:#0f172a; font-weight:600;">{src_text}</div></div>
    <div style="width:1px; height:36px; background:#e2e8f0;"></div>
    <div style="text-align:center;">
        <span style="color:#64748b; font-size:0.75rem; text-transform:uppercase; letter-spacing:0.5px;">Readings</span>
        <div style="color:#0f172a; font-weight:600;">{st.session_state.readings_count}</div></div>
    <div style="width:1px; height:36px; background:#e2e8f0;"></div>
    <div style="text-align:center;">
        <span style="color:#64748b; font-size:0.75rem; text-transform:uppercase; letter-spacing:0.5px;">Last update</span>
        <div style="color:#0f172a; font-weight:600;">{st.session_state.last_update.strftime('%H:%M:%S')}</div></div>
    <div style="width:1px; height:36px; background:#e2e8f0;"></div>
    <div style="text-align:center;">
        <span style="color:#64748b; font-size:0.75rem; text-transform:uppercase; letter-spacing:0.5px;">Overall</span>
        <div style="color:{overall_color}; font-weight:600;">{escalated}</div></div>
</div>
""", unsafe_allow_html=True)


# ----------------------------------------------------------------------------------
# Tabs
# ----------------------------------------------------------------------------------
tab1, tab2, tab3, tab4 = st.tabs(["◉ Live Monitor", "▦ Analytics", "◎ Controls", "☰ Event Log"])

with tab1:
    if offline:
        st.error(f"🔴 Device offline — no readings. Last seen {st.session_state.last_update.strftime('%H:%M:%S')}. "
                 f"Showing last known values (frozen).")
    elif escalated == 'ALERT':
        st.error(f"🚨 ALERT — abnormal vitals sustained ≥{PERSISTENCE}s. Buzzer & LED triggered.")
    elif escalated == 'WARNING':
        st.warning("⚠️ Warning — vitals outside normal range. Monitoring.")
    else:
        st.success("✅ All vitals within normal range.")

    st.subheader("Live Vitals")
    c1, c2, c3 = st.columns(3)
    with c1:
        st.plotly_chart(create_gauge(hr, "Heart Rate (MAX30102)", "BPM", 0, 160, hr_status,
                                     t['hr_low_warn'], t['hr_high_warn'], normal_color='#eab308'), use_container_width=True)
    with c2:
        st.plotly_chart(create_gauge(spo2, "SpO₂ (MAX30102)", "%", 80, 100, spo2_status,
                                     t['spo2_warn'], 100), use_container_width=True)
    with c3:
        st.plotly_chart(create_gauge(temp, "Body Temp (DS18B20)", "°C", 20, 41, temp_status,
                                     t['temp_low_warn'], t['temp_high_warn'], normal_color='#2563eb'), use_container_width=True)

    st.subheader("Actuators")
    a1, a2 = st.columns(2)

    def actuator_card(col, icon, name, on, on_label, off_label, accent):
        color = accent if on else '#94a3b8'
        bg = '#fef2f2' if (on and accent == '#dc2626') else ('#f0fdf4' if on else '#f8fafc')
        state = on_label if on else off_label
        col.markdown(f"""
        <div style="background:{bg}; border:1px solid #e2e8f0; border-left:4px solid {color};
             border-radius:10px; padding:16px 18px; box-shadow:none;">
            <div style="font-size:0.8rem; color:#64748b; text-transform:uppercase; letter-spacing:0.5px;">{icon} {name}</div>
            <div style="font-size:1.25rem; font-weight:600; color:{color}; margin-top:4px;">{state}</div>
        </div>""", unsafe_allow_html=True)

    actuator_card(a1, "🔊", "Buzzer", buzzer_on, "SOUNDING", "Off", '#dc2626')
    led_labels = {'NORMAL': ('GREEN', '#16a34a'), 'WARNING': ('YELLOW', '#f59e0b'), 'ALERT': ('RED', '#dc2626')}
    led_word, led_hex = led_labels[led_color]
    a2.markdown(f"""
    <div style="background:#f8fafc; border:1px solid #e2e8f0; border-left:4px solid {led_hex};
         border-radius:10px; padding:16px 18px; box-shadow:none;">
        <div style="font-size:0.8rem; color:#64748b; text-transform:uppercase; letter-spacing:0.5px;">💡 RGB LED</div>
        <div style="font-size:1.25rem; font-weight:600; color:{led_hex}; margin-top:4px;">{led_word}
            <span style="font-size:0.8rem; color:#94a3b8; font-weight:400;">· {st.session_state.led_brightness}%</span></div>
    </div>""", unsafe_allow_html=True)

with tab2:
    st.subheader("Vitals History")
    if os.path.isfile(DATA_PATH):
        df = pd.read_csv(DATA_PATH)
    else:
        df = pd.DataFrame(columns=['timestamp', 'hr', 'spo2', 'temp', 'status'])

    if len(df) == 0:
        st.info("No history yet. Enable **Live monitoring** to start logging vitals.")
    else:
        st.caption(f"{len(df)} readings logged.")
        m1, m2, m3, m4 = st.columns(4)
        m1.metric("Avg HR", f"{df['hr'].mean():.0f} BPM")
        m2.metric("Avg SpO₂", f"{df['spo2'].mean():.0f} %")
        m3.metric("Avg Temp", f"{df['temp'].mean():.1f} °C")
        m4.metric("Alerts logged", int((df['status'] == 'ALERT').sum()))

        tail = df.tail(300)

        def trend(col, title, color, yr=None):
            fig = go.Figure(go.Scatter(y=tail[col], mode='lines', line=dict(color=color, width=2), fill='tozeroy',
                                       fillcolor=f"rgba({int(color[1:3],16)},{int(color[3:5],16)},{int(color[5:7],16)},0.08)"))
            fig.update_layout(height=220, margin=dict(l=45, r=20, t=40, b=25),
                              title=dict(text=title, font=dict(size=13, color='#1e293b', family='Inter')),
                              paper_bgcolor='#ffffff', plot_bgcolor='#ffffff',
                              xaxis=dict(showticklabels=False, gridcolor='#e2e8f0'),
                              yaxis=dict(gridcolor='#e2e8f0', range=yr, tickfont=dict(color='#64748b', family='Inter')),
                              font=dict(color='#1e293b', family='Inter'))
            return fig

        st.plotly_chart(trend('hr', 'Heart Rate (BPM)', '#ef4444'), use_container_width=True)
        cc1, cc2 = st.columns(2)
        cc1.plotly_chart(trend('spo2', 'SpO₂ (%)', '#2563eb', [80, 101]), use_container_width=True)
        cc2.plotly_chart(trend('temp', 'Body Temp (°C)', '#f59e0b'), use_container_width=True)

with tab3:
    st.subheader("Remote Controls")
    st.caption("Commands are sent directly to the ESP32 over HTTP.")
    cc1, cc2 = st.columns(2)
    if cc1.button("🔔 Test alert (3s)", use_container_width=True):
        st.toast("Test alert sent to device" if esp_cmd({'test': 1}) else "Device unreachable")
    if cc2.button("📍 Find my wearable (10s)", use_container_width=True):
        st.toast("Locating wearable on device" if esp_cmd({'find': 1}) else "Device unreachable")
    st.caption("Silent mode is in the sidebar.")
    st.slider("💡 LED brightness", 0, 100, key='led_brightness')

    if st.button("📤 Push brightness settings to device", use_container_width=True):
        ok = esp_cmd({
            'silent': 1 if st.session_state.silent_mode else 0,
            'brightness': st.session_state.led_brightness,
            'hr_low_alert': st.session_state.hr_low_alert,
            'hr_high_alert': st.session_state.hr_high_alert,
            'spo2_alert': st.session_state.spo2_alert,
            'temp_high_alert': st.session_state.temp_high_alert,
        })
        st.toast("Settings pushed to device" if ok else "Device unreachable")

    st.divider()
    st.subheader("Alert Thresholds")
    st.caption("Live-tunable. Use the push button above to apply them to the device.")
    h1, h2 = st.columns(2)
    with h1:
        st.markdown("**Heart Rate (BPM)**")
        st.slider("HR low alert", 20, 60, key='hr_low_alert')
        st.slider("HR low warning", 30, 70, key='hr_low_warn')
        st.slider("HR high warning", 80, 130, key='hr_high_warn')
        st.slider("HR high alert", 100, 180, key='hr_high_alert')
    with h2:
        st.markdown("**SpO₂ (%)**")
        st.slider("SpO₂ warning below", 90, 99, key='spo2_warn')
        st.slider("SpO₂ alert below", 80, 95, key='spo2_alert')
        st.markdown("**Body Temp (°C)**")
        st.slider("Temp high warning", 37.0, 39.0, key='temp_high_warn', step=0.1)
        st.slider("Temp high alert", 37.5, 41.0, key='temp_high_alert', step=0.1)

with tab4:
    st.subheader("Alert Event Log")
    if len(st.session_state.alert_history) == 0:
        st.info("No alerts recorded this session.")
    else:
        st.dataframe(pd.DataFrame(st.session_state.alert_history), use_container_width=True, hide_index=True)

    st.divider()
    if os.path.isfile(DATA_PATH):
        with open(DATA_PATH) as f:
            st.download_button("⬇️ Download vitals_log.csv", data=f.read(),
                               file_name=f"vitals_{datetime.now().strftime('%Y%m%d_%H%M%S')}.csv",
                               mime="text/csv")


# ----------------------------------------------------------------------------------
# Live refresh (~1 Hz). Widgets stay responsive between reruns.
# ----------------------------------------------------------------------------------
if st.session_state.live:
    time.sleep(st.session_state.refresh_s)
    st.rerun()
