#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod single_instance;

use std::io::{Cursor, Read};
use std::thread;
use std::time::{Duration, Instant};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex; 
use std::env; 
use std::collections::HashMap;
use tauri::menu::{Menu, MenuItem};
use tauri::tray::{TrayIconBuilder, TrayIconEvent, MouseButton, MouseButtonState};
use tauri::{Emitter, Manager, WindowEvent, Size, LogicalSize}; 
use sysinfo::{System, Disks, Networks}; 
use serialport::{SerialPort, SerialPortType};
use tauri_plugin_autostart::ManagerExt;
use mdns_sd::{ServiceDaemon, ServiceEvent};
use mac_address::get_mac_address;
use any_ascii::any_ascii;
#[cfg(not(target_os = "macos"))]
use futures::StreamExt;
#[cfg(not(target_os = "macos"))]
use nowhear::{MediaEvent, MediaSourceBuilder, MediaSource};

// Main Loop
const LOOP_INTERVAL_MS: u64 = 1000;          // Base speed of the main background loop

// Wi-Fi Telemetry & Connection
const WIFI_THROTTLE_TICKS: i32 = 3;         // 3 ticks * 1000ms = 3 seconds. Prevents overloading the ESP32's sync web server
const MAX_WIFI_FAILURES: i32 = 5;           // Consecutive failed HTTP requests before dropping connection and rescanning
const HTTP_REQUEST_TIMEOUT_MS: u64 = 2500;
const PAIRED_RETRY_COOLDOWN_SEC: u64 = 15;
const USB_PROBE_INTERVAL_TICKS: i32 = 10;   // While on Wi-Fi, look for a Tinytosh on USB every 10 seconds and switch to it
const USB_PROBE_TIMEOUT_TICKS: i32 = 5;     // How long a USB probe waits for the SYS_UPDATE handshake
const USB_PROBE_RETRY_SEC: u64 = 30;        // Don't re-probe a port that didn't answer for this long
const USB_RECONNECT_COOLDOWN_SEC: u64 = 60; // Ask a silent Tinytosh to re-connect its USB at most once a minute per port
const ESPRESSIF_USB_VID: u16 = 0x303A;

// Tray Icon Badge
const TRAY_ID: &str = "main";
const TRAY_BADGE_DIAMETER: f32 = 0.46;
const TRAY_BADGE_GAP: f32 = 0.06;
const TRAY_BADGE_RING: f32 = 0.11;
const TRAY_GREEN: [u8; 3] = [52, 199, 89];
const TRAY_AMBER: [u8; 3] = [255, 159, 10];
const TRAY_GRAY: [u8; 3] = [142, 142, 147];

// Global Delays & Timeouts
const FETCH_CONFIG_TIMEOUT_SEC: u64 = 5;    
const SAVE_CONFIG_TIMEOUT_SEC: u64 = 15;    
const CONFIG_IMPORT_TIMEOUT_SEC: u64 = 15;
const OTA_CHECK_TIMEOUT_SEC: u64 = 70;
const OTA_FLASH_TIMEOUT_SEC: u64 = 240;
const MAX_CONFIG_IMPORT_BYTES: usize = 8192;
const MAX_OTA_UPLOAD_BYTES: usize = 2_097_152;

const SERIAL_BAUD_RATE: u32 = 115_200;      
const SERIAL_TIMEOUT_MS: u64 = 100;         
const SERIAL_CHUNK_SIZE: usize = 64;        
const SERIAL_CHUNK_DELAY_MS: u64 = 5;       
const SERIAL_CMD_DELAY_MS: u64 = 150;       
const SERIAL_READ_BUFFER_SIZE: usize = 1024;
const MAX_SERIAL_BUFFER_SIZE: usize = 16384;

const FETCH_CONFIG_MAX_RETRIES: i32 = 30;   
const FETCH_CONFIG_RETRY_DELAY_MS: u64 = 100; 

const WINDOW_MIN_WIDTH: f64 = 450.0;        
const WINDOW_MIN_HEIGHT: f64 = 450.0;       

// Structs

struct QueuedCommand {
    connection_id: u64,
    port_name: String,
    payload: String,
}

struct AppState {
    stats: Mutex<String>,
    port: Mutex<Option<Box<dyn SerialPort>>>,
    active_port_name: Mutex<String>,
    active_device_id: Mutex<String>,
    active_device_ip: Mutex<String>,
    connection_id: Mutex<u64>,
    ota_busy: AtomicBool,
    manual_disconnect: Mutex<bool>,
    status_msg: Mutex<String>, 
    discovered_wifi: Mutex<HashMap<String, String>>,
    target_wifi_ip: Mutex<String>,
    command_queue: Mutex<Vec<QueuedCommand>>,
    serial_buffer: Mutex<Vec<u8>>,
    latest_config: Mutex<String>,
    latest_save_ack: Mutex<Option<String>>,
    user_selected_port: Mutex<String>, 
    media_info: Mutex<MediaStats>,
    device_logs: Mutex<Vec<String>>,
    log_reading_enabled: Mutex<bool>,
    tray_lang_ru: AtomicBool,
}

fn drain_serial_lines(buf: &mut Vec<u8>) -> Vec<String> {
    let mut lines = Vec::new();
    while let Some(newline_offset) = buf.iter().position(|&b| b == b'\n') {
        let raw_line: Vec<u8> = buf.drain(..=newline_offset).collect();
        let line = String::from_utf8_lossy(&raw_line).trim().to_string();
        lines.push(line);
    }
    if buf.len() > MAX_SERIAL_BUFFER_SIZE {
        buf.clear();
    }
    lines
}

fn extract_device_id_from_json(json_str: &str) -> Option<String> {
    let val: serde_json::Value = serde_json::from_str(json_str).ok()?;
    let id = val.get("config")?.get("network")?.get("device_id")?.as_str()?;
    let trimmed = id.trim();
    if trimmed.is_empty() {
        None
    } else {
        Some(trimmed.to_lowercase())
    }
}

fn extract_ip_from_json(json_str: &str) -> Option<String> {
    let val: serde_json::Value = serde_json::from_str(json_str).ok()?;
    let ip = val.get("config")?.get("network")?.get("ip_address")?.as_str()?;
    let trimmed = ip.trim();
    if trimmed.is_empty() || trimmed == "0.0.0.0" || trimmed == "--" {
        None
    } else {
        Some(trimmed.to_string())
    }
}

fn sanitize_backup_filename(device_id: &str) -> String {
    let safe: String = device_id
        .chars()
        .filter(|c| c.is_ascii_alphanumeric() || *c == '-' || *c == '_')
        .collect();
    let prefix = if safe.is_empty() { "tinytosh" } else { &safe };
    format!("{}-config.json", prefix)
}

fn extract_config_for_backup(json_str: &str) -> Result<String, String> {
    let val: serde_json::Value = serde_json::from_str(json_str)
        .map_err(|_| "Invalid device config JSON".to_string())?;
    let cfg = match val.get("config") {
        Some(c) if c.is_object() => c,
        _ if val.is_object() => &val,
        _ => return Err("Device config is unavailable".to_string()),
    };
    serde_json::to_string_pretty(cfg).map_err(|e| e.to_string())
}

fn validate_import_config_json(raw_json: &str) -> Result<String, String> {
    let trimmed = raw_json.trim();
    if trimmed.len() < 2 || trimmed.len() > MAX_CONFIG_IMPORT_BYTES {
        return Err("Invalid file size".to_string());
    }
    let val: serde_json::Value = serde_json::from_str(trimmed)
        .map_err(|_| "Invalid JSON".to_string())?;
    let root = val.as_object().ok_or_else(|| "Invalid JSON".to_string())?;
    let cfg_obj = match root.get("config").and_then(|v| v.as_object()) {
        Some(inner) => inner,
        None => root,
    };

    const KNOWN_SECTIONS: &[&str] = &[
        "hardware", "general", "theme", "night", "screens", "calendar",
        "weather", "aqi", "daylight", "moon", "iss", "flight",
        "population", "stocks", "crypto", "currency", "printer",
    ];
    let has_known_section = KNOWN_SECTIONS
        .iter()
        .any(|sec| cfg_obj.get(*sec).map(|v| v.is_object()).unwrap_or(false));
    if !has_known_section {
        return Err("Not a Tinytosh config file".to_string());
    }

    serde_json::to_string(cfg_obj).map_err(|e| e.to_string())
}

fn ureq_response_to_body(res: Result<ureq::Response, ureq::Error>) -> Result<(u16, String), String> {
    match res {
        Ok(resp) => {
            let status = resp.status();
            let body = resp.into_string().map_err(|e| e.to_string())?;
            Ok((status, body))
        }
        Err(ureq::Error::Status(status, resp)) => {
            let body = resp.into_string().unwrap_or_default();
            Ok((status, body))
        }
        Err(ureq::Error::Transport(err)) => Err(err.to_string()),
    }
}

fn parse_ota_json_response(status: u16, body: &str) -> Result<serde_json::Value, String> {
    let parsed = serde_json::from_str::<serde_json::Value>(body).ok();
    if let Some(ref val) = parsed {
        if let Some(err_msg) = val.get("error").and_then(|v| v.as_str()) {
            if !err_msg.trim().is_empty() {
                return Err(err_msg.to_string());
            }
        }
        if status >= 200 && status < 300 {
            if val.get("ok").and_then(|v| v.as_bool()) == Some(false) {
                return Err(format!("HTTP {}", status));
            }
            return Ok(val.clone());
        }
    }
    Err(format!("HTTP {}", status))
}

