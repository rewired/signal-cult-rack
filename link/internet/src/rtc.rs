use super::*;
use crate::signaling::{limits, read, send};
use base64::{Engine, engine::general_purpose::URL_SAFE_NO_PAD as B64};
use serde_json::{Value, json};
use tokio_tungstenite::{MaybeTlsStream, WebSocketStream, connect_async_with_config};
use webrtc::{
    api::{APIBuilder, setting_engine::SettingEngine},
    data::data_channel::PollDataChannel,
    data_channel::{
        data_channel_init::RTCDataChannelInit, data_channel_state::RTCDataChannelState,
    },
    peer_connection::{
        RTCPeerConnection, configuration::RTCConfiguration,
        policy::ice_transport_policy::RTCIceTransportPolicy,
        sdp::session_description::RTCSessionDescription,
    },
};
type Ws = WebSocketStream<MaybeTlsStream<TcpStream>>;
const START: Duration = Duration::from_secs(100);
const SETUP: Duration = Duration::from_secs(45);

async fn register(addr: &str, key: &Key, host: bool) -> io::Result<Ws> {
    let (url, token) = addr.split_once('#').unwrap_or((addr, ""));
    if !(url.starts_with("wss://")
        || url
            .strip_prefix("ws://127.0.0.1:")
            .is_some_and(|port| port.parse::<u16>().is_ok()))
    {
        return Err(Error::other("Use wss:// for remote signaling"));
    }
    if host && token.len() < 32 {
        return Err(Error::other("Host needs the server token after #"));
    }
    let (mut ws, _) = connect_async_with_config(url, Some(limits()), true)
        .await
        .map_err(Error::other)?;
    let room = B64.encode(mac(key, b"SC-LINK-ROOM-v1", b"").finalize().into_bytes());
    send(
        &mut ws,
        json!({"role":if host{"host"}else{"join"},"token":if host{token}else{""},"room":room}),
    )
    .await?;
    if host {
        let reply = response(&mut ws).await?;
        if reply["waiting"] != true {
            return Err(Error::other("Expected waiting host"));
        }
    }
    Ok(ws)
}
async fn response(ws: &mut Ws) -> io::Result<Value> {
    let v = read(ws).await?;
    if let Some(reason) = v["error"].as_str() {
        return Err(Error::other(reason.to_owned()));
    }
    Ok(v)
}

// Sign the SDP (including the DTLS fingerprint) before sending it through the broker.
async fn local(pc: &RTCPeerConnection, ws: &mut Ws, key: &Key, offer: bool) -> io::Result<()> {
    let desc = if offer {
        pc.create_offer(None).await
    } else {
        pc.create_answer(None).await
    }
    .map_err(Error::other)?;
    let mut gathered = pc.gathering_complete_promise().await;
    pc.set_local_description(desc).await.map_err(Error::other)?;
    gathered.recv().await;
    let desc = pc
        .local_description()
        .await
        .ok_or_else(|| Error::other("No ICE description"))?;
    let data = serde_json::to_string(&desc)?;
    let tag = B64.encode(
        mac(key, b"SC-LINK-SDP-v1", data.as_bytes())
            .finalize()
            .into_bytes(),
    );
    send(ws, json!({"data":data,"tag":tag})).await
}
async fn remote(pc: &RTCPeerConnection, ws: &mut Ws, key: &Key) -> io::Result<()> {
    let value = response(ws).await?;
    let data = value["data"].as_str().unwrap_or_default();
    let tag = B64
        .decode(value["tag"].as_str().unwrap_or_default())
        .map_err(Error::other)?;
    verify(mac(key, b"SC-LINK-SDP-v1", data.as_bytes()), &tag)?;
    let desc: RTCSessionDescription = serde_json::from_str(data)?;
    pc.set_remote_description(desc).await.map_err(Error::other)
}

async fn connect(
    pc: &RTCPeerConnection,
    mut ws: Ws,
    key: Key,
    host: bool,
) -> io::Result<[PollDataChannel; 2]> {
    let mut channels = Vec::new();
    for id in 0..2 {
        let options = RTCDataChannelInit {
            negotiated: Some(id),
            ordered: Some(true),
            ..Default::default()
        };
        channels.push(
            pc.create_data_channel("SCL2", Some(options))
                .await
                .map_err(Error::other)?,
        );
    }
    if host {
        remote(pc, &mut ws, &key).await?;
        local(pc, &mut ws, &key, false).await?;
    } else {
        local(pc, &mut ws, &key, true).await?;
        remote(pc, &mut ws, &key).await?;
    }
    drop(ws);
    let mut streams = Vec::new();
    for (id, dc) in channels.into_iter().enumerate() {
        while dc.ready_state() != RTCDataChannelState::Open {
            sleep(Duration::from_millis(20)).await;
        }
        let mut stream = PollDataChannel::new(dc.detach().await.map_err(Error::other)?);
        let direction = authenticate(&mut stream, &key, (!host).then_some(id as u8)).await?;
        if direction != (host == (id == 1)) {
            return Err(Error::other("Unexpected channel direction"));
        }
        streams.push(stream);
    }
    streams
        .try_into()
        .map_err(|_| Error::other("Missing channel"))
}

