mod access;
use super::*;
use access::{Gate, Keys};
use base64::{
    Engine,
    engine::general_purpose::{STANDARD, URL_SAFE_NO_PAD as B64},
};
use futures_util::{SinkExt, StreamExt};
use serde_json::{Value, json};
use std::{
    collections::HashMap,
    sync::Mutex,
    time::{SystemTime, UNIX_EPOCH},
};
use std::{net::IpAddr, path::PathBuf, time::Instant};
use tokio::{
    io::{AsyncRead, AsyncWrite},
    sync::oneshot,
};
use tokio_tungstenite::{
    WebSocketStream, accept_hdr_async_with_config,
    tungstenite::handshake::server::{Request, Response},
    tungstenite::{Message, protocol::WebSocketConfig},
};

pub(crate) fn limits() -> WebSocketConfig {
    WebSocketConfig::default()
        .max_message_size(Some(65536))
        .max_frame_size(Some(65536))
}

pub(crate) async fn send<T: AsyncRead + AsyncWrite + Unpin>(
    ws: &mut WebSocketStream<T>,
    msg: Value,
) -> io::Result<()> {
    ws.send(Message::Text(msg.to_string().into()))
        .await
        .map_err(Error::other)
}

pub(crate) async fn read<T: AsyncRead + AsyncWrite + Unpin>(
    ws: &mut WebSocketStream<T>,
) -> io::Result<Value> {
    while let Some(frame) = ws.next().await {
        match frame.map_err(Error::other)? {
            Message::Text(s) => return serde_json::from_str(&s).map_err(Error::other),
            Message::Ping(_) | Message::Pong(_) => continue,
            _ => break,
        }
    }
    Err(Error::other("Signaling disconnected"))
}

type Ws = WebSocketStream<TcpStream>;
type Rooms = Arc<Mutex<HashMap<String, oneshot::Sender<Ws>>>>;
struct Registration(Rooms, String);
impl Drop for Registration {
    fn drop(&mut self) {
        // Do not remove a replacement registration after a successful pairing.
        let mut rooms = self.0.lock().unwrap();
        if rooms.get(&self.1).is_some_and(|tx| tx.is_closed()) {
            rooms.remove(&self.1);
        }
    }
}
pub struct Config {
    pub host_token: String,
    pub turn: Option<(String, String)>,
    pub stun: Option<String>,
    #[cfg(feature = "cloudflare")]
    pub cloudflare: Option<(String, String)>,
}
impl Config {
    async fn ice(&self) -> io::Result<Value> {
        #[cfg(feature = "cloudflare")]
        if let Some((id, token)) = &self.cloudflare {
            let client = reqwest::Client::builder()
                .timeout(Duration::from_secs(8))
                .build()
                .map_err(Error::other)?;
            let url = format!(
                "https://rtc.live.cloudflare.com/v1/turn/keys/{id}/credentials/generate-ice-servers"
            );
            let reply: Value = client
                .post(url)
                .bearer_auth(token)
                .json(&json!({"ttl":7200}))
                .send()
                .await
                .and_then(|r| r.error_for_status())
                .map_err(Error::other)?
                .json()
                .await
                .map_err(Error::other)?;
            let mut servers = Vec::new();
            for entry in reply["iceServers"]
                .as_array()
                .ok_or_else(|| Error::other("Missing ICE servers"))?
            {
                let Some(urls) = entry["urls"].as_array() else {
                    continue;
                };
                for url in urls.iter().filter_map(Value::as_str) {
                    if url.starts_with("stun:")
                        || (url.starts_with("turn:") && url.ends_with("?transport=udp"))
                    {
                        servers.push(json!({"urls":[url],"username":entry["username"].as_str().unwrap_or_default(),"credential":entry["credential"].as_str().unwrap_or_default()}));
                    }
                }
            }
            if !servers.iter().any(|s| s["username"] != "") {
                return Err(Error::other("Missing TURN credentials"));
            }
            return Ok(Value::Array(servers));
        }
        let Some((addr, secret)) = &self.turn else {
            return Ok(match &self.stun {
                Some(addr) => {
                    json!([{"urls":[format!("stun:{addr}")],"username":"","credential":""}])
                }
                None => json!([]),
            });
        };
        let expires = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map_err(Error::other)?
            .as_secs()
            + 3600;
        let username = format!("{expires}:{}", B64.encode(random::<12>()?));
        // coturn TURN REST authentication, distinct from the host token and Rack key.
        let mut h = Hmac::<sha1::Sha1>::new_from_slice(secret.as_bytes()).unwrap();
        h.update(username.as_bytes());
        let credential = STANDARD.encode(h.finalize().into_bytes());
        Ok(json!([
            {"urls":[format!("stun:{addr}")],"username":"","credential":""},
            {"urls":[format!("turn:{addr}?transport=udp")],"username":username,"credential":credential}
        ]))
    }
}
struct Access {
    keys: Keys,
    proxy: bool,
    gate: Arc<Gate>,
}