fn resolve_device_http_ip(state: &AppState) -> Option<String> {
    let target_ip = state.target_wifi_ip.lock().unwrap().trim().to_string();
    if !target_ip.is_empty() && target_ip != "0.0.0.0" && target_ip != "--" {
        return Some(target_ip);
    }
    let active_ip = state.active_device_ip.lock().unwrap().trim().to_string();
    if !active_ip.is_empty() && active_ip != "0.0.0.0" && active_ip != "--" {
        return Some(active_ip);
    }
    let dev_id = state.active_device_id.lock().unwrap().trim().to_lowercase();
    if !dev_id.is_empty() {
        let wifi = state.discovered_wifi.lock().unwrap();
        if let Some((ip, _)) = wifi.iter().find(|(_, name)| name.trim().eq_ignore_ascii_case(&dev_id)) {
            if !ip.trim().is_empty() {
                return Some(ip.trim().to_string());
            }
        }
    }
    None
}

fn verify_expected_device(state: &AppState, expected_device_id: &Option<String>) -> Result<(), String> {
    if let Some(expected_raw) = expected_device_id {
        let expected = expected_raw.trim().to_lowercase();
        let current = state.active_device_id.lock().unwrap().clone();
        if !expected.is_empty() && (current.is_empty() || current != expected) {
            return Err(format!("Connected device changed ({} -> {})", expected, current));
        }
    }
    Ok(())
}

struct OtaBusyGuard<'a> {
    flag: &'a AtomicBool,
}

impl<'a> OtaBusyGuard<'a> {
    fn acquire(flag: &'a AtomicBool) -> Result<Self, String> {
        if flag.compare_exchange(false, true, Ordering::SeqCst, Ordering::SeqCst).is_err() {
            return Err("Another OTA operation is already in progress".to_string());
        }
        Ok(Self { flag })
    }
}

impl Drop for OtaBusyGuard<'_> {
    fn drop(&mut self) {
        self.flag.store(false, Ordering::SeqCst);
    }
}

struct ProgressReader {
    inner: Cursor<Vec<u8>>,
    total: usize,
    sent: usize,
    last_percent: u8,
    app: tauri::AppHandle,
}

impl ProgressReader {
    fn new(data: Vec<u8>, app: tauri::AppHandle) -> Self {
        let total = data.len();
        Self {
            inner: Cursor::new(data),
            total,
            sent: 0,
            last_percent: 0,
            app,
        }
    }
}

impl Read for ProgressReader {
    fn read(&mut self, buf: &mut [u8]) -> std::io::Result<usize> {
        let max_chunk = buf.len().min(8192);
        let n = self.inner.read(&mut buf[..max_chunk])?;
        if n > 0 && self.total > 0 {
            self.sent = self.sent.saturating_add(n);
            let percent = ((self.sent.saturating_mul(100)) / self.total).min(100) as u8;
            if percent != self.last_percent {
                self.last_percent = percent;
                let _ = self.app.emit("ota-upload-progress", percent);
            }
        }
        Ok(n)
    }
}

fn should_auto_switch_to_usb(wifi_device_id: &str, usb_device_id: Option<&str>) -> bool {
    let wifi_id = wifi_device_id.trim();
    if wifi_id.is_empty() {
        return false;
    }
    match usb_device_id {
        Some(usb_id) => !usb_id.trim().is_empty() && usb_id.trim().eq_ignore_ascii_case(wifi_id),
        None => false,
    }
}

fn next_connection_id(state: &AppState) -> u64 {
    let mut cid = state.connection_id.lock().unwrap();
    *cid = cid.wrapping_add(1);
    *cid
}

fn parse_save_ack(line: &str) -> Option<&str> {
    let rest = line.strip_prefix("SAVE_ACK:")?.trim();
    if rest.is_empty() {
        None
    } else {
        Some(rest)
    }
}

fn reset_connection_session(state: &AppState) -> u64 {
    let next_id = next_connection_id(state);
    state.command_queue.lock().unwrap().clear();
    state.serial_buffer.lock().unwrap().clear();
    state.latest_config.lock().unwrap().clear();
    *state.latest_save_ack.lock().unwrap() = None;
    *state.active_device_id.lock().unwrap() = String::new();
    *state.active_device_ip.lock().unwrap() = String::new();
    next_id
}

fn take_commands_for_session(queue: &mut Vec<QueuedCommand>, conn_id: u64, active_port: &str) -> Vec<String> {
    let mut matching = Vec::new();
    for cmd in queue.drain(..) {
        if cmd.connection_id == conn_id && cmd.port_name == active_port {
            matching.push(cmd.payload);
        }
    }
    matching
}

#[derive(serde::Serialize, Clone, Default)]
struct MediaStats {
    media_status: String,
    media_name: String,
    media_author: String,
    media_album: String,
}

#[derive(serde::Serialize)]
struct BridgeStats {
    pc_id: String,
    cpu_percent: f32,
    net_down_kb: u64, 
    mem_percent: f64,
    disk_percent: u64,
    #[serde(flatten)]
    media: MediaStats,
}

#[derive(serde::Serialize)]
struct PortStatus {
    ports: Vec<String>,
    connected: Option<String>,
    status_text: String,
    target_ip: String,
}

#[derive(serde::Serialize)]
struct ExportConfigResult {
    filename: String,
    content: String,
}

#[derive(serde::Serialize)]
struct ImportConfigResult {
    rebooting: bool,
    via: String,
}

// Commands

#[tauri::command]
fn set_autostart(app: tauri::AppHandle, enable: bool) -> Result<(), String> {
    let autostart_manager = app.autolaunch();
    if enable {
        autostart_manager.enable().map_err(|e| e.to_string())?;
    } else {
        autostart_manager.disable().map_err(|e| e.to_string())?;
    }
    Ok(())
}

#[tauri::command]
fn check_autostart(app: tauri::AppHandle) -> bool {
    app.autolaunch().is_enabled().unwrap_or(false)
}

#[tauri::command]
fn get_stats(state: tauri::State<AppState>) -> String {
    state.stats.lock().unwrap().clone()
}

#[tauri::command]
fn get_ports(state: tauri::State<AppState>) -> PortStatus {
    let mut ports: Vec<String> = serialport::available_ports()
        .map(|p| p.into_iter().map(|x| format!("Serial: {}", x.port_name)).collect())
        .unwrap_or(vec![]);
    
    let active = state.active_port_name.lock().unwrap().clone();
    
    if !active.is_empty() && !active.starts_with("WiFi:") && !ports.contains(&active) {
        ports.insert(0, active.clone());
    }
    
    let wifi_devices = state.discovered_wifi.lock().unwrap();
    for (ip, name) in wifi_devices.iter() {
        ports.push(format!("WiFi: {} ({})", name, ip));
    }
    
    let connected = if active.is_empty() { None } else { Some(active) };
    let status_text = state.status_msg.lock().unwrap().clone();
    let target_ip = state.target_wifi_ip.lock().unwrap().clone();
    
    PortStatus { ports, connected, status_text, target_ip }
}

#[tauri::command]
fn get_logs(state: tauri::State<AppState>) -> Vec<String> {
    let mut l = state.device_logs.lock().unwrap();
    let cp = l.clone();
    l.clear();
    cp
}

#[tauri::command]
fn toggle_logging(state: tauri::State<AppState>, enable: bool) {
    *state.log_reading_enabled.lock().unwrap() = enable;
    if !enable {
        state.device_logs.lock().unwrap().clear();
    }
}

