use crate::server::{Process, spawn};
use std::{
    io::{self, Read},
    net::{IpAddr, UdpSocket},
    process::Command,
    thread,
};

pub fn token(request: &str) -> Option<u64> {
    let (_, v) = request.lines().find_map(|l| {
        l.split_once(':')
            .filter(|(k, _)| k.eq_ignore_ascii_case("X-Switch-Opus"))
    })?;
    let v = v.trim();
    if v.len() != 16 || !v.bytes().all(|b| b.is_ascii_hexdigit()) {
        return None;
    }
    u64::from_str_radix(v, 16).ok()
}
pub struct Audio {
    child: Option<Process>,
    worker: Option<thread::JoinHandle<()>>,
}
impl Drop for Audio {
    fn drop(&mut self) {
        drop(self.child.take());
        if let Some(w) = self.worker.take() {
            let _ = w.join();
        }
    }
}
pub fn start(ip: IpAddr, token: u64, test: bool) -> io::Result<Audio> {
    let mut encoder = opus::Encoder::new(48000, opus::Channels::Stereo, opus::Application::Audio)
        .map_err(io::Error::other)?;
    let udp = UdpSocket::bind("0.0.0.0:0")?;
    udp.set_nonblocking(true)?;
    let mut child = if test {
        spawn(crate::server::ffmpeg().args([
            "-nostdin",
            "-loglevel",
            "error",
            "-re",
            "-f",
            "lavfi",
            "-i",
            "aevalsrc=0.04*sin(440*2*PI*t)|0.04*sin(660*2*PI*t):s=48000",
            "-f",
            "f32le",
            "pipe:1",
        ]))?
    } else {
        let sibling = std::env::current_exe()?.with_file_name("SystemAudio");
        let helper = if sibling.is_file() {
            sibling
        } else {
            std::path::PathBuf::from(env!("OUT_DIR")).join("SystemAudio")
        };
        spawn(&mut Command::new(helper))?
    };
    let mut pipe = child.0.stdout.take().unwrap();
    let worker = thread::spawn(move || {
        let mut raw = [0; 7680];
        let mut pcm = [0f32; 1920];
        let mut data = [0; 1214];
        data[..4].copy_from_slice(b"SDO1");
        data[4..12].copy_from_slice(&token.to_be_bytes());
        let mut seq = 0u16;
        while pipe.read_exact(&mut raw).is_ok() {
            for (sample, b) in pcm.iter_mut().zip(raw.chunks_exact(4)) {
                *sample = f32::from_le_bytes(b.try_into().unwrap());
            }
            let Ok(n) = encoder.encode_float(&pcm, &mut data[14..]) else {
                break;
            };
            data[12..14].copy_from_slice(&seq.to_be_bytes());
            let _ = udp.send_to(&data[..14 + n], (ip, 8093));
            seq = seq.wrapping_add(1);
        }
    });
    Ok(Audio {
        child: Some(child),
        worker: Some(worker),
    })
}