async fn pair(
    rack: Rack,
    host: bool,
    ws: Ws,
    ice: Value,
    report: Report,
    relay: bool,
) -> io::Result<()> {
    let mut settings = SettingEngine::default();
    settings.detach_data_channels();
    settings.set_include_loopback_candidate(cfg!(test));
    settings.set_ice_timeouts(
        Some(Duration::from_secs(6)),
        Some(Duration::from_secs(12)),
        Some(Duration::from_secs(2)),
    );
    let config = RTCConfiguration {
        ice_servers: serde_json::from_value(ice)?,
        ice_transport_policy: if relay {
            RTCIceTransportPolicy::Relay
        } else {
            RTCIceTransportPolicy::All
        },
        ..Default::default()
    };
    let pc = APIBuilder::new()
        .with_setting_engine(settings)
        .build()
        .new_peer_connection(config)
        .await
        .map_err(Error::other)?;
    let result = async {
        let [a, b] = timeout(SETUP, connect(&pc, ws, rack.key, host))
            .await
            .map_err(|_| Error::other("WebRTC timeout. Check UDP and TURN."))??;
        tokio::select! {
            r=rack.forward(a,!host,report.clone())=>r,
            r=rack.forward(b,host,report.clone())=>r,
        }
    }
    .await;
    let _ = pc.close().await;
    result
}

pub(super) async fn run(rack: Rack, host: bool, addr: String, report: Report) -> io::Result<()> {
    let slots = Arc::new(Semaphore::new(8));
    let mut registered = false;
    loop {
        let slot = slots.clone().acquire_owned().await.unwrap();
        report(Event::Dialing);
        let mut ws = match timeout(START, register(&addr, &rack.key, host)).await {
            Ok(Ok(ws)) => ws,
            result => {
                let err = result
                    .unwrap_or_else(|_| Err(Error::other("Signaling timed out")))
                    .unwrap_err();
                if !registered {
                    return Err(err);
                }
                // A failed broker reconnect should not tear down established peers.
                report(Event::WebRtcError(err.to_string()));
                sleep(Duration::from_secs(5)).await;
                continue;
            }
        };
        let msg = if host {
            registered = true;
            report(Event::Listening);
            match response(&mut ws).await {
                Ok(msg) => msg,
                Err(_) => {
                    report(Event::Retry);
                    sleep(Duration::from_secs(2)).await;
                    continue;
                }
            }
        } else {
            timeout(SETUP, response(&mut ws)).await??
        };
        let ice = msg["ice"].clone();
        if !host {
            return pair(rack, false, ws, ice, report, false).await;
        }
        let report = report.clone();
        tokio::spawn(async move {
            let _slot = slot;
            if let Err(e) = pair(rack, true, ws, ice, report.clone(), false).await {
                report(Event::WebRtcError(e.to_string()));
            }
        });
    }
}

#[cfg(test)]
pub(super) async fn exercise(left: Rack, right: Rack, l: TcpListener) -> io::Result<()> {
    let token = "A".repeat(32);
    let addr = format!("ws://{}", l.local_addr()?);
    let turn = std::env::var("SC_TEST_TURN")
        .ok()
        .map(|addr| (addr, "test-only-secret-for-local-rtc-relay".into()));
    let relay = turn.is_some();
    eprintln!("WebRTC test relay={relay}");
    tokio::spawn(signaling::serve(
        l,
        signaling::Config {
            host_token: token.clone(),
            turn,
            stun: None,
            #[cfg(feature = "cloudflare")]
            cloudflare: None,
        },
    ));
    let mut h = register(&format!("{addr}#{token}"), &left.key, true).await?;
    let mut g = register(&addr, &right.key, false).await?;
    let ice1 = response(&mut h).await?;
    let ice2 = response(&mut g).await?;
    let report: Report = Arc::new(|e| eprintln!("{e:?}"));
    tokio::select! {
        result=pair(left,true,h,ice1["ice"].clone(),report.clone(),relay)=>result,
        result=pair(right,false,g,ice2["ice"].clone(),report.clone(),relay)=>result
    }
}

#[cfg(test)]
#[tokio::test]
async fn broker_admission() -> io::Result<()> {
    let l = TcpListener::bind((LOCAL, 0)).await?;
    let addr = format!("ws://{}", l.local_addr()?);
    let valid = format!("{addr}#{}", "a".repeat(32));
    tokio::spawn(signaling::serve(
        l,
        signaling::Config {
            host_token: "a".repeat(32),
            turn: None,
            stun: None,
            #[cfg(feature = "cloudflare")]
            cloudflare: None,
        },
    ));
    assert!(
        register("ws://test.invalid", &[0; 32], false)
            .await
            .is_err()
    );
    assert!(
        register(&format!("{addr}#{}", "b".repeat(32)), &[0; 32], true)
            .await
            .is_err()
    );
    let host = register(&valid, &[0; 32], true).await?;
    assert!(register(&valid, &[0; 32], true).await.is_err());
    let mut wrong = register(&addr, &[1; 32], false).await?;
    assert!(response(&mut wrong).await.is_err());
    drop(host);
    timeout(WAIT, async {
        loop {
            if register(&valid, &[0; 32], true).await.is_ok() {
                break;
            }
            sleep(Duration::from_millis(20)).await;
        }
    })
    .await?;
    Ok(())
}
