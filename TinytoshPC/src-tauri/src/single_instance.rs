use std::env;
use std::fs::{self, File, OpenOptions, TryLockError};
use std::io::{Read, Write};
use std::net::{SocketAddr, TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::thread;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

const WAKE_RETRY_ATTEMPTS: usize = 5;
const WAKE_RETRY_DELAY_MS: u64 = 100;
const WAKE_IO_TIMEOUT_MS: u64 = 500;

pub enum AcquireResult {
    Primary(SingleInstanceGuard),
    AlreadyRunning,
}

pub struct SingleInstanceGuard {
    _lock_file: Option<File>,
    wake_path: PathBuf,
    listener: Option<TcpListener>,
    token: String,
}

impl SingleInstanceGuard {
    pub fn start_wake_listener<F>(&mut self, on_activate: F)
    where
        F: Fn() + Send + 'static,
    {
        let Some(listener) = self.listener.take() else {
            return;
        };
        let expected = format!("SHOW {}", self.token);
        thread::spawn(move || {
            for stream in listener.incoming() {
                let Ok(mut stream) = stream else {
                    continue;
                };
                let _ = stream.set_read_timeout(Some(Duration::from_millis(WAKE_IO_TIMEOUT_MS)));
                let mut buf = [0u8; 128];
                if let Ok(n) = stream.read(&mut buf) {
                    let msg = String::from_utf8_lossy(&buf[..n]);
                    if msg.trim() == expected {
                        on_activate();
                    }
                }
            }
        });
    }
}

impl Drop for SingleInstanceGuard {
    fn drop(&mut self) {
        if self._lock_file.is_some() {
            let _ = fs::remove_file(&self.wake_path);
        }
    }
}

pub fn acquire(notify_existing: bool) -> AcquireResult {
    acquire_in(&env::temp_dir(), &current_user_tag(), notify_existing)
}

fn current_user_tag() -> String {
    let raw = env::var("USERNAME")
        .or_else(|_| env::var("USER"))
        .unwrap_or_default();
    sanitize_user_tag(&raw)
}

fn sanitize_user_tag(raw: &str) -> String {
    let safe: String = raw
        .chars()
        .filter(|c| c.is_ascii_alphanumeric() || *c == '-' || *c == '_')
        .take(32)
        .collect();
    if safe.is_empty() {
        "default".to_string()
    } else {
        safe.to_lowercase()
    }
}

fn instance_paths(base_dir: &Path, user_tag: &str) -> (PathBuf, PathBuf) {
    let lock_path = base_dir.join(format!("com.tinytosh.pc.{}.lock", user_tag));
    let wake_path = base_dir.join(format!("com.tinytosh.pc.{}.wake", user_tag));
    (lock_path, wake_path)
}

fn parse_wake_file(content: &str) -> Option<(u16, String)> {
    let mut lines = content.lines();
    let port: u16 = lines.next()?.trim().parse().ok()?;
    let token = lines.next()?.trim();
    if port == 0 || token.is_empty() {
        return None;
    }
    Some((port, token.to_string()))
}

fn generate_token() -> String {
    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_nanos();
    format!("{}-{}", std::process::id(), nanos)
}

fn notify_running_instance(wake_path: &Path) -> bool {
    for attempt in 0..WAKE_RETRY_ATTEMPTS {
        if let Ok(content) = fs::read_to_string(wake_path) {
            if let Some((port, token)) = parse_wake_file(&content) {
                let addr = SocketAddr::from(([127, 0, 0, 1], port));
                if let Ok(mut stream) =
                    TcpStream::connect_timeout(&addr, Duration::from_millis(WAKE_IO_TIMEOUT_MS))
                {
                    let _ =
                        stream.set_write_timeout(Some(Duration::from_millis(WAKE_IO_TIMEOUT_MS)));
                    let msg = format!("SHOW {}\n", token);
                    if stream.write_all(msg.as_bytes()).is_ok() {
                        let _ = stream.flush();
                        return true;
                    }
                }
            }
        }
        if attempt + 1 < WAKE_RETRY_ATTEMPTS {
            thread::sleep(Duration::from_millis(WAKE_RETRY_DELAY_MS));
        }
    }
    false
}

fn acquire_in(base_dir: &Path, user_tag: &str, notify_existing: bool) -> AcquireResult {
    let (lock_path, wake_path) = instance_paths(base_dir, user_tag);

    let file = match OpenOptions::new()
        .read(true)
        .write(true)
        .create(true)
        .open(&lock_path)
    {
        Ok(f) => f,
        Err(_) => {
            return AcquireResult::Primary(SingleInstanceGuard {
                _lock_file: None,
                wake_path,
                listener: None,
                token: String::new(),
            });
        }
    };

    match file.try_lock() {
        Ok(()) => {
            let token = generate_token();
            let listener = match TcpListener::bind("127.0.0.1:0") {
                Ok(l) => {
                    if let Ok(addr) = l.local_addr() {
                        let _ = fs::write(&wake_path, format!("{}\n{}\n", addr.port(), token));
                    }
                    Some(l)
                }
                Err(_) => None,
            };

            AcquireResult::Primary(SingleInstanceGuard {
                _lock_file: Some(file),
                wake_path,
                listener,
                token,
            })
        }
        Err(TryLockError::WouldBlock) => {
            if notify_existing {
                let _ = notify_running_instance(&wake_path);
            }
            AcquireResult::AlreadyRunning
        }
        Err(TryLockError::Error(_)) => AcquireResult::Primary(SingleInstanceGuard {
            _lock_file: None,
            wake_path,
            listener: None,
            token: String::new(),
        }),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::mpsc;

    fn make_test_dir(label: &str) -> PathBuf {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap_or_default()
            .as_nanos();
        let dir = env::temp_dir().join(format!(
            "tinytosh-single-instance-test-{}-{}-{}",
            label,
            std::process::id(),
            nanos
        ));
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn test_sanitize_user_tag() {
        assert_eq!(sanitize_user_tag("Alice_01"), "alice_01");
        assert_eq!(sanitize_user_tag("DOMAIN\\User Name"), "domainusername");
        assert_eq!(sanitize_user_tag("   "), "default");
    }

    #[test]
    fn test_parse_wake_file() {
        assert_eq!(
            parse_wake_file("54321\nabc-123\n"),
            Some((54321, "abc-123".to_string()))
        );
        assert_eq!(parse_wake_file("0\nabc\n"), None);
        assert_eq!(parse_wake_file("54321\n\n"), None);
        assert_eq!(parse_wake_file("not-a-port\nabc\n"), None);
    }

    #[test]
    fn test_second_instance_blocked_until_primary_drops() {
        let dir = make_test_dir("block");
        let primary = match acquire_in(&dir, "tester", false) {
            AcquireResult::Primary(guard) => guard,
            AcquireResult::AlreadyRunning => panic!("first instance should acquire lock"),
        };

        assert!(matches!(
            acquire_in(&dir, "tester", false),
            AcquireResult::AlreadyRunning
        ));

        drop(primary);

        let reacquired = acquire_in(&dir, "tester", false);
        assert!(matches!(reacquired, AcquireResult::Primary(_)));
        drop(reacquired);

        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn test_second_instance_notifies_primary_listener() {
        let dir = make_test_dir("notify");
        let mut primary = match acquire_in(&dir, "tester", false) {
            AcquireResult::Primary(guard) => guard,
            AcquireResult::AlreadyRunning => panic!("first instance should acquire lock"),
        };

        let (tx, rx) = mpsc::channel();
        primary.start_wake_listener(move || {
            let _ = tx.send(());
        });

        assert!(matches!(
            acquire_in(&dir, "tester", true),
            AcquireResult::AlreadyRunning
        ));
        assert!(rx.recv_timeout(Duration::from_secs(2)).is_ok());

        drop(primary);
        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn test_minimized_second_instance_does_not_notify_primary() {
        let dir = make_test_dir("minimized");
        let mut primary = match acquire_in(&dir, "tester", false) {
            AcquireResult::Primary(guard) => guard,
            AcquireResult::AlreadyRunning => panic!("first instance should acquire lock"),
        };

        let (tx, rx) = mpsc::channel();
        primary.start_wake_listener(move || {
            let _ = tx.send(());
        });

        assert!(matches!(
            acquire_in(&dir, "tester", false),
            AcquireResult::AlreadyRunning
        ));
        assert!(rx.recv_timeout(Duration::from_millis(200)).is_err());

        drop(primary);
        let _ = fs::remove_dir_all(&dir);
    }
}