async fn handle(
    socket: TcpStream,
    rooms: Rooms,
    cfg: Arc<Config>,
    policy: Arc<Access>,
) -> io::Result<()> {
    let peer = socket.peer_addr()?.ip();
    let mut lease = None;
    let check = |req: &Request, res: Response| {
        let ip = if policy.proxy {
            let mut values = req.headers().get_all("x-sc-peer").iter();
            let value = values
                .next()
                .and_then(|v| v.to_str().ok())
                .and_then(|s| s.parse::<IpAddr>().ok());
            if !peer.is_loopback() || values.next().is_some() || value.is_none() {
                return Err(tokio_tungstenite::tungstenite::http::Response::builder()
                    .status(403)
                    .body(None)
                    .unwrap());
            }
            value.unwrap()
        } else {
            peer
        };
        lease = policy.gate.admit(ip.to_canonical(), Instant::now());
        if lease.is_none() {
            eprintln!("sc_event=limited");
            return Err(tokio_tungstenite::tungstenite::http::Response::builder()
                .status(429)
                .body(None)
                .unwrap());
        }
        Ok(res)
    };
    let mut ws = timeout(
        WAIT,
        accept_hdr_async_with_config(socket, check, Some(limits())),
    )
    .await?
    .map_err(Error::other)?;
    let hello = timeout(WAIT, read(&mut ws)).await??;
    let room = hello["room"].as_str().unwrap_or_default();
    if room.len() != 43 || B64.decode(room).is_err() {
        return Err(Error::other("Invalid room"));
    }
    if hello["role"] == "join" {
        let host = rooms.lock().unwrap().remove(room);
        return match host {
            Some(tx) => tx.send(ws).map_err(|_| Error::other("Host offline")),
            None => {
                send(
                    &mut ws,
                    json!({"error":"No waiting host. Check the key or retry."}),
                )
                .await
            }
        };
    }
    let token = hello["token"].as_str().unwrap_or_default();
    if hello["role"] != "host" || !policy.keys.valid(token) {
        eprintln!("sc_event=host_denied");
        return send(&mut ws, json!({"error":"Invalid server access token"})).await;
    }
    let (tx, rx) = oneshot::channel();
    let registered = {
        let mut rooms = rooms.lock().unwrap();
        if rooms.contains_key(room) {
            false
        } else {
            rooms.insert(room.to_owned(), tx);
            true
        }
    };
    if !registered {
        return send(&mut ws, json!({"error":"A host already uses this key"})).await;
    }
    let registration = Registration(rooms, room.to_owned());
    let mut rx = rx;
    send(&mut ws, json!({"waiting":true})).await?;
    let mut refresh = tokio::time::interval(Duration::from_secs(5));
    let mut guest = loop {
        tokio::select! {
            biased;
            g=&mut rx=>break g.map_err(Error::other)?,
            _=refresh.tick()=>if !policy.keys.valid(token) {return Err(Error::other("Host revoked"));},
            frame=ws.next()=>match frame{
                Some(Ok(Message::Pong(_)))=>{},
                _=>return Ok(())
            },
            _=sleep(Duration::from_secs(20))=>{
                timeout(WAIT,ws.send(Message::Ping(Default::default()))).await?.map_err(Error::other)?;
            }
        }
    };
    // A guest consumes this registration. The host can register for the next pair.
    std::mem::drop(registration);
    timeout(Duration::from_secs(50), async {
        let (left, right) = tokio::try_join!(cfg.ice(), cfg.ice())?;
        if !policy.keys.valid(token) {
            return Err(Error::other("Host revoked"));
        }
        send(&mut ws, json!({"ice":left})).await?;
        send(&mut guest, json!({"ice":right})).await?;
        send(&mut ws, read(&mut guest).await?).await?;
        send(&mut guest, read(&mut ws).await?).await
    })
    .await?
}
pub async fn serve(listener: TcpListener, config: Config) -> io::Result<()> {
    serve_with_access(listener, config, None, false).await
}
pub async fn serve_with_access(
    listener: TcpListener,
    mut config: Config,
    file: Option<PathBuf>,
    proxy: bool,
) -> io::Result<()> {
    if proxy && !listener.local_addr()?.ip().is_loopback() {
        return Err(Error::other("Proxy mode requires a loopback listener"));
    }
    let keys = if let Some(path) = file {
        std::fs::read_to_string(&path)?;
        Keys::File(path)
    } else if !(32..=256).contains(&config.host_token.len()) {
        return Err(Error::other(
            "Use a random server token of at least 32 characters",
        ));
    } else {
        Keys::Single(std::mem::take(&mut config.host_token))
    };
    let policy = Arc::new(Access {
        keys,
        proxy,
        gate: Arc::default(),
    });
    let cfg = Arc::new(config);
    let rooms = Rooms::default();
    let slots = Arc::new(Semaphore::new(64));
    loop {
        let slot = slots.clone().acquire_owned().await.unwrap();
        let (socket, _) = listener.accept().await?;
        let (rooms, cfg, policy) = (rooms.clone(), cfg.clone(), policy.clone());
        tokio::spawn(async move {
            let _slot = slot;
            let _ = handle(socket, rooms, cfg, policy).await;
        });
    }
}
