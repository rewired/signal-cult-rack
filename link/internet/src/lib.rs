#[cfg(feature = "desktop")]
mod rtc;
pub mod signaling;
use hmac::{Hmac, Mac};
use sha2::Sha256;
use socket2::{Domain, Socket, Type};
use std::{
    io::{self, Error, ErrorKind},
    net::{Ipv4Addr, SocketAddrV4},
    sync::Arc,
    time::Duration,
};
use tokio::{
    io::{AsyncReadExt, AsyncWriteExt},
    net::{TcpListener, TcpStream, UdpSocket},
    sync::Semaphore,
    time::{sleep, timeout},
};

const LOCAL: Ipv4Addr = Ipv4Addr::LOCALHOST;
const GROUP: Ipv4Addr = Ipv4Addr::new(239, 255, 77, 77);
const WAIT: Duration = Duration::from_secs(5);
type Key = [u8; 32];

fn random<const N: usize>() -> io::Result<[u8; N]> {
    let mut bytes = [0; N];
    getrandom::fill(&mut bytes).map_err(|_| Error::other("OS random source unavailable"))?;
    Ok(bytes)
}

fn mac(key: &Key, label: &[u8], data: &[u8]) -> Hmac<Sha256> {
    let mut m = Hmac::<Sha256>::new_from_slice(key).unwrap();
    m.update(label);
    m.update(data);
    m
}

fn verify(m: Hmac<Sha256>, tag: &[u8]) -> io::Result<()> {
    m.verify_slice(tag)
        .map_err(|_| Error::new(ErrorKind::PermissionDenied, "Session key rejected"))
}

#[derive(Clone, Copy)]
struct Rack {
    key: Key,
    port: u16,
    discovery: u16,
}

impl Rack {
    async fn find(key: Key, discovery: u16) -> io::Result<Self> {
        let s = Socket::new(Domain::IPV4, Type::DGRAM, None)?;
        s.set_reuse_address(true)?;
        // Match BeaconDiscovery in link/src/network.cpp on each OS.
        #[cfg(target_os = "macos")]
        let addr = {
            s.set_reuse_port(true)?;
            // SAFETY: the interface name is a static NUL-terminated string.
            let index = unsafe { libc::if_nametoindex(c"lo0".as_ptr()) };
            let index = std::num::NonZeroU32::new(index).ok_or_else(Error::last_os_error)?;
            s.bind_device_by_index_v4(Some(index))?;
            Ipv4Addr::UNSPECIFIED
        };
        #[cfg(not(target_os = "macos"))]
        let addr = if cfg!(windows) { LOCAL } else { GROUP };
        s.bind(&SocketAddrV4::new(addr, discovery).into())?;
        s.join_multicast_v4(&GROUP, &LOCAL)?;
        s.set_nonblocking(true)?;
        let udp = UdpSocket::from_std(s.into())?;
        let mut b = [0; 128];
        loop {
            let (n, from) = udp.recv_from(&mut b).await?;
            if from.ip() != LOCAL || n != 64 || &b[..6] != b"SCLD\x03\0" || &b[8..12] == b"SCBR" {
                continue;
            }
            let port = u16::from_be_bytes([b[6], b[7]]);
            if port != 0 && verify(mac(&key, b"SCL2-DISC", &b[4..32]), &b[32..64]).is_ok() {
                return Ok(Self {
                    key,
                    port,
                    discovery,
                });
            }
        }
    }

    // Rack subscribes to an advertised loopback socket. Keep a distinct ID per guest.
    async fn subscriber(self) -> io::Result<TcpStream> {
        let listener = TcpListener::bind((LOCAL, 0)).await?;
        let s = Socket::new(Domain::IPV4, Type::DGRAM, None)?;
        s.bind(&SocketAddrV4::new(LOCAL, 0).into())?;
        s.set_multicast_if_v4(&LOCAL)?;
        s.set_multicast_loop_v4(true)?;
        s.set_multicast_ttl_v4(0)?;
        s.set_nonblocking(true)?;
        let udp = UdpSocket::from_std(s.into())?;
        let mut b = [0; 64];
        b[..6].copy_from_slice(b"SCLD\x03\0");
        b[6..8].copy_from_slice(&listener.local_addr()?.port().to_be_bytes());
        b[8..12].copy_from_slice(b"SCBR");
        b[12..24].copy_from_slice(&random::<12>()?);
        loop {
            b[24..32].copy_from_slice(&random::<8>()?);
            let tag = mac(&self.key, b"SCL2-DISC", &b[4..32])
                .finalize()
                .into_bytes();
            b[32..].copy_from_slice(&tag);
            udp.send_to(&b, (GROUP, self.discovery)).await?;
            if let Ok(result) = timeout(Duration::from_millis(250), listener.accept()).await {
                let (stream, peer) = result?;
                if peer.ip() == LOCAL {
                    return Ok(stream);
                }
            }
        }
    }

