use crate::server::{Config, Stop, stopped};
use core_graphics::{
    display::CGDisplay,
    event::{CGEvent, CGEventTapLocation, CGEventType::*, CGMouseButton},
    event_source::{CGEventSource, CGEventSourceStateID},
    geometry::{CGPoint, CGRect},
};
use std::{
    io::{self, Read, Write},
    net::{TcpListener, TcpStream},
    thread,
    time::Duration,
};

#[link(name = "CoreGraphics", kind = "framework")]
unsafe extern "C" {
    fn CGPreflightPostEventAccess() -> bool;
}
pub fn screens() -> Vec<u32> {
    CGDisplay::active_displays().unwrap_or_default()
}
pub fn start(c: &Config, stop: Stop, pin: String) -> io::Result<thread::JoinHandle<()>> {
    let id = c
        .screen
        .and_then(|i| screens().get(i).copied())
        .ok_or_else(|| io::Error::other("Select a Mac screen first"))?;
    // This CoreGraphics permission check takes no pointers and never posts an event.
    if !unsafe { CGPreflightPostEventAccess() } {
        return Err(io::Error::other("Allow Accessibility in Mac settings"));
    }
    let listener = TcpListener::bind((c.ip, 8091))?;
    listener.set_nonblocking(true)?;
    Ok(thread::spawn(move || {
        while !stopped(&stop) {
            if let Ok((mut socket, _)) = listener.accept() {
                let _ = session(
                    &mut socket,
                    pin.as_bytes(),
                    CGDisplay::new(id).bounds(),
                    &stop,
                );
            } else {
                thread::sleep(Duration::from_millis(30))
            }
        }
    }))
}
fn touch(bounds: CGRect, x: i16, y: i16) -> Option<CGPoint> {
    let (w, h) = (bounds.size.width, bounds.size.height);
    let scale = (1280. / w).min(720. / h);
    let (px, py) = (
        (x as f64 - 640.) / scale + w / 2.,
        (y as f64 - 360.) / scale + h / 2.,
    );
    if !(0.0..w).contains(&px) || !(0.0..h).contains(&py) {
        return None;
    }
    Some(CGPoint::new(
        bounds.origin.x + px.floor(),
        bounds.origin.y + py.floor(),
    ))
}
struct Pointer {
    held: u8,
    pos: CGPoint,
}
fn source() -> io::Result<CGEventSource> {
    CGEventSource::new(CGEventSourceStateID::HIDSystemState)
        .map_err(|_| io::Error::other("Pointer unavailable"))
}
impl Pointer {
    fn apply(&mut self, pos: CGPoint, button: u8) -> io::Result<()> {
        if self.held != button && self.held != 0 {
            let right = self.held == 2;
            CGEvent::new_mouse_event(
                source()?,
                if right { RightMouseUp } else { LeftMouseUp },
                self.pos,
                if right {
                    CGMouseButton::Right
                } else {
                    CGMouseButton::Left
                },
            )
            .map_err(|_| io::Error::other("Mouse up"))?
            .post(CGEventTapLocation::HID);
            self.held = 0;
        }
        let kind = match (button, self.held) {
            (1, 0) => LeftMouseDown,
            (2, 0) => RightMouseDown,
            (1, _) => LeftMouseDragged,
            (2, _) => RightMouseDragged,
            _ => MouseMoved,
        };
        if self.pos.x != pos.x || self.pos.y != pos.y || button != self.held {
            CGEvent::new_mouse_event(
                source()?,
                kind,
                pos,
                if button == 2 {
                    CGMouseButton::Right
                } else {
                    CGMouseButton::Left
                },
            )
            .map_err(|_| io::Error::other("Mouse move"))?
            .post(CGEventTapLocation::HID);
            self.pos = pos;
            self.held = button;
        }
        Ok(())
    }
}
impl Drop for Pointer {
    fn drop(&mut self) {
        let _ = self.apply(self.pos, 0);
    }
}
fn session(socket: &mut TcpStream, pin: &[u8], b: CGRect, stop: &Stop) -> io::Result<()> {
    socket.set_read_timeout(Some(Duration::from_millis(1500)))?;
    let mut auth = [0; 8];
    socket.read_exact(&mut auth)?;
    if auth != pin {
        thread::sleep(Duration::from_millis(250));
        return Ok(());
    }
    socket.write_all(b"K")?;
    let mut p = Pointer {
        held: 0,
        pos: CGPoint::new(-1., -1.),
    };
    let mut data = [0; 6];
    while !stopped(stop) {
        socket.read_exact(&mut data)?;
        if stopped(stop) {
            break;
        }
        let [a, z, d, e, flags, wheel] = data;
        let (x, y) = (i16::from_be_bytes([a, z]), i16::from_be_bytes([d, e]));
        if !matches!(flags, 0..=2 | 5) || (wheel as i8).unsigned_abs() > 3 {
            break;
        }
        let pos = if flags == 5 {
            let Some(pos) = touch(b, x, y) else {
                p.apply(p.pos, 0)?;
                continue;
            };
            pos
        } else {
            if x.unsigned_abs() > 128 || y.unsigned_abs() > 128 {
                break;
            }
            if data == [0; 6] {
                p.apply(p.pos, 0)?;
                continue;
            }
            let at = if p.held != 0 {
                p.pos
            } else {
                CGEvent::new(source()?)
                    .map_err(|_| io::Error::other("Cursor"))?
                    .location()
            };
            CGPoint::new(
                (at.x + x as f64).clamp(b.origin.x, b.origin.x + b.size.width - 1.),
                (at.y + y as f64).clamp(b.origin.y, b.origin.y + b.size.height - 1.),
            )
        };
        p.apply(pos, flags & 3)?;
        if wheel != 0 {
            CGEvent::new_scroll_event(source()?, 1, 1, wheel as i8 as i32, 0, 0)
                .map_err(|_| io::Error::other("Scroll"))?
                .post(CGEventTapLocation::HID)
        }
    }
    Ok(())
}
#[test]
fn maps_letterbox() {
    let b = CGRect::new(
        &CGPoint::new(-720., 0.),
        &core_graphics::geometry::CGSize::new(720., 720.),
    );
    let p = touch(b, 640, 360).unwrap();
    assert_eq!((p.x, p.y), (-360., 360.));
    assert!(touch(b, 279, 300).is_none());
}
