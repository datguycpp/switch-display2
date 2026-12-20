use crate::server::{Config, Server, lan};
use rune::{AppSpec, Color, Cx, El, TextStyle, col, el, oklch, row, text};
use std::time::Duration;

struct State {
    cfg: Config,
    server: Option<Server>,
    message: String,
}
fn init() -> State {
    State {
        cfg: Config {
            ip: lan(),
            ..Config::default()
        },
        server: None,
        message: "Ready to share".into(),
    }
}
fn label(s: impl Into<String>, size: f32, weight: f32, color: Color) -> El {
    text(s.into())
        .font(TextStyle::new(size, weight))
        .color(color)
}
fn ink() -> Color {
    oklch(0.95, 0.01, 250.)
}
fn muted() -> Color {
    oklch(0.74, 0.025, 250.)
}
fn mint() -> Color {
    oklch(0.86, 0.14, 165.)
}
fn base() -> Color {
    oklch(0.20, 0.018, 255.)
}
fn option(key: &'static str, name: &str, active: bool, change: fn(&mut Config)) -> El {
    el().key(key)
        .role("button")
        .label(name.to_string())
        .focusable(true)
        .grow(1.)
        .h(36.)
        .center()
        .radius(8.)
        .fill(if active {
            oklch(0.36, 0.066, 170.)
        } else {
            oklch(0.29, 0.018, 255.)
        })
        .child(label(
            name,
            13.,
            550.,
            if active { mint() } else { muted() },
        ))
        .on_press(move |s: &mut State| {
            if s.server.is_none() {
                change(&mut s.cfg);
                s.message = "Ready to share".into()
            }
        })
}
fn line(title: &str, buttons: Vec<El>) -> El {
    let mut group = row().w(312.).gap(6.);
    for button in buttons {
        group = group.child(button)
    }
    row()
        .center_y()
        .justify_between()
        .child(label(title, 14., 500., ink()))
        .child(group)
}
fn cycle(c: &mut Config) {
    #[cfg(target_os = "macos")]
    let count = crate::mouse::screens().len().max(1);
    #[cfg(not(target_os = "macos"))]
    let count = 1;
    c.screen = Some(c.screen.map_or(0, |n| (n + 1) % count));
}
fn toggle(s: &mut State) {
    if s.server.take().is_some() {
        s.cfg.mouse_pin = crate::server::new_pin();
        s.message = "Sharing stopped".into();
        return;
    }
    match Server::start(s.cfg.clone()) {
        Ok(server) => {
            s.message = "Waiting for Switch".into();
            s.server = Some(server)
        }
        Err(e) => s.message = e.to_string(),
    }
}
fn view(s: &State, _: &mut Cx<State>) -> El {
    let c = &s.cfg;
    let on = s.server.is_some();
    let screen = c
        .screen
        .map_or("Desktop".into(), |n| format!("Display {}  ›", n + 1));
    let action = if on { "Stop sharing" } else { "Start sharing" };
    let detail = if on {
        "Stop sharing to edit settings.".into()
    } else if c.mouse {
        format!(
            "Mouse PIN    {}     •     Note it before sharing",
            c.mouse_pin
        )
    } else {
        "Unencrypted stream. Use a trusted network.".into()
    };
    let mark = row()
        .gap(4.)
        .center_y()
        .child(el().size(9., 28.).radius(5.).fill(mint()))
        .child(el().size(22., 28.).radius(5.).fill(oklch(0.65, 0.14, 255.)));
    let mut settings = col()
        .gap(12.)
        .child(line(
            "Source",
            vec![
                option("test", "Test pattern", c.screen.is_none(), |c| {
                    c.screen = None;
                    c.mouse = false
                }),
                option("screen", &screen, c.screen.is_some(), cycle),
            ],
        ))
        .child(line(
            "Video",
            vec![
                option("h264", "H.264", !c.jpeg, |c| c.jpeg = false),
                option("jpeg", "MJPEG", c.jpeg, |c| c.jpeg = true),
            ],
        ))
        .child(line(
            "Frame rate",
            vec![
                option("15", "15 fps", c.fps == 15, |c| c.fps = 15),
                option("30", "30 fps", c.fps == 30, |c| c.fps = 30),
                option("60", "60 fps", c.fps == 60, |c| c.fps = 60),
            ],
        ));
    if !c.jpeg {
        settings = settings.child(line(
            "Bitrate",
            vec![
                option("4", "4 Mbps", c.mbps == 4, |c| c.mbps = 4),
                option("6", "6 Mbps", c.mbps == 6, |c| c.mbps = 6),
                option("10", "10 Mbps", c.mbps == 10, |c| c.mbps = 10),
            ],
        ));
    }
    settings = settings.child(line(
        "Sharing",
        vec![
            option("audio", "Audio", c.audio, |c| c.audio = !c.audio),
            option(
                "mouse",
                if c.screen.is_none() {
                    "View only"
                } else {
                    "Mouse"
                },
                c.mouse,
                |c| {
                    if c.screen.is_some() {
                        c.mouse = !c.mouse
                    }
                },
            ),
            option("discover", "Discovery", c.discovery, |c| {
                c.discovery = !c.discovery
            }),
        ],
    ));
    col().w_full().h_full().fill(base()).center().child(
        col()
            .w(472.)
            .gap(20.)
            .child(row().center_y().gap(14.).child(mark).child(label(
                "Switch Display",
                25.,
                650.,
                ink(),
            )))
            .child(
                col()
                    .padding(17.)
                    .gap(6.)
                    .radius(14.)
                    .fill(oklch(0.255, 0.023, 255.))
                    .child(
                        row()
                            .center_y()
                            .justify_between()
                            .child(label(
                                &s.message,
                                14.,
                                600.,
                                if on { mint() } else { ink() },
                            ))
                            .child(label(format!("{}:{}", c.ip, c.port), 13., 500., muted())),
                    )
                    .child(label(
                        format!(
                            "{}   /   1280 × 720",
                            c.name.chars().take(28).collect::<String>()
                        ),
                        13.,
                        450.,
                        muted(),
                    )),
            )
            .child(settings)
            .child(
                col()
                    .gap(10.)
                    .child(label(detail, 13., 450., muted()))
                    .child(
                        el().key("share")
                            .role("button")
                            .label(action)
                            .focusable(true)
                            .h(48.)
                            .radius(11.)
                            .center()
                            .fill(if on { oklch(0.79, 0.12, 32.) } else { mint() })
                            .child(label(action, 15., 650., base()))
                            .on_press(toggle),
                    ),
            ),
    )
}
pub fn run() {
    rune::run(AppSpec {
        min_size: Some((530., 600.)),
        poll: Some(|s: &mut State, _, tx| {
            if let Some(server) = &s.server {
                tx.wake_after(Duration::from_millis(300));
                let next = server.status.lock().unwrap().clone();
                if next != s.message {
                    s.message = next;
                    return true;
                }
            }
            false
        }),
        ..AppSpec::new("Switch Display", (552., 620.), init, view)
    });
}

#[test]
fn change_source_and_start_stop() {
    use rune::{Env, Runtime};
    let mut state = init();
    state.cfg.ip = std::net::Ipv4Addr::LOCALHOST;
    state.cfg.port = 0;
    let mut rt = Runtime::new(
        state,
        view,
        (552., 620.),
        Env {
            scale: 2.,
            system_dark: true,
        },
    );
    rt.frame(0.);
    let mut t = 0.;
    let mut tap = |rt: &mut Runtime<State>, key: &str| {
        let (x, y) = rt.find(key).unwrap();
        rt.pointer_down(x, y);
        rt.pointer_up(x, y);
        t += 0.1;
        rt.frame(t);
    };
    tap(&mut rt, "jpeg");
    tap(&mut rt, "audio");
    assert!(rt.state.cfg.jpeg && rt.state.cfg.audio);
    tap(&mut rt, "share");
    assert!(rt.state.server.is_some());
    tap(&mut rt, "h264");
    assert!(rt.state.cfg.jpeg);
    tap(&mut rt, "share");
    assert!(rt.state.server.is_none());
}