    async fn forward<T: tokio::io::AsyncRead + tokio::io::AsyncWrite + Unpin>(
        self,
        remote: T,
        subscribe: bool,
        report: Report,
    ) -> io::Result<()> {
        let mut local = if subscribe {
            timeout(WAIT, self.subscriber()).await??
        } else {
            timeout(WAIT, TcpStream::connect((LOCAL, self.port))).await??
        };
        local.set_nodelay(true)?;
        report(Event::Stream(subscribe, true));
        let _active = ActiveStream(report, subscribe);
        // Close both ends on first EOF. Rack owns the complete encrypted SCL2 stream.
        let (mut lr, mut lw) = local.split();
        let (mut rr, mut rw) = tokio::io::split(remote);
        tokio::select! {
            r=tokio::io::copy(&mut lr,&mut rw)=>r?,
            r=tokio::io::copy(&mut rr,&mut lw)=>r?,
        };
        Ok(())
    }
}

// One TCP stream per subscription. Bind both fresh nonces and the direction
// to the proofs before allowing either side to contact local Rack.
async fn authenticate<T: tokio::io::AsyncRead + tokio::io::AsyncWrite + Unpin>(
    s: &mut T,
    key: &Key,
    guest: Option<u8>,
) -> io::Result<bool> {
    let mut transcript = [0; 65];
    let mut proof = [0; 32];
    if let Some(dir) = guest {
        s.read_exact(&mut transcript[..32]).await?;
        transcript[32..64].copy_from_slice(&random::<32>()?);
        transcript[64] = dir;
        s.write_all(&transcript[32..]).await?;
        s.write_all(
            &mac(key, b"SCBR1-guest", &transcript)
                .finalize()
                .into_bytes(),
        )
        .await?;
        s.read_exact(&mut proof).await?;
        verify(mac(key, b"SCBR1-host", &transcript), &proof)?;
        Ok(dir == 0)
    } else {
        transcript[..32].copy_from_slice(&random::<32>()?);
        s.write_all(&transcript[..32]).await?;
        s.read_exact(&mut transcript[32..]).await?;
        s.read_exact(&mut proof).await?;
        verify(mac(key, b"SCBR1-guest", &transcript), &proof)?;
        if transcript[64] > 1 {
            return Err(Error::other("Invalid direction"));
        }
        s.write_all(&mac(key, b"SCBR1-host", &transcript).finalize().into_bytes())
            .await?;
        Ok(transcript[64] == 1)
    }
}

async fn host(rack: Rack, listener: TcpListener, report: Report) -> io::Result<()> {
    eprintln!("Hosting on {}. Ctrl+C to stop.", listener.local_addr()?);
    report(Event::Listening);
    let slots = Arc::new(Semaphore::new(16));
    loop {
        let permit = slots.clone().acquire_owned().await.unwrap();
        let (mut stream, peer) = listener.accept().await?;
        stream.set_nodelay(true)?;
        let report = report.clone();
        tokio::spawn(async move {
            let _slot = permit;
            if let Ok(Ok(sub)) = timeout(WAIT, authenticate(&mut stream, &rack.key, None)).await {
                match rack.forward(stream, sub, report).await {
                    Ok(()) => eprintln!("{peer} disconnected"),
                    Err(e) => eprintln!("{peer}: {e}"),
                }
            }
        });
    }
}

async fn join(rack: Rack, addr: &str, dir: u8, report: Report) -> io::Result<()> {
    let mut stream = timeout(WAIT, TcpStream::connect(addr)).await??;
    stream.set_nodelay(true)?;
    let sub = timeout(WAIT, authenticate(&mut stream, &rack.key, Some(dir)))
        .await?
        .map_err(|_| {
            Error::other("Host authentication failed. Check the session key and address.")
        })?;
    rack.forward(stream, sub, report).await
}

