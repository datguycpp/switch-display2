mod audio;
#[cfg(target_os = "macos")]
mod mouse;
mod server;
mod ui;
use server::{Config, Server};
use std::{
    io,
    sync::{
        Arc,
        atomic::{AtomicBool, Ordering},
    },
    thread,
    time::Duration,
};

fn main() -> io::Result<()> {
    if std::env::args().len() == 1 || std::env::args().any(|a| a == "--snap" || a == "--dump") {
        ui::run();
        return Ok(());
    }
    let mut c = Config::default();
    let mut args = std::env::args().skip(1);
    let invalid = || io::Error::other("Invalid option or value. See --help");
    while let Some(arg) = args.next() {
        let mut value = || args.next().ok_or_else(invalid);
        match arg.as_str() {
            "--serve" => {}
            "--bind" => c.ip = value()?.parse().map_err(|_| invalid())?,
            "--lan" => c.ip = server::lan(),
            "--name" => c.name = value()?,
            "--port" => c.port = value()?.parse().map_err(|_| invalid())?,
            "--screen" => c.screen = Some(value()?.parse().map_err(|_| invalid())?),
            "--fps" => c.fps = value()?.parse().map_err(|_| invalid())?,
            "--mbps" => c.mbps = value()?.parse().map_err(|_| invalid())?,
            "--mouse" => c.mouse = true,
            "--audio" => c.audio = true,
            "--mjpeg" => c.jpeg = true,
            "--x264" => c.software = true,
            "--no-discovery" => c.discovery = false,
            "--help" => {
                println!(
                    "switch-display --serve [--bind IPv4 | --lan] [--port 8090] [--name NAME] [--screen INDEX] [--mouse] [--audio] [--mjpeg] [--x264] [--fps 30] [--mbps 6] [--no-discovery]\nDefault: loopback and test pattern."
                );
                return Ok(());
            }
            _ => return Err(invalid()),
        }
    }
    if !(1..=60).contains(&c.fps) || !(1..=30).contains(&c.mbps) || c.port == 0 {
        return Err(invalid());
    }
    let done = Arc::new(AtomicBool::new(false));
    let signal = done.clone();
    ctrlc::set_handler(move || signal.store(true, Ordering::Relaxed)).map_err(io::Error::other)?;
    let server = Server::start(c.clone())?;
    println!("Listening on {}:{} {}", c.ip, c.port, server.pin);
    let mut prev = String::new();
    while !done.load(Ordering::Relaxed) {
        let msg = server.status.lock().unwrap().clone();
        if prev != msg {
            println!("{msg}");
            prev = msg;
        }
        thread::sleep(Duration::from_millis(100));
    }
    Ok(())
}