#[tauri::command]
async fn toggle_connection(app: tauri::AppHandle, port_name: String) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let mut manual_guard = state.manual_disconnect.lock().unwrap();
        let mut user_port_guard = state.user_selected_port.lock().unwrap();

        if port_name.is_empty() {
            *manual_guard = true;
            *user_port_guard = String::new();
            *state.active_port_name.lock().unwrap() = String::new();
            *state.target_wifi_ip.lock().unwrap() = String::new();
            if let Ok(mut port_lock) = state.port.lock() { *port_lock = None; }
            reset_connection_session(&state);
            *state.status_msg.lock().unwrap() = "⏸️ Disconnected".to_string();
            Ok("Disconnected".to_string())
        } else {
            *manual_guard = false;
            next_connection_id(&state);
            state.command_queue.lock().unwrap().clear();
            *state.status_msg.lock().unwrap() = format!("⚪ Connecting to {}...", port_name);
            *user_port_guard = port_name;
            Ok("Connecting...".to_string())
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn fetch_device_data(app: tauri::AppHandle, status_only: Option<bool>) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let active = state.active_port_name.lock().unwrap().clone();
        let conn_id = *state.connection_id.lock().unwrap();
        
        if active.starts_with("WiFi:") {
            let ip = state.target_wifi_ip.lock().unwrap().clone();
            if ip.is_empty() { return Err("No IP".into()); }
            let url = if status_only.unwrap_or(false) {
                format!("http://{}/update?mode=status", ip)
            } else {
                format!("http://{}/update", ip)
            };
            
            let agent = ureq::builder().timeout(Duration::from_secs(FETCH_CONFIG_TIMEOUT_SEC)).build();
            match agent.get(&url).call() {
                Ok(response) => {
                    let body = response.into_string().map_err(|e| e.to_string())?;
                    if *state.connection_id.lock().unwrap() != conn_id {
                        return Err("Connection changed".into());
                    }
                    if let Some(dev_id) = extract_device_id_from_json(&body) {
                        *state.active_device_id.lock().unwrap() = dev_id;
                    }
                    if let Some(dev_ip) = extract_ip_from_json(&body) {
                        *state.active_device_ip.lock().unwrap() = dev_ip;
                    }
                    Ok(body)
                }
                Err(e) => Err(e.to_string())
            }
        } else if active.starts_with("Serial:") {
            state.latest_config.lock().unwrap().clear();
            state.command_queue.lock().unwrap().push(QueuedCommand {
                connection_id: conn_id,
                port_name: active.clone(),
                payload: "GET_UPDATE\n".to_string(),
            });
            
            for _ in 0..FETCH_CONFIG_MAX_RETRIES {
                if *state.connection_id.lock().unwrap() != conn_id {
                    return Err("Connection changed".into());
                }
                let cfg = state.latest_config.lock().unwrap().clone();
                if !cfg.is_empty() { return Ok(cfg); }
                thread::sleep(Duration::from_millis(FETCH_CONFIG_RETRY_DELAY_MS));
            }
            state.command_queue.lock().unwrap().retain(|cmd| {
                !(cmd.connection_id == conn_id && cmd.port_name == active && cmd.payload == "GET_UPDATE\n")
            });
            Err("Serial timeout".into())
        } else {
            Err("Not connected".into())
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn save_device_settings(
    app: tauri::AppHandle,
    json_payload: String,
    expected_device_id: Option<String>,
) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let conn_id = *state.connection_id.lock().unwrap();
        let active = state.active_port_name.lock().unwrap().clone();
        let current = state.active_device_id.lock().unwrap().clone();

        if let Some(expected_raw) = expected_device_id {
            let expected = expected_raw.trim().to_lowercase();
            if !expected.is_empty() && (current.is_empty() || current != expected) {
                return Err(format!("Connected device changed ({} -> {})", expected, current));
            }
        }
        if *state.connection_id.lock().unwrap() != conn_id {
            return Err("Connection changed".into());
        }
        
        if active.starts_with("WiFi:") {
            let ip = state.target_wifi_ip.lock().unwrap().clone();
            if ip.is_empty() { return Err("No IP".into()); }
            
            let agent = ureq::builder().timeout(Duration::from_secs(SAVE_CONFIG_TIMEOUT_SEC)).build();
            let lang_only: Option<String> = serde_json::from_str::<serde_json::Value>(&json_payload)
                .ok()
                .and_then(|v| {
                    let root = v.as_object()?;
                    if root.len() != 1 { return None; }
                    let gen = root.get("general")?.as_object()?;
                    if gen.len() != 1 { return None; }
                    gen.get("ui_lang")?.as_str().map(|s| s.to_string())
                });

            if let Some(lang) = lang_only {
                let url = format!("http://{}/lang", ip);
                let body = serde_json::json!({ "ui_lang": lang }).to_string();
                match agent.post(&url).set("Content-Type", "application/json").send_string(&body) {
                    Ok(_) => Ok("Success".into()),
                    Err(e) => Err(e.to_string())
                }
            } else {
                let url = format!("http://{}/save", ip);
                match agent.post(&url).set("Content-Type", "application/json").send_string(&json_payload) {
                    Ok(_) => Ok("Success".into()),
                    Err(e) => Err(e.to_string())
                }
            }
        } else if active.starts_with("Serial:") {
            let cmd_payload = format!("SAVE_CFG:{}\n", json_payload);
            *state.latest_save_ack.lock().unwrap() = None;
            state.command_queue.lock().unwrap().push(QueuedCommand {
                connection_id: conn_id,
                port_name: active.clone(),
                payload: cmd_payload.clone(),
            });

            let max_wait_steps = (SAVE_CONFIG_TIMEOUT_SEC * 1000) / 50;
            for _ in 0..max_wait_steps {
                if *state.connection_id.lock().unwrap() != conn_id
                    || *state.active_port_name.lock().unwrap() != active
                {
                    return Err("Connection changed".into());
                }
                if let Some(ack) = state.latest_save_ack.lock().unwrap().take() {
                    if ack.eq_ignore_ascii_case("OK") {
                        return Ok("Saved via Serial".into());
                    }
                    return Err(format!("Device failed to save config ({})", ack));
                }
                thread::sleep(Duration::from_millis(50));
            }

            let mut queue = state.command_queue.lock().unwrap();
            let before_len = queue.len();
            queue.retain(|cmd| {
                !(cmd.connection_id == conn_id && cmd.port_name == active && cmd.payload == cmd_payload)
            });
            if queue.len() < before_len {
                Err("Serial save timeout".into())
            } else {
                // Backward compatibility: older firmware without SAVE_ACK already received the command
                Ok("Sent via Serial".into())
            }
        } else {
            Err("Not connected".into())
        }
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn export_device_config(
    app: tauri::AppHandle,
    expected_device_id: Option<String>,
) -> Result<ExportConfigResult, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let active = state.active_port_name.lock().unwrap().clone();
        if active.is_empty() {
            return Err("Not connected".into());
        }
        verify_expected_device(&state, &expected_device_id)?;

        let dev_id = state.active_device_id.lock().unwrap().clone();
        let filename = sanitize_backup_filename(&dev_id);

        if let Some(ip) = resolve_device_http_ip(&state) {
            let url = format!("http://{}/config/export", ip);
            let agent = ureq::builder()
                .timeout(Duration::from_secs(FETCH_CONFIG_TIMEOUT_SEC))
                .build();
            if let Ok((status, body)) = ureq_response_to_body(agent.get(&url).call()) {
                if status >= 200 && status < 300 && !body.trim().is_empty() {
                    return Ok(ExportConfigResult { filename, content: body });
                }
            }
        }

        let latest = state.latest_config.lock().unwrap().clone();
        if !latest.is_empty() {
            let content = extract_config_for_backup(&latest)?;
            return Ok(ExportConfigResult { filename, content });
        }

        Err("Device config is not loaded yet".into())
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn import_device_config(
    app: tauri::AppHandle,
    raw_json: String,
    expected_device_id: Option<String>,
) -> Result<ImportConfigResult, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let conn_id = *state.connection_id.lock().unwrap();
        let active = state.active_port_name.lock().unwrap().clone();
        if active.is_empty() {
            return Err("Not connected".into());
        }
        verify_expected_device(&state, &expected_device_id)?;
        let validated_cfg = validate_import_config_json(&raw_json)?;

        if *state.connection_id.lock().unwrap() != conn_id {
            return Err("Connection changed".into());
        }

        if let Some(ip) = resolve_device_http_ip(&state) {
            let url = format!("http://{}/config/import", ip);
            let agent = ureq::builder()
                .timeout(Duration::from_secs(CONFIG_IMPORT_TIMEOUT_SEC))
                .build();
            let (status, body) = ureq_response_to_body(
                agent
                    .post(&url)
                    .set("Content-Type", "application/json")
                    .set("Connection", "close")
                    .send_string(&validated_cfg),
            )?;
            parse_ota_json_response(status, &body)?;
            return Ok(ImportConfigResult {
                rebooting: true,
                via: "http".to_string(),
            });
        }

        if active.starts_with("Serial:") {
            let cmd_payload = format!("SAVE_CFG:{}\n", validated_cfg);
            *state.latest_save_ack.lock().unwrap() = None;
            state.command_queue.lock().unwrap().push(QueuedCommand {
                connection_id: conn_id,
                port_name: active.clone(),
                payload: cmd_payload.clone(),
            });

            let max_wait_steps = (SAVE_CONFIG_TIMEOUT_SEC * 1000) / 50;
            for _ in 0..max_wait_steps {
                if *state.connection_id.lock().unwrap() != conn_id
                    || *state.active_port_name.lock().unwrap() != active
                {
                    return Err("Connection changed".into());
                }
                if let Some(ack) = state.latest_save_ack.lock().unwrap().take() {
                    if ack.eq_ignore_ascii_case("OK") {
                        return Ok(ImportConfigResult {
                            rebooting: false,
                            via: "usb".to_string(),
                        });
                    }
                    return Err(format!("Device failed to save config ({})", ack));
                }
                thread::sleep(Duration::from_millis(50));
            }

            let mut queue = state.command_queue.lock().unwrap();
            let before_len = queue.len();
            queue.retain(|cmd| {
                !(cmd.connection_id == conn_id && cmd.port_name == active && cmd.payload == cmd_payload)
            });
            if queue.len() < before_len {
                return Err("Serial import timeout".into());
            }
            return Ok(ImportConfigResult {
                rebooting: false,
                via: "usb".to_string(),
            });
        }

        Err("Device is not reachable over Wi-Fi".into())
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn ota_check_updates(
    app: tauri::AppHandle,
    expected_device_id: Option<String>,
) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let active = state.active_port_name.lock().unwrap().clone();
        if active.is_empty() {
            return Err("Not connected".into());
        }
        verify_expected_device(&state, &expected_device_id)?;
        let _guard = OtaBusyGuard::acquire(&state.ota_busy)?;

        let ip = resolve_device_http_ip(&state)
            .ok_or_else(|| "Device Wi-Fi IP is unavailable (connect Tinytosh to Wi-Fi for OTA)".to_string())?;
        let url = format!("http://{}/ota/check", ip);
        let agent = ureq::builder()
            .timeout(Duration::from_secs(OTA_CHECK_TIMEOUT_SEC))
            .build();
        let (status, body) = ureq_response_to_body(
            agent.get(&url).set("Connection", "close").call(),
        )?;
        let parsed = parse_ota_json_response(status, &body)?;
        serde_json::to_string(&parsed).map_err(|e| e.to_string())
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn ota_install_github(
    app: tauri::AppHandle,
    url: String,
    expected_device_id: Option<String>,
) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<AppState>();
        let active = state.active_port_name.lock().unwrap().clone();
        if active.is_empty() {
            return Err("Not connected".into());
        }
        verify_expected_device(&state, &expected_device_id)?;
        let _guard = OtaBusyGuard::acquire(&state.ota_busy)?;

        let ip = resolve_device_http_ip(&state)
            .ok_or_else(|| "Device Wi-Fi IP is unavailable (connect Tinytosh to Wi-Fi for OTA)".to_string())?;
        let endpoint = format!("http://{}/ota/github", ip);
        let payload = serde_json::json!({ "url": url }).to_string();
        let agent = ureq::builder()
            .timeout(Duration::from_secs(OTA_FLASH_TIMEOUT_SEC))
            .build();
        let (status, body) = ureq_response_to_body(
            agent
                .post(&endpoint)
                .set("Content-Type", "application/json")
                .set("Connection", "close")
                .send_string(&payload),
        )?;
        let parsed = parse_ota_json_response(status, &body)?;
        serde_json::to_string(&parsed).map_err(|e| e.to_string())
    })
    .await
    .map_err(|e| e.to_string())?
}

