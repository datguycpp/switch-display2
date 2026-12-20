use std::{
    io::{self, BufRead, BufReader, Read, Write},
    net::*,
    process::{Child, Command, Stdio},
    sync::{
        Arc, Mutex,
        atomic::{AtomicBool, Ordering},
        mpsc,
    },
    thread,
    time::{Duration, Instant},
};

#[derive(Clone)]
pub struct Config {
    pub ip: Ipv4Addr,
    pub port: u16,
    pub name: String,
    pub screen: Option<usize>,
    pub jpeg: bool,
    pub software: bool,
    pub fps: u32,
    pub mbps: u32,
    pub audio: bool,
    pub mouse: bool,
    pub mouse_pin: String,
    pub discovery: bool,
}
impl Default for Config {
    fn default() -> Self {
        let name = Command::new("hostname")
            .output()
            .ok()
            .map(|o| {
                String::from_utf8_lossy(&o.stdout)
                    .trim()
                    .split('.')
                    .next()
                    .unwrap_or("")
                    .to_owned()
            })
            .unwrap_or_default();
        Self {
            ip: Ipv4Addr::LOCALHOST,
            port: 8090,
            name,
            screen: None,
            jpeg: false,
            software: !cfg!(target_os = "macos"),
            fps: 30,
            mbps: 6,
            audio: false,
            mouse: false,
            mouse_pin: new_pin(),
            discovery: true,
        }
    }
}
pub fn lan() -> Ipv4Addr {
    (|| -> io::Result<_> {
        let s = UdpSocket::bind("0.0.0.0:0")?;
        s.connect("192.0.2.1:80")?;
        Ok(s.local_addr()?.ip())
    })()
    .ok()
    .and_then(|ip| {
        if let IpAddr::V4(v) = ip {
            Some(v)
        } else {
            None
        }
    })
    .unwrap_or(Ipv4Addr::LOCALHOST)
}
pub type Stop = Arc<AtomicBool>;
pub fn stopped(s: &Stop) -> bool {
    s.load(Ordering::Relaxed)
}
pub struct Server {
    stop: Stop,
    workers: Vec<thread::JoinHandle<()>>,
    pub status: Arc<Mutex<String>>,
    pub pin: String,
}
impl Drop for Server {
    fn drop(&mut self) {
        self.stop.store(true, Ordering::Relaxed);
        for worker in self.workers.drain(..) {
            let _ = worker.join();
        }
    }
}
pub struct Process(pub Child);
impl Drop for Process {
    fn drop(&mut self) {
        let _ = self.0.kill();
        let _ = self.0.wait();
    }
}
pub fn spawn(c: &mut Command) -> io::Result<Process> {
    c.stdin(Stdio::null())
        .stdout(Stdio::piped())
        .spawn()
        .map(Process)
}
fn video(c: &Config) -> io::Result<Process> {
    // libx264 is an explicit CLI option outside the bundled encoder set.
    let mut cmd = if c.software && !c.jpeg {
        external_ffmpeg()
    } else {
        ffmpeg()
    };
    let fps = c.fps.to_string();
    cmd.args(["-nostdin", "-hide_banner", "-loglevel", "error"]);
    if let Some(n) = c.screen {
        if cfg!(target_os = "macos") {
            cmd.args([
                "-f",
                "avfoundation",
                "-framerate",
                &fps,
                "-pixel_format",
                "nv12",
                "-capture_cursor",
                "1",
                "-i",
                &format!("Capture screen {n}:none"),
            ]);
        } else if cfg!(windows) {
            cmd.args(["-f", "gdigrab", "-framerate", &fps, "-i", "desktop"]);
        } else {
            cmd.args([
                "-f",
                "x11grab",
                "-framerate",
                &fps,
                "-i",
                &std::env::var("DISPLAY").unwrap_or_else(|_| ":0".into()),
            ]);
        }
    } else {
        cmd.args([
            "-re",
            "-f",
            "lavfi",
            "-i",
            &format!("testsrc2=size=1280x720:rate={fps}"),
        ]);
    }
    cmd.args(["-an","-vf","scale=1280:720:force_original_aspect_ratio=decrease:force_divisible_by=2,pad=1280:720:(ow-iw)/2:(oh-ih)/2,setsar=1","-fps_mode","passthrough"]);
    if c.jpeg {
        cmd.args([
            "-pix_fmt",
            "yuvj420p",
            "-c:v",
            "mjpeg",
            "-q:v",
            "8",
            "-f",
            "mpjpeg",
            "-boundary_tag",
            "frame",
        ]);
    } else {
        if c.software {
            cmd.args([
                "-pix_fmt",
                "yuv420p",
                "-c:v",
                "libx264",
                "-preset",
                "ultrafast",
                "-tune",
                "zerolatency",
            ]);
        } else {
            cmd.args([
                "-pix_fmt",
                "nv12",
                "-c:v",
                "h264_videotoolbox",
                "-allow_sw",
                "0",
                "-realtime",
                "1",
            ]);
        }
        cmd.args([
            "-bf",
            "0",
            "-g",
            &fps,
            "-b:v",
            &format!("{}M", c.mbps),
            "-bsf:v",
            "h264_metadata=aud=insert",
            "-f",
            "h264",
        ]);
    }
    spawn(cmd.args(["-flush_packets", "1", "pipe:1"]))
}
fn discover(sock: UdpSocket, c: Config, stop: Stop) {
    let mut data = [0; 128];
    let mut next = Instant::now();
    let name: String = c
        .name
        .chars()
        .take(28)
        .map(|ch| {
            if ch.is_ascii_alphanumeric() || " ._-".contains(ch) {
                ch
            } else {
                '_'
            }
        })
        .collect();
    while !stopped(&stop) {
        let Ok((22, peer)) = sock.recv_from(&mut data) else {
            continue;
        };
        let IpAddr::V4(ip) = peer.ip() else { continue };
        if !(ip.is_private() || ip.is_link_local() || ip.is_loopback())
            || Instant::now() < next
            || &data[..6] != b"SD2?1 "
            || !data[6..22].iter().all(u8::is_ascii_hexdigit)
        {
            continue;
        }
        let Ok(route) = UdpSocket::bind("0.0.0.0:0") else {
            continue;
        };
        if route.connect(peer).is_err()
            || (!c.ip.is_unspecified()
                && route.local_addr().ok().map(|a| a.ip()) != Some(c.ip.into()))
        {
            continue;
        }
        let reply = format!(
            "SD2!1 {} {} {} {}",
            String::from_utf8_lossy(&data[6..22]),
            if c.jpeg { "J" } else { "H" },
            c.mouse as u8,
            if name.trim().is_empty() {
                "Computer"
            } else {
                name.trim()
            }
        );
        let _ = sock.send_to(reply.as_bytes(), peer);
        next = Instant::now() + Duration::from_millis(50);
    }
}
impl Server {
    pub fn start(c: Config) -> io::Result<Self> {
        let listener = TcpListener::bind((c.ip, c.port))?;
        listener.set_nonblocking(true)?;
        let mut server = Self {
            stop: Arc::default(),
            workers: vec![],
            status: Arc::new(Mutex::new("Waiting for Switch".into())),
            pin: String::new(),
        };
        if c.mouse {
            #[cfg(target_os = "macos")]
            {
                server.pin = c.mouse_pin.clone();
                server.workers.push(crate::mouse::start(
                    &c,
                    server.stop.clone(),
                    server.pin.clone(),
                )?);
            }
            #[cfg(not(target_os = "macos"))]
            return Err(io::Error::other("Mouse control requires macOS"));
        }
        if c.discovery && !c.ip.is_loopback() && c.port == 8090 {
            let udp = UdpSocket::bind("0.0.0.0:8092")?;
            udp.set_read_timeout(Some(Duration::from_millis(100)))?;
            let (cfg, stop) = (c.clone(), server.stop.clone());
            server
                .workers
                .push(thread::spawn(move || discover(udp, cfg, stop)));
        }
        let (stop, status) = (server.stop.clone(), server.status.clone());
        server.workers.push(thread::spawn(move || {
            while !stopped(&stop) {
                if let Ok((mut stream, peer)) = listener.accept() {
                    let result = serve(&mut stream, &c, &stop, &status);
                    let msg = match result {
                        Err(e)
                            if !matches!(
                                e.kind(),
                                io::ErrorKind::BrokenPipe | io::ErrorKind::ConnectionReset
                            ) =>
                        {
                            format!("Stream error: {e}")
                        }
                        _ => format!("Disconnected • {peer}"),
                    };
                    *status.lock().unwrap() = msg;
                } else {
                    thread::sleep(Duration::from_millis(30))
                }
            }
        }));
        Ok(server)
    }
}
fn serve(s: &mut TcpStream, c: &Config, stop: &Stop, status: &Mutex<String>) -> io::Result<()> {
    s.set_read_timeout(Some(Duration::from_millis(500)))?;
    s.set_write_timeout(Some(Duration::from_secs(1)))?;
    s.set_nodelay(true)?;
    let mut request = Vec::new();
    while request.len() < 8192 && !stopped(stop) {
        let mut b = [0; 1024];
        let n = s.read(&mut b)?;
        if n == 0 {
            return Ok(());
        }
        request.extend_from_slice(&b[..n]);
        if request.ends_with(b"\r\n\r\n") {
            break;
        }
    }
    let request = String::from_utf8_lossy(&request);
    let path = if c.jpeg { "mjpeg" } else { "h264" };
    if !request.ends_with("\r\n\r\n") || !request.starts_with(&format!("GET /{path} HTTP/1.")) {
        return s.write_all(b"HTTP/1.0 404 Not Found\r\n\r\n");
    }
    let mut proc = video(c)?;
    let mut pipe = proc.0.stdout.take().unwrap();
    let (tx, rx) = mpsc::sync_channel(3);
    let jpeg = c.jpeg;
    thread::spawn(move || -> io::Result<()> {
        let mut buf = vec![0; 65536];
        if jpeg {
            let mut r = BufReader::new(pipe);
            loop {
                let mut line = String::new();
                if r.read_line(&mut line)? == 0 {
                    break;
                }
                if !line.eq_ignore_ascii_case("--frame\r\n") {
                    continue;
                }
                line.clear();
                r.read_line(&mut line)?;
                line.clear();
                r.read_line(&mut line)?;
                let Some(len) = line
                    .split_once(':')
                    .and_then(|(_, n)| n.trim().parse::<usize>().ok())
                    .filter(|n| *n <= 4194304)
                else {
                    break;
                };
                line.clear();
                r.read_line(&mut line)?;
                let mut frame =
                    format!("--frame\r\nContent-Type: image/jpeg\r\nContent-Length: {len}\r\n\r\n")
                        .into_bytes();
                let offset = frame.len();
                frame.resize(offset + len, 0);
                r.read_exact(&mut frame[offset..])?;
                frame.extend_from_slice(b"\r\n");
                if tx.send(frame).is_err() {
                    break;
                }
            }
        } else {
            loop {
                let n = pipe.read(&mut buf)?;
                if n == 0 || tx.send(buf[..n].to_vec()).is_err() {
                    break;
                }
            }
        }
        Ok(())
    });
    let mut first = true;
    let mut _audio = None;
    let mut last = Instant::now();
    while !stopped(stop) {
        match rx.recv_timeout(Duration::from_millis(50)) {
            Ok(bytes) => {
                if first {
                    let mime = if jpeg {
                        "multipart/x-mixed-replace; boundary=frame"
                    } else {
                        "video/h264"
                    };
                    write!(
                        s,
                        "HTTP/1.0 200 OK\r\nContent-Type: {mime}\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"
                    )?;
                    *status.lock().unwrap() = format!("Streaming to {}", s.peer_addr()?.ip());
                    first = false;
                    if c.audio {
                        if let Some(token) = crate::audio::token(&request) {
                            _audio = Some(crate::audio::start(
                                s.peer_addr()?.ip(),
                                token,
                                c.screen.is_none(),
                            )?);
                        }
                    }
                }
                last = Instant::now();
                s.write_all(&bytes)?;
            }
            Err(mpsc::RecvTimeoutError::Timeout) if last.elapsed() < Duration::from_secs(10) => {
                continue;
            }
            _ => return Err(io::Error::other("FFmpeg stopped or stalled")),
        }
    }
    Ok(())
}

