use sc_link::signaling::{Config, serve_with_access};
use std::{
    env,
    io::{self, Error},
};
#[tokio::main(flavor = "current_thread")]
async fn main() -> io::Result<()> {
    let file = env::var_os("SC_HOST_KEYS").map(std::path::PathBuf::from);
    let host_token = match (file.is_some(), env::var("SC_HOST_TOKEN")) {
        (true, Err(env::VarError::NotPresent)) => String::new(),
        (false, Ok(token)) => token,
        _ => {
            return Err(Error::other(
                "Configure exactly one host authentication source",
            ));
        }
    };
    let proxy = env::var("SC_LOOPBACK_PROXY").as_deref() == Ok("1");
    let turn = match (env::var("SC_TURN_ADDR"), env::var("SC_TURN_SECRET")) {
        (Ok(addr), Ok(secret)) if !addr.is_empty() && secret.len() >= 32 => Some((addr, secret)),
        (Err(_), Err(_)) => None,
        _ => {
            return Err(Error::other(
                "Configure SC_TURN_ADDR and SC_TURN_SECRET together",
            ));
        }
    };
    #[cfg(feature = "cloudflare")]
    let cloudflare = match (env::var("TURN_KEY_ID"), env::var("TURN_KEY_API_TOKEN")) {
        (Ok(id), Ok(token))
            if !id.is_empty()
                && id.chars().all(|c| c.is_ascii_alphanumeric() || c == '-')
                && !token.is_empty()
                && turn.is_none() =>
        {
            Some((id, token))
        }
        (Err(_), Err(_)) => None,
        _ => {
            return Err(Error::other(
                "Configure one TURN provider and both of its secrets",
            ));
        }
    };
    let stun = env::var("SC_STUN_ADDR").ok();
    let bind = if let Ok(port) = env::var("PORT") {
        format!("0.0.0.0:{}", port.parse::<u16>().map_err(Error::other)?)
    } else {
        "127.0.0.1:8787".into()
    };
    let listener = tokio::net::TcpListener::bind(bind).await?;
    eprintln!("Signaling listener {}", listener.local_addr()?);
    serve_with_access(
        listener,
        Config {
            host_token,
            turn,
            stun,
            #[cfg(feature = "cloudflare")]
            cloudflare,
        },
        file,
        proxy,
    )
    .await
}