#[derive(Debug)]
pub enum Event {
    Finding,
    Listening,
    Dialing,
    Stream(bool, bool),
    Retry,
    WebRtcError(String),
}
type Report = Arc<dyn Fn(Event) + Send + Sync>;
struct ActiveStream(Report, bool);
impl Drop for ActiveStream {
    fn drop(&mut self) {
        (self.0)(Event::Stream(self.1, false));
    }
}

pub async fn session(hosting: bool, addr: String, input: String, report: Report) -> io::Result<()> {
    report(Event::Finding);
    let pass = input.trim();
    if !(20..=128).contains(&pass.len()) {
        return Err(Error::other("Use a generated Rack session key"));
    }
    let mut key = [0; 32];
    pbkdf2::pbkdf2_hmac::<Sha256>(
        pass.as_bytes(),
        b"SignalCultLink-v2-RoomPSK-2026",
        100000,
        &mut key,
    );
    drop(input);
    eprintln!("Looking for Rack. Set SESSION to LOC ON with the same key.");
    let rack = timeout(Duration::from_secs(20), Rack::find(key, 53549))
        .await
        .map_err(|_| Error::other("No matching local SESSION. Check LOC ON and key."))??;
    #[cfg(feature = "desktop")]
    if addr.starts_with("wss://") || addr.starts_with("ws://") {
        return rtc::run(rack, hosting, addr, report).await;
    }
    if hosting {
        return host(rack, TcpListener::bind(addr).await?, report).await;
    }
    loop {
        report(Event::Dialing);
        tokio::select! {
            r=join(rack,&addr,0,report.clone())=>r?,
            r=join(rack,&addr,1,report.clone())=>r?,
        }
        eprintln!("Disconnected. Reconnecting...");
        report(Event::Retry);
        sleep(Duration::from_secs(2)).await;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[tokio::test]
    async fn authentication() {
        for dir in [0, 1] {
            for same in [true, false] {
                let l = TcpListener::bind((LOCAL, 0)).await.unwrap();
                let mut a = TcpStream::connect(l.local_addr().unwrap()).await.unwrap();
                let mut b = l.accept().await.unwrap().0;
                let server = async move { authenticate(&mut b, &[1; 32], None).await };
                let key = [if same { 1 } else { 2 }; 32];
                let (s, c) = tokio::join!(server, authenticate(&mut a, &key, Some(dir)));
                if same {
                    assert_eq!(s.unwrap(), dir == 1);
                    assert_eq!(c.unwrap(), dir == 0);
                } else {
                    assert!(s.is_err() && c.is_err())
                }
            }
        }
    }

    #[tokio::test]
    #[ignore = "requires the C++ engine probe built by check.ps1"]
    async fn rack_interop() {
        exercise(false).await;
        #[cfg(feature = "desktop")]
        exercise(true).await;
    }

    async fn exercise(webrtc: bool) {
        let mut key = [0; 32];
        pbkdf2::pbkdf2_hmac::<Sha256>(
            b"PROCESS-TEST-SHARED-KEY-2026",
            b"SignalCultLink-v2-RoomPSK-2026",
            100000,
            &mut key,
        );
        let spawn = |name: &str, port: &str| {
            std::process::Command::new(std::env::var_os("SC_TEST_PROBE").expect("Run check.ps1"))
                .arg(name)
                .env("PROBE_PORT", port)
                .spawn()
                .unwrap()
        };
        let mut a = spawn("A", "55541");
        let mut b = spawn("B", "55542");
        let test = async {
            let (left, right) =
                tokio::try_join!(Rack::find(key, 55541), Rack::find(key, 55542)).unwrap();
            let l = TcpListener::bind((LOCAL, 0)).await.unwrap();
            let addr = l.local_addr().unwrap().to_string();
            #[cfg(feature = "desktop")]
            if webrtc {
                rtc::exercise(left, right, l).await.unwrap();
                return;
            }
            eprintln!("TCP test");
            tokio::spawn(host(left, l, Arc::new(|_| {})));
            tokio::select! {
                r=join(right,&addr,0,Arc::new(|_|{}))=>eprintln!("RX {r:?}"),
                r=join(right,&addr,1,Arc::new(|_|{}))=>eprintln!("TX {r:?}"),
            }
        };
        let result = timeout(Duration::from_secs(12), test).await;
        let x = a.wait().unwrap();
        let y = b.wait().unwrap();
        assert!(
            result.is_ok() && x.success() && y.success(),
            "{result:?} {x} {y}"
        );
    }
}