#[tauri::command]
async fn ota_upload_firmware(
    app: tauri::AppHandle,
    firmware_bytes: Vec<u8>,
    expected_device_id: Option<String>,
) -> Result<String, String> {
    tauri::async_runtime::spawn_blocking(move || {
        if firmware_bytes.is_empty() {
            return Err("Please select a .bin file first.".into());
        }
        if firmware_bytes.len() > MAX_OTA_UPLOAD_BYTES {
            return Err("The firmware file does not fit in the OTA partition.".into());
        }

        let state = app.state::<AppState>();
        let active = state.active_port_name.lock().unwrap().clone();
        if active.is_empty() {
            return Err("Not connected".into());
        }
        verify_expected_device(&state, &expected_device_id)?;
        let _guard = OtaBusyGuard::acquire(&state.ota_busy)?;

        let ip = resolve_device_http_ip(&state)
            .ok_or_else(|| "Device Wi-Fi IP is unavailable (connect Tinytosh to Wi-Fi for OTA)".to_string())?;
        let endpoint = format!("http://{}/ota/upload", ip);
        let content_len = firmware_bytes.len().to_string();
        let reader = ProgressReader::new(firmware_bytes, app.clone());
        let agent = ureq::builder()
            .timeout(Duration::from_secs(OTA_FLASH_TIMEOUT_SEC))
            .build();
        let _ = app.emit("ota-upload-progress", 0u8);
        let (status, body) = ureq_response_to_body(
            agent
                .post(&endpoint)
                .set("Content-Type", "application/octet-stream")
                .set("Content-Length", &content_len)
                .set("Connection", "close")
                .send(reader),
        )?;
        let parsed = parse_ota_json_response(status, &body)?;
        let _ = app.emit("ota-upload-progress", 100u8);
        serde_json::to_string(&parsed).map_err(|e| e.to_string())
    })
    .await
    .map_err(|e| e.to_string())?
}

fn find_usb_candidates() -> Vec<String> {
    let mut candidates = Vec::new();
    for p in serialport::available_ports().unwrap_or(vec![]) {
        let name = p.port_name.to_lowercase();
        if name.contains("bluetooth") || name.contains("bt-") || name.contains("incoming") || name.contains("wlan") { continue; }
        let product = match &p.port_type { SerialPortType::UsbPort(info) => info.product.clone().unwrap_or_default().to_lowercase(), _ => String::new() };
        if name.contains("usb") || name.contains("acm") || name.contains("serial") || name.contains("jtag") || name.starts_with("com") ||
           product.contains("cp210") || product.contains("ch340") || product.contains("ch910") || product.contains("esp") {
            candidates.push(p.port_name.clone());
        }
    }
    candidates
}

fn wifi_ip_for_usb_port(port_name: &str, state: &AppState) -> Option<String> {
    let ports = serialport::available_ports().ok()?;
    let port = ports.into_iter().find(|p| p.port_name == port_name)?;
    let serial = match port.port_type {
        SerialPortType::UsbPort(info) if info.vid == ESPRESSIF_USB_VID => info.serial_number?,
        _ => return None,
    };
    let mac: String = serial.chars().filter(|c| c.is_ascii_hexdigit()).collect::<String>().to_lowercase();
    if mac.len() < 4 { return None; }
    let suffix = format!("-{}", &mac[mac.len() - 4..]);
    let wifi = state.discovered_wifi.lock().unwrap();
    wifi.iter().find(|(_, name)| name.ends_with(&suffix)).map(|(ip, _)| ip.clone())
}

fn request_usb_reconnect(port_name: &str, state: &AppState, agent: &ureq::Agent, requested: &mut HashMap<String, Instant>) -> bool {
    requested.retain(|_, t| t.elapsed() < Duration::from_secs(USB_RECONNECT_COOLDOWN_SEC));
    if requested.contains_key(port_name) { return false; }
    let Some(ip) = wifi_ip_for_usb_port(port_name, state) else { return false; };
    requested.insert(port_name.to_string(), Instant::now());
    agent.post(&format!("http://{}/usb-reconnect", ip)).call().is_ok()
}

fn show_window_safely(app_handle: &tauri::AppHandle, window: tauri::WebviewWindow) {
    #[cfg(target_os = "macos")]
    let _ = app_handle.set_activation_policy(tauri::ActivationPolicy::Regular);

    let _ = window.set_min_size(Some(Size::Logical(LogicalSize { width: WINDOW_MIN_WIDTH, height: WINDOW_MIN_HEIGHT })));
    let _ = window.unminimize(); 
    let _ = window.show();
    let _ = window.set_focus();
}

struct TrayMenuItems {
    show: MenuItem<tauri::Wry>,
    quit: MenuItem<tauri::Wry>,
}

#[derive(Clone, Copy, PartialEq)]
enum TrayStatus { Usb, Wifi, Connecting, Disconnected }

const TRAY_STATUSES: [TrayStatus; 4] = [
    TrayStatus::Usb,
    TrayStatus::Wifi,
    TrayStatus::Connecting,
    TrayStatus::Disconnected,
];

