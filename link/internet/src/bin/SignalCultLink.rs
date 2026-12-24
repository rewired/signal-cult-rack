#![cfg_attr(windows, windows_subsystem = "windows")]

fn main() -> Result<(), Box<dyn std::error::Error>> {
    use base64::{Engine, engine::general_purpose::STANDARD};
    use sc_link::Event as Status;
    use serde_json::{Value, json};
    use std::sync::Arc;
    use tao::{
        dpi::LogicalSize,
        event::{Event, WindowEvent},
        event_loop::{ControlFlow, EventLoopBuilder},
        window::WindowBuilder,
    };
    use tokio::sync::oneshot;
    enum Message {
        Request(String),
        Status(Status),
        Done(String),
    }
    let events = EventLoopBuilder::<Message>::with_user_event().build();
    let window = WindowBuilder::new()
        .with_title("Signal Cult Link")
        .with_inner_size(LogicalSize::new(560., 706.))
        .with_min_inner_size(LogicalSize::new(400., 480.))
        .build(&events)?;
    let proxy = events.create_proxy();
    let ipc = proxy.clone();
    let html = include_str!("../ui.html")
        .replace(
            "@tokens@",
            include_str!("../../../../shared/kit/docs/tokens.css"),
        )
        .replace(
            "@logo@",
            include_str!("../../../../shared/kit/assets/brand/signal-cult-dark.svg"),
        )
        .replace(
            "@font@",
            &STANDARD.encode(include_bytes!(
                "../../../../shared/kit/assets/brand/Oxanium-SemiBold.ttf"
            )),
        );
    let first_load = std::cell::Cell::new(true);
    let builder = wry::WebViewBuilder::new()
        .with_incognito(true)
        .with_background_color((13, 14, 17, 255))
        .with_navigation_handler(move |_| first_load.replace(false))
        .with_html(html)
        .with_ipc_handler(move |req| {
            let _ = ipc.send_event(Message::Request(req.into_body()));
        });
    #[cfg(target_os = "linux")]
    let view = {
        use tao::platform::unix::WindowExtUnix;
        use wry::WebViewBuilderExtUnix;
        builder.build_gtk(window.default_vbox().ok_or("Missing GTK container")?)?
    };
    #[cfg(not(target_os = "linux"))]
    let view = builder.build(&window)?;
    let smoke = std::env::args().any(|a| a == "--smoke-test");
    if smoke {
        std::thread::spawn(|| {
            std::thread::sleep(std::time::Duration::from_secs(30));
            eprintln!("No UI handshake within 30 seconds");
            std::process::exit(1);
        });
    }
    let mut cancel: Option<oneshot::Sender<()>> = None;
    let mut busy = false;
    events.run(move |event, _, flow| {
        *flow = ControlFlow::Wait;
        let _keep_alive = &window;
        let update = |data: Value| {
            let _ = view.evaluate_script(&format!("window.update({data})"));
        };
        match event {
            Event::WindowEvent {
                event: WindowEvent::CloseRequested,
                ..
            } => {
                if let Some(tx) = cancel.take() {
                    let _ = tx.send(());
                }
                *flow = ControlFlow::Exit;
            }
            Event::UserEvent(Message::Request(raw)) => {
                let Ok(req) = serde_json::from_str::<Value>(&raw) else {
                    return;
                };
                if req["action"] == "ready" {
                    update(json!(["done", ""]));
                    if smoke {
                        let _ = view.evaluate_script(
                            r#"
                            if (!document.getElementById('go').disabled &&
                                document.getElementById('go').textContent === 'Start session') {
                                window.ipc.postMessage('{"action":"rendered"}');
                            }"#,
                        );
                    }
                } else if smoke && req["action"] == "rendered" {
                    println!("Desktop UI handshake OK");
                    *flow = ControlFlow::Exit;
                } else if req["action"] == "stop" {
                    if let Some(tx) = cancel.take() {
                        let _ = tx.send(());
                    }
                } else if !busy && req["action"] == "start" {
                    let hosting = req["host"] == true;
                    let addr = req["address"].as_str().unwrap_or("").trim();
                    let addr = if req["rtc"] == true {
                        if !addr.starts_with("wss://") && !addr.starts_with("ws://127.0.0.1:") {
                            update(json!(["done", "Use a secure wss:// signaling URL."]));
                            return;
                        }
                        if hosting {
                            format!("{}#{}", addr, req["token"].as_str().unwrap_or_default())
                        } else {
                            addr.to_owned()
                        }
                    } else if hosting {
                        "0.0.0.0:53550".into()
                    } else if addr.contains(':') {
                        addr.to_owned()
                    } else {
                        format!("{addr}:53550")
                    };
                    let key = req["key"].as_str().unwrap_or("").to_owned();
                    let (tx, rx) = oneshot::channel();
                    cancel = Some(tx);
                    busy = true;
                    let sender = proxy.clone();
                    std::thread::spawn(move || {
                        let emit = sender.clone();
                        let report = Arc::new(move |status| {
                            let _ = emit.send_event(Message::Status(status));
                        });
                        // Drop the per-session runtime and all forwarded sockets before enabling Start.
                        let result = tokio::runtime::Builder::new_current_thread()
                            .enable_all()
                            .build()
                            .and_then(|rt| {
                                rt.block_on(async {
                                    tokio::select! {
                                        _=rx=>Ok(()),
                                        res=sc_link::session(hosting,addr,key,report)=>res,
                                    }
                                })
                            });
                        let error = result.err().map(|e| e.to_string()).unwrap_or_default();
                        let _ = sender.send_event(Message::Done(error));
                    });
                }
            }
            Event::UserEvent(Message::Status(status)) => update(match status {
                Status::Finding => json!(["finding"]),
                Status::Listening => json!(["hosting"]),
                Status::Dialing => json!(["joining"]),
                Status::WebRtcError(reason) => json!(["warning", reason]),
                Status::Retry => json!(["retry"]),
                Status::Stream(rx, on) => json!(["stream", rx, on]),
            }),
            Event::UserEvent(Message::Done(error)) => {
                cancel = None;
                busy = false;
                update(json!(["done", error]));
            }
            _ => {}
        }
    })
}