pub fn ffmpeg() -> Command {
    if let Ok(exe) = std::env::current_exe() {
        if let Some(dir) = exe.parent().filter(|p| p.ends_with("Contents/MacOS")) {
            return Command::new(dir.join("ffmpeg"));
        }
    }
    external_ffmpeg()
}

// Finder does not normally inherit the shell's Homebrew PATH.
fn external_ffmpeg() -> Command {
    if cfg!(target_os = "macos") {
        for path in ["/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg"] {
            if std::path::Path::new(path).is_file() {
                return Command::new(path);
            }
        }
    }
    Command::new("ffmpeg")
}

pub fn new_pin() -> String {
    format!("{:08}", rand::random_range(0..100000000u32))
}

#[test]
fn local_discovery() {
    let udp = UdpSocket::bind("127.0.0.1:0").unwrap();
    udp.set_read_timeout(Some(Duration::from_millis(80)))
        .unwrap();
    let addr = udp.local_addr().unwrap();
    let stop: Stop = Arc::default();
    let cancel = stop.clone();
    let worker = thread::spawn(move || {
        discover(
            udp,
            Config {
                name: "Test Mac".into(),
                ..Config::default()
            },
            cancel,
        )
    });
    let client = UdpSocket::bind("127.0.0.1:0").unwrap();
    client
        .set_read_timeout(Some(Duration::from_secs(2)))
        .unwrap();
    client.send_to(b"SD2?1 0123456789abcdef", addr).unwrap();
    let mut buf = [0; 96];
    let n = client.recv(&mut buf).unwrap();
    stop.store(true, Ordering::Relaxed);
    worker.join().unwrap();
    assert_eq!(&buf[..n], b"SD2!1 0123456789abcdef H 0 Test Mac");
}