fn render_tray_icon(base: &tauri::image::Image<'_>, status: TrayStatus) -> tauri::image::Image<'static> {
    let (width, height) = (base.width(), base.height());
    let mut rgba = base.rgba().to_vec();

    let size = width.min(height) as f32;
    let radius = size * TRAY_BADGE_DIAMETER / 2.0;
    let ring = (size * TRAY_BADGE_RING).max(1.5);
    let cut_radius = radius + size * TRAY_BADGE_GAP;
    let (cx, cy) = (width as f32 - radius, height as f32 - radius);

    let (color, hollow, half_filled) = match status {
        TrayStatus::Usb => (TRAY_GREEN, false, false),
        TrayStatus::Wifi => (TRAY_GREEN, true, false),
        TrayStatus::Connecting => (TRAY_AMBER, true, true),
        TrayStatus::Disconnected => (TRAY_GRAY, true, false),
    };

    for y in 0..height {
        for x in 0..width {
            let (px, py) = (x as f32 + 0.5, y as f32 + 0.5);
            let dist = ((px - cx).powi(2) + (py - cy).powi(2)).sqrt();
            let i = ((y * width + x) * 4) as usize;

            let keep = (dist - cut_radius).clamp(0.0, 1.0);
            rgba[i + 3] = (rgba[i + 3] as f32 * keep) as u8;

            let inside = (radius - dist + 0.5).clamp(0.0, 1.0);
            let mut coverage = if hollow { inside * (dist - (radius - ring) + 0.5).clamp(0.0, 1.0) } else { inside };
            if half_filled { coverage = coverage.max(inside * (cx - px + 0.5).clamp(0.0, 1.0)); }
            if coverage <= 0.0 { continue; }

            let base_alpha = rgba[i + 3] as f32 / 255.0;
            let out_alpha = coverage + base_alpha * (1.0 - coverage);
            for c in 0..3 {
                let blended = color[c] as f32 * coverage + rgba[i + c] as f32 * base_alpha * (1.0 - coverage);
                rgba[i + c] = (blended / out_alpha) as u8;
            }
            rgba[i + 3] = (out_alpha * 255.0) as u8;
        }
    }

    tauri::image::Image::new_owned(rgba, width, height)
}

fn tray_tooltip(status: TrayStatus, connection: &str, is_ru: bool) -> String {
    if is_ru {
        match status {
            TrayStatus::Usb => format!("Tinytosh: подключено по USB ({})", connection),
            TrayStatus::Wifi => format!("Tinytosh: подключено по Wi-Fi ({})", connection),
            TrayStatus::Connecting if connection.is_empty() => "Tinytosh: подключение…".to_string(),
            TrayStatus::Connecting => format!("Tinytosh: подключение ({})…", connection),
            TrayStatus::Disconnected => "Tinytosh: нет подключения".to_string(),
        }
    } else {
        match status {
            TrayStatus::Usb => format!("Tinytosh: Connected via USB ({})", connection),
            TrayStatus::Wifi => format!("Tinytosh: Connected via Wi-Fi ({})", connection),
            TrayStatus::Connecting if connection.is_empty() => "Tinytosh: Connecting...".to_string(),
            TrayStatus::Connecting => format!("Tinytosh: Connecting ({})...", connection),
            TrayStatus::Disconnected => "Tinytosh: Not connected".to_string(),
        }
    }
}

fn update_tray(
    app_handle: &tauri::AppHandle,
    icons: &[tauri::image::Image<'static>],
    status: TrayStatus,
    connection: &str,
    is_ru: bool,
    last: &mut Option<(TrayStatus, String)>,
) {
    let tooltip = tray_tooltip(status, connection, is_ru);
    if last.as_ref() == Some(&(status, tooltip.clone())) { return; }
    if let Some(tray) = app_handle.tray_by_id(TRAY_ID) {
        let index = TRAY_STATUSES.iter().position(|s| *s == status).unwrap_or(0);
        let _ = tray.set_icon(Some(icons[index].clone()));
        let _ = tray.set_tooltip(Some(tooltip.as_str()));
    }
    *last = Some((status, tooltip));
}

#[tauri::command]
fn set_tray_language(lang: String, tray_items: tauri::State<TrayMenuItems>, state: tauri::State<AppState>) {
    let is_ru = lang == "ru";
    state.tray_lang_ru.store(is_ru, Ordering::SeqCst);
    let _ = tray_items.show.set_text(if is_ru { "Показать" } else { "Show" });
    let _ = tray_items.quit.set_text(if is_ru { "Выход" } else { "Quit" });
}

fn main() {
    let args: Vec<String> = env::args().collect();
    let is_minimized = args.contains(&"--minimized".to_string());

    let mut instance_guard = match single_instance::acquire(!is_minimized) {
        single_instance::AcquireResult::Primary(guard) => guard,
        single_instance::AcquireResult::AlreadyRunning => return,
    };

    let app_state = AppState {
        stats: Mutex::new("{}".to_string()),
        port: Mutex::new(None),
        active_port_name: Mutex::new(String::new()),
        active_device_id: Mutex::new(String::new()),
        active_device_ip: Mutex::new(String::new()),
        connection_id: Mutex::new(0),
        ota_busy: AtomicBool::new(false),
        manual_disconnect: Mutex::new(false),
        status_msg: Mutex::new("Waiting for connection...".to_string()),
        discovered_wifi: Mutex::new(HashMap::new()),
        target_wifi_ip: Mutex::new(String::new()),
        command_queue: Mutex::new(Vec::new()),
        serial_buffer: Mutex::new(Vec::new()),
        latest_config: Mutex::new(String::new()),
        latest_save_ack: Mutex::new(None),
        user_selected_port: Mutex::new(String::new()),
        media_info: Mutex::new(MediaStats::default()),
        device_logs: Mutex::new(Vec::new()),
        log_reading_enabled: Mutex::new(false),
        tray_lang_ru: AtomicBool::new(false),
    };

    let my_pc_id = match get_mac_address() {
        Ok(Some(mac)) => {
            let mac_str = mac.to_string().replace(":", "").to_lowercase();
            let pid = std::process::id();
            if mac_str.len() >= 4 { format!("pc-{}:{}", &mac_str[mac_str.len() - 4..], pid) } 
            else { format!("pc-fallback-{}", pid) }
        }
        _ => format!("pc-fallback-{}", std::process::id()), 
    };

    tauri::Builder::default()
        .plugin(tauri_plugin_autostart::init(tauri_plugin_autostart::MacosLauncher::LaunchAgent, Some(vec!["--minimized"])))
        .manage(app_state) 
        .invoke_handler(tauri::generate_handler![
            get_stats, get_ports, toggle_connection, set_autostart, check_autostart,
            fetch_device_data, save_device_settings, get_logs, toggle_logging, set_tray_language,
            export_device_config, import_device_config, ota_check_updates, ota_install_github, ota_upload_firmware
        ])
        .setup(move |app| {
            let wake_handle = app.handle().clone();
            instance_guard.start_wake_listener(move || {
                let handle_for_main = wake_handle.clone();
                let _ = wake_handle.run_on_main_thread(move || {
                    if let Some(w) = handle_for_main.get_webview_window("main") {
                        show_window_safely(&handle_for_main, w);
                    }
                });
            });
            app.manage(instance_guard);

            #[cfg(target_os = "macos")]
            if is_minimized {
                let _ = app.set_activation_policy(tauri::ActivationPolicy::Accessory);
            } else {
                let _ = app.set_activation_policy(tauri::ActivationPolicy::Regular);
            }

            let quit_i = MenuItem::with_id(app, "quit", "Quit", true, None::<&str>)?;
            let show_i = MenuItem::with_id(app, "show", "Show", true, None::<&str>)?;
            let menu = Menu::with_items(app, &[&show_i, &quit_i])?;
            app.manage(TrayMenuItems {
                show: show_i,
                quit: quit_i,
            });
            let base_icon = app.default_window_icon().unwrap().clone();
            let tray_icons: Vec<tauri::image::Image<'static>> = TRAY_STATUSES.iter().map(|s| render_tray_icon(&base_icon, *s)).collect();
            let disconnected_index = TRAY_STATUSES.iter().position(|s| *s == TrayStatus::Disconnected).unwrap();

            let _tray = TrayIconBuilder::with_id(TRAY_ID)
                .icon(tray_icons[disconnected_index].clone())
                .tooltip(tray_tooltip(TrayStatus::Disconnected, "", false))
                .menu(&menu)
                .on_menu_event(|app: &tauri::AppHandle, event| {
                    match event.id().as_ref() {
                        "quit" => app.exit(0),
                        "show" => { if let Some(w) = app.get_webview_window("main") { show_window_safely(app, w); } }
                        _ => {}
                    }
                })
                .on_tray_icon_event(|tray: &tauri::tray::TrayIcon, event| {
                    if let TrayIconEvent::Click { button: MouseButton::Left, button_state: MouseButtonState::Up, .. } = event {
                        let app = tray.app_handle();
                        if let Some(w) = app.get_webview_window("main") {
                            
                            let is_visible = w.is_visible().unwrap_or(false);
                            let is_minimized = w.is_minimized().unwrap_or(false);
                            let is_focused = w.is_focused().unwrap_or(false);

                            if is_visible && !is_minimized && is_focused { 
                                let _ = w.hide(); 
                                
                                #[cfg(target_os = "macos")]
                                let _ = app.set_activation_policy(tauri::ActivationPolicy::Accessory);
                            } else { 
                                show_window_safely(app, w); 
                            }
                        }
                    }
                })
                .build(app)?;
            
            let app_handle_media = app.handle().clone();

            #[cfg(not(target_os = "macos"))]
            tauri::async_runtime::spawn(async move {
                match MediaSourceBuilder::new().build().await {
                    Ok(source) => {                        
                        let mut current_player: Option<String> = None;

                        if let Ok(players) = source.list_players().await {
                            for player_name in players {
                                if let Ok(info) = source.get_player(&player_name).await {
                                    let title = info.current_track.as_ref().map(|t| t.title.trim().to_string()).unwrap_or_default();
                                    let has_title = !title.is_empty() && title.to_lowercase() != "unknown";
                                    if !has_title { continue; }
                                    
                                    let status = format!("{:?}", info.playback_state).to_lowercase();
                                    if status == "playing" || status == "paused" {
                                        current_player = Some(player_name.clone());
                                        let state = app_handle_media.state::<AppState>();
                                        let mut m = state.media_info.lock().unwrap();
                                        m.media_status = status.clone();
                                        if let Some(track) = info.current_track {
                                            m.media_name = any_ascii(&track.title);
                                            m.media_author = any_ascii(&track.artist.join(", "));
                                            m.media_album = any_ascii(&track.album.unwrap_or_default());
                                        }
                                        if status == "playing" { break; }
                                    }
                                }
                            }
                        }

                        if let Ok(mut stream) = source.event_stream().await {
                            while let Some(event) = stream.next().await {
                                if matches!(event, MediaEvent::PositionChanged { .. }) { continue; }

                                match event {
                                    MediaEvent::TrackChanged { player_name, .. } | MediaEvent::StateChanged { player_name, .. } => {
                                        if let Ok(info) = source.get_player(&player_name).await {
                                            let status = format!("{:?}", info.playback_state).to_lowercase();
                                            let title = info.current_track.as_ref().map(|t| t.title.trim().to_string()).unwrap_or_default();
                                            let has_title = !title.is_empty() && title.to_lowercase() != "unknown";

                                            if status == "stopped" || (!has_title && current_player.as_ref() == Some(&player_name)) {
                                                if current_player.as_ref() == Some(&player_name) {
                                                    current_player = None;
                                                    let state = app_handle_media.state::<AppState>();
                                                    let mut m = state.media_info.lock().unwrap();
                                                    m.media_status = "stopped".to_string();
                                                    m.media_name = String::new();
                                                    m.media_author = String::new();
                                                    m.media_album = String::new();
                                                }
                                            } else if has_title {
                                                let is_stealing_focus = status == "playing";
                                                let is_current = current_player.as_ref() == Some(&player_name);

                                                if is_stealing_focus || is_current {
                                                    current_player = Some(player_name.clone());
                                                    let state = app_handle_media.state::<AppState>();
                                                    let mut m = state.media_info.lock().unwrap();
                                                    m.media_status = status.clone();
                                                    if let Some(track) = info.current_track {
                                                        m.media_name = any_ascii(&track.title);
                                                        m.media_author = any_ascii(&track.artist.join(", "));
                                                        m.media_album = any_ascii(&track.album.unwrap_or_default());
                                                    }
                                                }
                                            }
                                        }
                                    },
                                    MediaEvent::PlayerRemoved { player_name } => {
                                        if current_player.as_ref() == Some(&player_name) {
                                            current_player = None;
                                            let state = app_handle_media.state::<AppState>();
                                            let mut m = state.media_info.lock().unwrap();
                                            m.media_status = "stopped".to_string();
                                            m.media_name = String::new();
                                            m.media_author = String::new();
                                            m.media_album = String::new();
                                        }
                                    },
                                    _ => {}
                                }

                                if current_player.is_none() {
                                    if let Ok(players) = source.list_players().await {
                                        for p_name in players {
                                            if let Ok(info) = source.get_player(&p_name).await {
                                                let status = format!("{:?}", info.playback_state).to_lowercase();
                                                let title = info.current_track.as_ref().map(|t| t.title.trim().to_string()).unwrap_or_default();
                                                let has_title = !title.is_empty() && title.to_lowercase() != "unknown";
                                                
                                                if has_title && (status == "playing" || status == "paused") {
                                                    current_player = Some(p_name.clone());
                                                    let state = app_handle_media.state::<AppState>();
                                                    let mut m = state.media_info.lock().unwrap();
                                                    m.media_status = status;
                                                    if let Some(track) = info.current_track {
                                                        m.media_name = any_ascii(&track.title);
                                                        m.media_author = any_ascii(&track.artist.join(", "));
                                                        m.media_album = any_ascii(&track.album.unwrap_or_default());
                                                    }
                                                    break;
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    Err(_) => {}
                }
            });

            #[cfg(target_os = "macos")]
            thread::spawn(move || {
                let state = app_handle_media.state::<AppState>();
                
                loop {
                    let mut m = state.media_info.lock().unwrap();
                    
                    if let Some(info) = mediaremote_rs::get_now_playing() {
                        let title = info.title.trim().to_string();
                        let has_title = !title.is_empty() && title.to_lowercase() != "unknown";
                        
                        if !has_title {
                            m.media_status = "stopped".to_string();
                            m.media_name = String::new();
                            m.media_author = String::new();
                            m.media_album = String::new();
                        } else {
                            m.media_status = if info.playing { "playing".to_string() } else { "paused".to_string() };
                            m.media_name = any_ascii(&title);
                            m.media_author = any_ascii(&info.artist.unwrap_or_default());
                            m.media_album = any_ascii(&info.album.unwrap_or_default());
                        }
                    } else {
                        m.media_status = "stopped".to_string();
                        m.media_name = String::new();
                        m.media_author = String::new();
                        m.media_album = String::new();
                    }
                    
                    drop(m);
                    thread::sleep(Duration::from_millis(1000));
                }
            });

            let app_handle_mdns = app.handle().clone();
            thread::spawn(move || {
                let mdns = ServiceDaemon::new().expect("Failed to create mDNS daemon");
                let receiver = mdns.browse("_http._tcp.local.").expect("Failed to browse");
                let state = app_handle_mdns.state::<AppState>();

                while let Ok(event) = receiver.recv() {
                    match event {
                        ServiceEvent::ServiceResolved(info) => {
                            let name = info.get_fullname().to_lowercase();
                            if name.contains("tinytosh") {
                                if let Some(ip) = info.get_addresses().iter().find(|addr| addr.is_ipv4()) {
                                    let ip_str = ip.to_string();
                                    let display_name = name.replace("._http._tcp.local.", "");
                                    let mut wifi_map = state.discovered_wifi.lock().unwrap();
                                    wifi_map.retain(|_, n| *n != display_name);
                                    wifi_map.insert(ip_str, display_name);
                                }
                            }
                        }
                        ServiceEvent::ServiceRemoved(_, fullname) => {
                            let display_name = fullname.to_lowercase().replace("._http._tcp.local.", "");
                            state.discovered_wifi.lock().unwrap().retain(|_, n| *n != display_name);
                        }
                        _ => {}
                    }
                }
            });

            if !is_minimized {
                if let Some(w) = app.get_webview_window("main") { 
                    show_window_safely(&app.handle(), w); 
                }
            }

            let app_handle = app.handle().clone();
            let thread_pc_id = my_pc_id.clone();
            
            thread::spawn(move || {
                let state = app_handle.state::<AppState>();
                let mut sys = System::new_all();
                let mut disks = Disks::new_with_refreshed_list();
                let mut networks = Networks::new_with_refreshed_list(); 
                
                let agent = ureq::builder()
                    .timeout_connect(Duration::from_millis(HTTP_REQUEST_TIMEOUT_MS))
                    .timeout_read(Duration::from_millis(HTTP_REQUEST_TIMEOUT_MS))
                    .timeout_write(Duration::from_millis(HTTP_REQUEST_TIMEOUT_MS))
                    .build();

                #[derive(PartialEq)]
                enum AppPhase { Idle, InitScan, TestUsb(String), TestWifi(String), ConnectedUsb, ConnectedWifi }
                
                let mut phase = AppPhase::InitScan;
                let mut usb_candidates: Vec<String> = Vec::new();
                let mut wifi_candidates: Vec<String> = Vec::new();
                let mut candidate_idx = 0;
                let mut paired_elsewhere: HashMap<String, Instant> = HashMap::new();

                let mut test_ticks = 0;
                let mut wifi_failures = 0;

                let mut usb_probe: Option<(String, Box<dyn SerialPort>, i32, Vec<u8>)> = None;
                let mut usb_probe_ticks = 0;
                let mut usb_probe_failed: HashMap<String, Instant> = HashMap::new();
                let mut usb_reconnect_requested: HashMap<String, Instant> = HashMap::new();
                let mut wifi_chosen_manually = false;
                let mut last_tray: Option<(TrayStatus, String)> = None;

                loop {
                    sys.refresh_cpu_usage(); 
                    sys.refresh_memory();
                    disks.refresh_list(); 
                    networks.refresh(); 

                    let cpu = sys.global_cpu_usage(); 
                    let ram = if sys.total_memory() > 0 {
                        sys.used_memory() as f64 / sys.total_memory() as f64 * 100.0
                    } else {
                        0.0
                    };
                    
                    let disk_usage = disks.list().iter()
                        .find(|d| d.mount_point().to_str() == Some("/")) 
                        .or_else(|| disks.list().iter().find(|d| d.mount_point().to_str() == Some("C:\\"))) 
                        .map(|d| {
                            if d.total_space() > 0 {
                                (d.total_space().saturating_sub(d.available_space())) * 100 / d.total_space()
                            } else {
                                0
                            }
                        })
                        .unwrap_or(0);

                    let total_rx_bytes: u64 = networks.iter().map(|(_, n)| n.received()).sum();
                    let download_kb = total_rx_bytes / 1024; 

                    let media_data = state.media_info.lock().unwrap().clone();

                    let data = BridgeStats { 
                        pc_id: thread_pc_id.clone(),
                        cpu_percent: cpu, 
                        net_down_kb: download_kb, 
                        mem_percent: ram, 
                        disk_percent: disk_usage,
                        media: media_data
                    };
                    
                    let payload = serde_json::to_string(&data).unwrap_or("{}".to_string());
                    if let Ok(mut stats_lock) = state.stats.lock() { *stats_lock = payload.clone(); }

                    // 1. Force disconnect
                    let manual_disconnect = *state.manual_disconnect.lock().unwrap();

                    if manual_disconnect {
                        if state.port.lock().unwrap().is_some() { *state.port.lock().unwrap() = None; }
                        *state.active_port_name.lock().unwrap() = String::new();
                        *state.target_wifi_ip.lock().unwrap() = String::new();
                        if phase != AppPhase::Idle {
                            reset_connection_session(&state);
                        }
                        *state.status_msg.lock().unwrap() = "⏸️ Disconnected".to_string();
                        phase = AppPhase::Idle;
                        let is_ru = state.tray_lang_ru.load(Ordering::SeqCst);
                        update_tray(&app_handle, &tray_icons, TrayStatus::Disconnected, "", is_ru, &mut last_tray);
                        thread::sleep(Duration::from_millis(LOOP_INTERVAL_MS));
                        continue;
                    }

                    if phase == AppPhase::Idle {
                        phase = AppPhase::InitScan;
                    }

                    // 2. Catch manual user overrides
                    let req_port = {
                        let mut user_req = state.user_selected_port.lock().unwrap();
                        std::mem::take(&mut *user_req)
                    };

                    if !req_port.is_empty() {
                        if state.port.lock().unwrap().is_some() { *state.port.lock().unwrap() = None; }
                        *state.active_port_name.lock().unwrap() = String::new();
                        *state.target_wifi_ip.lock().unwrap() = String::new();
                        reset_connection_session(&state);
                        
                        usb_candidates.clear();
                        wifi_candidates.clear();
                        candidate_idx = 0;
                        test_ticks = 0;
                        wifi_failures = 0;
                        usb_probe = None;
                        wifi_chosen_manually = req_port.starts_with("WiFi:");

                        if req_port.starts_with("WiFi:") {
                            let ip = match (req_port.rfind('('), req_port.rfind(')')) {
                                (Some(start), Some(end)) if start + 1 < end => req_port[start + 1..end].to_string(),
                                _ => String::new(),
                            };
                            if !ip.is_empty() { 
                                phase = AppPhase::TestWifi(ip); 
                            } else {
                                phase = AppPhase::InitScan;
                            }
                        } else {
                            let port = req_port.replace("Serial: ", "");
                            phase = AppPhase::TestUsb(port);
                        }
                        continue; 
                    }

                    // 3. Execute state machine
                    match &phase {
                        AppPhase::Idle => {} 
                        
                        AppPhase::InitScan => {
                            *state.status_msg.lock().unwrap() = "🔍 Scanning for devices...".to_string();
                            *state.active_port_name.lock().unwrap() = String::new();
                            *state.target_wifi_ip.lock().unwrap() = String::new();
                            if state.port.lock().unwrap().is_some() { *state.port.lock().unwrap() = None; }
                            reset_connection_session(&state);

                            usb_candidates = find_usb_candidates();
                            usb_probe = None;
                            wifi_chosen_manually = false;

                            paired_elsewhere.retain(|_, t| t.elapsed() < Duration::from_secs(PAIRED_RETRY_COOLDOWN_SEC));
                            wifi_candidates.clear();
                            let wifi_map = state.discovered_wifi.lock().unwrap();
                            for ip in wifi_map.keys() {
                                if !paired_elsewhere.contains_key(ip) { wifi_candidates.push(ip.clone()); }
                            }
                            drop(wifi_map);

                            candidate_idx = 0;
                            if !usb_candidates.is_empty() {
                                phase = AppPhase::TestUsb(usb_candidates[0].clone());
                            } else if !wifi_candidates.is_empty() {
                                phase = AppPhase::TestWifi(wifi_candidates[0].clone());
                            }
                            test_ticks = 0;
                            wifi_failures = 0;
                        }

                        AppPhase::TestUsb(port_name) => {
                            if test_ticks == 0 {
                                *state.status_msg.lock().unwrap() = format!("⚪ Connecting to USB ({})...", port_name);
                                if let Ok(mut p) = serialport::new(port_name.clone(), SERIAL_BAUD_RATE).timeout(Duration::from_millis(SERIAL_TIMEOUT_MS)).open() {
                                    let _ = p.write_all(b"GET_UPDATE\n");
                                    *state.port.lock().unwrap() = Some(p);
                                    state.serial_buffer.lock().unwrap().clear();
                                    state.latest_config.lock().unwrap().clear();
                                } else {
                                    test_ticks = 99; 
                                }
                            }

                            test_ticks += 1;
                            let mut handshake_success = false;
                            let mut handshake_device_id: Option<String> = None;

                            if let Some(port) = state.port.lock().unwrap().as_mut() {
                                let mut temp_buf: Vec<u8> = vec![0; SERIAL_READ_BUFFER_SIZE];
                                while let Ok(bytes_read) = port.read(&mut temp_buf) {
                                    if bytes_read == 0 { break; }
                                    state.serial_buffer.lock().unwrap().extend_from_slice(&temp_buf[..bytes_read]);
                                }
                                let log_enabled = *state.log_reading_enabled.lock().unwrap();
                                let lines = {
                                    let mut buf = state.serial_buffer.lock().unwrap();
                                    drain_serial_lines(&mut buf)
                                };
                                for line in lines {
                                    if line.starts_with("SYS_UPDATE:") {
                                        let json_part = &line[11..];
                                        *state.latest_config.lock().unwrap() = json_part.to_string();
                                        handshake_device_id = extract_device_id_from_json(json_part);
                                        handshake_success = true;
                                    } else if !line.is_empty() && log_enabled {
                                        let mut logs = state.device_logs.lock().unwrap();
                                        if logs.len() >= 500 { logs.drain(0..100); }
                                        logs.push(line);
                                    }
                                }
                            }

                            if handshake_success {
                                next_connection_id(&state);
                                state.command_queue.lock().unwrap().clear();
                                *state.active_device_id.lock().unwrap() = handshake_device_id.unwrap_or_default();
                                *state.status_msg.lock().unwrap() = "🔌 Connected via USB".to_string();
                                *state.active_port_name.lock().unwrap() = format!("Serial: {}", port_name); 
                                test_ticks = 0; // Reset tick counter for pushing payload
                                phase = AppPhase::ConnectedUsb;
                            } else if test_ticks > 4 { 
                                *state.port.lock().unwrap() = None;
                                request_usb_reconnect(port_name, &state, &agent, &mut usb_reconnect_requested);
                                candidate_idx += 1;
                                
                                if candidate_idx < usb_candidates.len() {
                                    phase = AppPhase::TestUsb(usb_candidates[candidate_idx].clone());
                                    test_ticks = 0;
                                } else {
                                    candidate_idx = 0;

                                    wifi_candidates.clear();
                                    for ip in state.discovered_wifi.lock().unwrap().keys() {
                                        if !paired_elsewhere.contains_key(ip) { wifi_candidates.push(ip.clone()); }
                                    }

                                    if !wifi_candidates.is_empty() {
                                        phase = AppPhase::TestWifi(wifi_candidates[0].clone());
                                        test_ticks = 0;
                                    } else {
                                        phase = AppPhase::InitScan;
                                    }
                                }
                            }
                        }

                        AppPhase::TestWifi(ip) => {
                            *state.status_msg.lock().unwrap() = format!("⚪ Connecting to Wi-Fi ({})...", ip);
                            let url = format!("http://{}/pc-stats", ip);
                            
                            match agent.post(&url).set("Content-Type", "application/json").set("Connection", "close").send_string(&payload) {
                                Ok(_) => {
                                    let wifi_map = state.discovered_wifi.lock().unwrap();
                                    let pretty_name = wifi_map.get(ip).unwrap_or(ip).clone();
                                    let known_id = if pretty_name != *ip { pretty_name.to_lowercase() } else { String::new() };
                                    drop(wifi_map);
                                    next_connection_id(&state);
                                    state.command_queue.lock().unwrap().clear();
                                    *state.active_device_id.lock().unwrap() = known_id;
                                    *state.active_port_name.lock().unwrap() = format!("WiFi: {} ({})", pretty_name, ip);
                                    *state.target_wifi_ip.lock().unwrap() = ip.clone();
                                    *state.status_msg.lock().unwrap() = "📶 Connected via WiFi".to_string();
                                    wifi_failures = 0;
                                    test_ticks = 0; // Reset tick counter for pushing payload
                                    phase = AppPhase::ConnectedWifi;
                                }
                                Err(ureq::Error::Status(403, _)) => {
                                    *state.status_msg.lock().unwrap() = "❌ Device already paired".to_string();
                                    paired_elsewhere.insert(ip.clone(), Instant::now());
                                    test_ticks = 99;
                                }
                                Err(_) => { 
                                    test_ticks = 99; 
                                } 
                            }

                            if phase != AppPhase::ConnectedWifi {
                                candidate_idx += 1;
                                if candidate_idx < wifi_candidates.len() {
                                    phase = AppPhase::TestWifi(wifi_candidates[candidate_idx].clone());
                                    test_ticks = 0;
                                } else {
                                    phase = AppPhase::InitScan;
                                }
                            }
                        }

                        AppPhase::ConnectedUsb => {
                            let mut connection_lost = false;
                            let current_conn_id = *state.connection_id.lock().unwrap();
                            let current_active_port = state.active_port_name.lock().unwrap().clone();
                            let mut port_guard = state.port.lock().unwrap();
                            
                            if let Some(port) = port_guard.as_mut() {
                                
                                // 1. Always process and send manual queue commands bound to this session
                                let pending_cmds = {
                                    let mut cmds = state.command_queue.lock().unwrap();
                                    take_commands_for_session(&mut cmds, current_conn_id, &current_active_port)
                                };
                                let has_cmds = !pending_cmds.is_empty();
                                for cmd in pending_cmds.iter() {
                                    for chunk in cmd.as_bytes().chunks(SERIAL_CHUNK_SIZE) {
                                        if port.write_all(chunk).is_err() {
                                            connection_lost = true;
                                            break;
                                        }
                                        thread::sleep(Duration::from_millis(SERIAL_CHUNK_DELAY_MS));
                                    }
                                    if connection_lost { break; }
                                }
                                if has_cmds && !connection_lost { thread::sleep(Duration::from_millis(SERIAL_CMD_DELAY_MS)); }

                                // 2. Continuous data push
                                if !connection_lost && port.write_all(format!("{}\n", payload).as_bytes()).is_err() {
                                    connection_lost = true;
                                }

                                // 3. Always attempt to read incoming messages
                                if !connection_lost {
                                    let mut temp_buf: Vec<u8> = vec![0; SERIAL_READ_BUFFER_SIZE];
                                    while let Ok(bytes_read) = port.read(&mut temp_buf) {
                                        if bytes_read == 0 { break; }
                                        state.serial_buffer.lock().unwrap().extend_from_slice(&temp_buf[..bytes_read]);
                                    }
                                    let log_enabled = *state.log_reading_enabled.lock().unwrap();
                                    let lines = {
                                        let mut buf = state.serial_buffer.lock().unwrap();
                                        drain_serial_lines(&mut buf)
                                    };
                                    for line in lines {
                                        if line.starts_with("SYS_UPDATE:") {
                                            let json_part = &line[11..];
                                            *state.latest_config.lock().unwrap() = json_part.to_string();
                                            if let Some(dev_id) = extract_device_id_from_json(json_part) {
                                                *state.active_device_id.lock().unwrap() = dev_id;
                                            }
                                            if let Some(dev_ip) = extract_ip_from_json(json_part) {
                                                *state.active_device_ip.lock().unwrap() = dev_ip;
                                            }
                                        } else if let Some(ack) = parse_save_ack(&line) {
                                            *state.latest_save_ack.lock().unwrap() = Some(ack.to_string());
                                        } else if !line.is_empty() && log_enabled {
                                            let mut logs = state.device_logs.lock().unwrap();
                                            if logs.len() >= 500 { logs.drain(0..100); }
                                            logs.push(line);
                                        }
                                    }
                                }

                            } else {
                                connection_lost = true;
                            }

                            if connection_lost {
                                *port_guard = None;
                                *state.active_port_name.lock().unwrap() = String::new();
                                reset_connection_session(&state);
                                phase = AppPhase::InitScan; 
                            }
                        }

                        AppPhase::ConnectedWifi => {
                            if state.ota_busy.load(Ordering::Relaxed) {
                                test_ticks = 0;
                                wifi_failures = 0;
                                thread::sleep(Duration::from_millis(LOOP_INTERVAL_MS));
                                continue;
                            }
                            if test_ticks >= WIFI_THROTTLE_TICKS {
                                let ip = state.target_wifi_ip.lock().unwrap().clone();
                                let url = format!("http://{}/pc-stats", ip);
                                
                                match agent.post(&url).set("Content-Type", "application/json").set("Connection", "close").send_string(&payload) {
                                    Ok(_) => { 
                                        wifi_failures = 0; 
                                        *state.status_msg.lock().unwrap() = "📶 Connected via WiFi".to_string(); 
                                    }
                                    Err(_) => {
                                        wifi_failures += 1;
                                        if wifi_failures >= MAX_WIFI_FAILURES {
                                            *state.status_msg.lock().unwrap() = "⏳ Connection lost, scanning...".to_string();
                                            *state.target_wifi_ip.lock().unwrap() = String::new();
                                            *state.active_port_name.lock().unwrap() = String::new();
                                            reset_connection_session(&state);
                                            phase = AppPhase::InitScan; 
                                        } else {
                                            *state.status_msg.lock().unwrap() = format!("⏳ Reconnecting ({} / {})...", wifi_failures, MAX_WIFI_FAILURES);
                                        }
                                    }
                                }
                                test_ticks = 0;
                            } else {
                                test_ticks += 1;
                            }

                            if phase == AppPhase::ConnectedWifi && !wifi_chosen_manually {
                                let mut switched_port: Option<(String, Box<dyn SerialPort>, String, String)> = None;

                                if let Some((port_name, mut port, ticks, mut probe_buf)) = usb_probe.take() {
                                    let mut probe_payload: Option<String> = None;
                                    let mut temp_buf: Vec<u8> = vec![0; SERIAL_READ_BUFFER_SIZE];
                                    while let Ok(bytes_read) = port.read(&mut temp_buf) {
                                        if bytes_read == 0 { break; }
                                        probe_buf.extend_from_slice(&temp_buf[..bytes_read]);
                                    }
                                    for line in drain_serial_lines(&mut probe_buf) {
                                        if line.starts_with("SYS_UPDATE:") {
                                            probe_payload = Some(line[11..].to_string());
                                        }
                                    }

                                    if let Some(json_payload) = probe_payload {
                                        let probe_device_id = extract_device_id_from_json(&json_payload);
                                        let wifi_device_id = state.active_device_id.lock().unwrap().clone();
                                        if should_auto_switch_to_usb(&wifi_device_id, probe_device_id.as_deref()) {
                                            switched_port = Some((
                                                port_name,
                                                port,
                                                json_payload,
                                                probe_device_id.unwrap_or(wifi_device_id),
                                            ));
                                        } else {
                                            drop(port);
                                            usb_probe_failed.insert(port_name, Instant::now());
                                        }
                                    } else if ticks + 1 >= USB_PROBE_TIMEOUT_TICKS {
                                        drop(port);
                                        if !request_usb_reconnect(&port_name, &state, &agent, &mut usb_reconnect_requested) {
                                            usb_probe_failed.insert(port_name, Instant::now());
                                        }
                                    } else {
                                        usb_probe = Some((port_name, port, ticks + 1, probe_buf));
                                    }
                                } else {
                                    usb_probe_ticks += 1;
                                    if usb_probe_ticks >= USB_PROBE_INTERVAL_TICKS {
                                        usb_probe_ticks = 0;
                                        usb_probe_failed.retain(|_, t| t.elapsed() < Duration::from_secs(USB_PROBE_RETRY_SEC));
                                        let candidate = find_usb_candidates().into_iter().find(|p| !usb_probe_failed.contains_key(p));
                                        if let Some(port_name) = candidate {
                                            match serialport::new(port_name.clone(), SERIAL_BAUD_RATE).timeout(Duration::from_millis(SERIAL_TIMEOUT_MS)).open() {
                                                Ok(mut port) => {
                                                    let _ = port.write_all(b"GET_UPDATE\n");
                                                    usb_probe = Some((port_name, port, 0, Vec::new()));
                                                }
                                                Err(_) => { usb_probe_failed.insert(port_name, Instant::now()); }
                                            }
                                        }
                                    }
                                }

                                if let Some((port_name, port, json_payload, dev_id)) = switched_port {
                                    next_connection_id(&state);
                                    state.command_queue.lock().unwrap().clear();
                                    state.serial_buffer.lock().unwrap().clear();
                                    *state.latest_config.lock().unwrap() = json_payload.clone();
                                    *state.active_device_id.lock().unwrap() = dev_id;
                                    if let Some(dev_ip) = extract_ip_from_json(&json_payload) {
                                        *state.active_device_ip.lock().unwrap() = dev_ip;
                                    }
                                    *state.port.lock().unwrap() = Some(port);
                                    *state.target_wifi_ip.lock().unwrap() = String::new();
                                    *state.active_port_name.lock().unwrap() = format!("Serial: {}", port_name);
                                    *state.status_msg.lock().unwrap() = "🔌 Connected via USB".to_string();
                                    test_ticks = 0;
                                    phase = AppPhase::ConnectedUsb;
                                }
                            }
                        }
                    }
                    let (tray_status, tray_connection) = match &phase {
                        AppPhase::ConnectedUsb => {
                            let port = state.active_port_name.lock().unwrap().replace("Serial: ", "");
                            (TrayStatus::Usb, port)
                        }
                        AppPhase::ConnectedWifi => {
                            let ip = state.target_wifi_ip.lock().unwrap().clone();
                            (TrayStatus::Wifi, ip)
                        }
                        AppPhase::TestUsb(port) => (TrayStatus::Connecting, port.clone()),
                        AppPhase::TestWifi(ip) => (TrayStatus::Connecting, ip.clone()),
                        AppPhase::InitScan => (TrayStatus::Connecting, String::new()),
                        AppPhase::Idle => (TrayStatus::Disconnected, String::new()),
                    };
                    let is_ru = state.tray_lang_ru.load(Ordering::SeqCst);
                    update_tray(&app_handle, &tray_icons, tray_status, &tray_connection, is_ru, &mut last_tray);

                    thread::sleep(Duration::from_millis(LOOP_INTERVAL_MS));
                }
            });
            Ok(())
        })
        .on_window_event(|window, event| { 
            if let WindowEvent::CloseRequested { api, .. } = event { 
                window.hide().unwrap(); 
                api.prevent_close(); 
                #[cfg(target_os = "macos")]
                let _ = window.app_handle().set_activation_policy(tauri::ActivationPolicy::Accessory);
            } 
        })
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_drain_serial_lines_preserves_split_utf8() {
        let frame = "SYS_UPDATE:{\"config\":{\"general\":{\"city\":\"Москва\"}}}\n";
        let bytes = frame.as_bytes();
        // Split at every possible byte boundary, including inside multi-byte Cyrillic chars.
        for split_at in 1..bytes.len() {
            let mut buf = Vec::new();
            buf.extend_from_slice(&bytes[..split_at]);
            let first = drain_serial_lines(&mut buf);
            assert!(first.is_empty());

            buf.extend_from_slice(&bytes[split_at..]);
            let second = drain_serial_lines(&mut buf);
            assert_eq!(second.len(), 1);
            assert_eq!(second[0], frame.trim());
            assert!(buf.is_empty());
        }
    }

    #[test]
    fn test_take_commands_filters_by_session_and_port() {
        let mut queue = vec![
            QueuedCommand {
                connection_id: 1,
                port_name: "Serial: /dev/cu.usbmodemA".to_string(),
                payload: "SAVE_CFG:{\"a\":1}\n".to_string(),
            },
            QueuedCommand {
                connection_id: 2,
                port_name: "Serial: /dev/cu.usbmodemB".to_string(),
                payload: "SAVE_CFG:{\"b\":2}\n".to_string(),
            },
            QueuedCommand {
                connection_id: 2,
                port_name: "Serial: /dev/cu.usbmodemA".to_string(),
                payload: "GET_UPDATE\n".to_string(),
            },
        ];

        let taken = take_commands_for_session(&mut queue, 2, "Serial: /dev/cu.usbmodemB");
        assert_eq!(taken, vec!["SAVE_CFG:{\"b\":2}\n".to_string()]);
        assert!(queue.is_empty());
    }

    #[test]
    fn test_should_auto_switch_to_usb_matches_device_id() {
        assert!(should_auto_switch_to_usb("tinytosh-a590", Some("Tinytosh-A590")));
        assert!(!should_auto_switch_to_usb("tinytosh-a590", Some("tinytosh-b123")));
        assert!(!should_auto_switch_to_usb("tinytosh-a590", None));
        assert!(!should_auto_switch_to_usb("", Some("tinytosh-a590")));
    }

    #[test]
    fn test_extract_device_id_from_json() {
        let json = r#"{"config":{"network":{"device_id":"Tinytosh-A590"}}}"#;
        assert_eq!(extract_device_id_from_json(json), Some("tinytosh-a590".to_string()));
        assert_eq!(extract_device_id_from_json(r#"{"config":{}}"#), None);
    }

    #[test]
    fn test_parse_save_ack() {
        assert_eq!(parse_save_ack("SAVE_ACK:OK"), Some("OK"));
        assert_eq!(parse_save_ack("SAVE_ACK: ERR "), Some("ERR"));
        assert_eq!(parse_save_ack("SAVE_ACK:"), None);
        assert_eq!(parse_save_ack("SYS_UPDATE:{}"), None);
    }

    #[test]
    fn test_extract_ip_and_backup_filename() {
        let json = r#"{"config":{"network":{"device_id":"Tinytosh-A590","ip_address":"192.168.1.42"}}}"#;
        assert_eq!(extract_ip_from_json(json), Some("192.168.1.42".to_string()));
        assert_eq!(extract_ip_from_json(r#"{"config":{"network":{"ip_address":"0.0.0.0"}}}"#), None);
        assert_eq!(sanitize_backup_filename("Tinytosh-A590/.."), "Tinytosh-A590-config.json");
        assert_eq!(sanitize_backup_filename(""), "tinytosh-config.json");
    }

    #[test]
    fn test_validate_import_config_json() {
        let wrapped = r#"{"config":{"general":{"city":"Moscow"}}}"#;
        let parsed = validate_import_config_json(wrapped).unwrap();
        assert!(parsed.contains("\"Moscow\""));

        let direct = r#"{"screens":{"auto_cycle":1}}"#;
        assert!(validate_import_config_json(direct).is_ok());

        assert!(validate_import_config_json(r#"{"foo":"bar"}"#).is_err());
        assert!(validate_import_config_json("not json").is_err());
    }

    #[test]
    fn test_parse_ota_json_response() {
        assert!(parse_ota_json_response(200, r#"{"ok":true}"#).is_ok());
        assert_eq!(
            parse_ota_json_response(200, r#"{"ok":false,"error":"Clock not synced"}"#).unwrap_err(),
            "Clock not synced"
        );
        assert_eq!(
            parse_ota_json_response(503, r#"{"ok":false,"error":"Device busy"}"#).unwrap_err(),
            "Device busy"
        );
        assert_eq!(parse_ota_json_response(500, "plain error").unwrap_err(), "HTTP 500");
    }
}
