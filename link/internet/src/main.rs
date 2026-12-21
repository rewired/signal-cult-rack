use std::{
    env,
    io::{self, IsTerminal},
};
#[tokio::main(flavor = "current_thread")]
async fn main() -> io::Result<()> {
    let mut args: Vec<_> = env::args().skip(1).collect();
    let interactive = args.is_empty() && io::stdin().is_terminal();
    if interactive {
        eprintln!(
            "Signal Cult Link  /  Internet MVP\n\n[1] Host   [2] Join\nChoose 1 or 2 and press Enter"
        );
        let mut line = String::new();
        io::stdin().read_line(&mut line)?;
        match line.trim() {
            "1" => args.push("host".into()),
            "2" => {
                eprintln!("Host address (IP or name, optional :port)");
                line.clear();
                io::stdin().read_line(&mut line)?;
                args.extend(["join".into(), line.trim().to_owned()]);
            }
            _ => return Ok(()),
        }
    }
    let result = run(args).await;
    if interactive && let Err(e) = &result {
        eprintln!("{e}\nPress Enter to close.");
        io::stdin().read_line(&mut String::new())?;
    }
    result
}

async fn run(args: Vec<String>) -> io::Result<()> {
    let (hosting, addr) = match args.as_slice() {
        #[cfg(feature = "desktop")]
        [mode, url] if mode == "rtc-host" => {
            let token =
                env::var("SC_HOST_TOKEN").map_err(|_| io::Error::other("Set SC_HOST_TOKEN"))?;
            if !url.starts_with("wss://") && !url.starts_with("ws://") {
                return Err(io::Error::other("Expected WebSocket URL"));
            }
            (true, format!("{url}#{token}"))
        }
        #[cfg(feature = "desktop")]
        [mode, url]
            if mode == "rtc-join" && (url.starts_with("wss://") || url.starts_with("ws://")) =>
        {
            (false, url.clone())
        }
        [mode] if mode == "host" => (true, "0.0.0.0:53550".to_string()),
        [mode, a] if mode == "host" => (true, a.clone()),
        [mode, a] if mode == "join" && !a.is_empty() => (
            false,
            if a.contains(':') {
                a.clone()
            } else {
                format!("{a}:53550")
            },
        ),
        _ => {
            eprintln!(
                "sc-link host [bind-address:port]\nsc-link join HOST[:port]\nsc-link rtc-host wss://SERVER\nsc-link rtc-join wss://SERVER"
            );
            return Ok(());
        }
    };
    let input = if io::stdin().is_terminal() {
        rpassword::prompt_password("Paste Rack session key: ")?
    } else {
        let mut s = String::new();
        io::stdin().read_line(&mut s)?;
        s
    };
    sc_link::session(
        hosting,
        addr,
        input,
        std::sync::Arc::new(|event| eprintln!("{event:?}")),
    )
    .await
}
