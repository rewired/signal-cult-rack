use sha2::{Digest, Sha256};
use std::{
    collections::HashMap,
    net::IpAddr,
    path::PathBuf,
    sync::{Arc, Mutex},
    time::{Duration, Instant},
};

pub(super) enum Keys {
    Single(String),
    File(PathBuf),
}

impl Keys {
    pub fn valid(&self, token: &str) -> bool {
        if !(32..=256).contains(&token.len()) {
            return false;
        }
        match self {
            Self::Single(key) => key == token,
            Self::File(path) => {
                let digest = format!("{:x}", Sha256::digest(token.as_bytes()));
                std::fs::read_to_string(path).is_ok_and(|s| {
                    s.lines()
                        .any(|line| line.split_once(' ').is_some_and(|(_, hash)| hash == digest))
                })
            }
        }
    }
}

struct Bucket {
    credit: Duration,
    last: Instant,
    active: u8,
}

const BURST: Duration = Duration::from_secs(30);
const COST: Duration = Duration::from_secs(2);
const MAX_IPS: usize = 4096;
const MAX_ACTIVE: u8 = 8;

#[derive(Default)]
pub(super) struct Gate(Mutex<HashMap<IpAddr, Bucket>>);
pub(super) struct Lease(Arc<Gate>, IpAddr);
impl Drop for Lease {
    fn drop(&mut self) {
        if let Some(b) = self.0.0.lock().unwrap().get_mut(&self.1) {
            b.active -= 1;
        }
    }
}

impl Gate {
    pub fn admit(self: &Arc<Self>, ip: IpAddr, now: Instant) -> Option<Lease> {
        let mut map = self.0.lock().unwrap();
        if map.len() >= MAX_IPS && !map.contains_key(&ip) {
            map.retain(|_, b| b.active > 0 || now.duration_since(b.last) < BURST);
            if map.len() >= MAX_IPS {
                return None;
            }
        }
        let b = map.entry(ip).or_insert(Bucket {
            credit: BURST,
            last: now,
            active: 0,
        });
        b.credit = (b.credit + now.duration_since(b.last)).min(BURST);
        b.last = now;
        if b.active >= MAX_ACTIVE || b.credit < COST {
            return None;
        }
        b.credit -= COST;
        b.active += 1;
        Some(Lease(self.clone(), ip))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn separate_limits_refill_and_release() {
        let g = Arc::new(Gate::default());
        let addr = "192.0.2.1".parse().unwrap();
        let other = "192.0.2.2".parse().unwrap();
        let t = Instant::now();
        let held: Vec<_> = (0..8).map(|_| g.admit(addr, t).unwrap()).collect();
        assert!(g.admit(addr, t).is_none());
        assert!(g.admit(other, t).is_some());
        drop(held);
        for _ in 0..7 {
            assert!(g.admit(addr, t).is_some());
        }
        assert!(g.admit(addr, t).is_none());
        assert!(g.admit(addr, t + COST).is_some());
        assert!(g.admit(addr, t + COST).is_none());
    }
    #[test]
    fn bounded_table_expires_idle_only() {
        let g = Arc::new(Gate::default());
        let t = Instant::now();
        let ip = |i: u32| IpAddr::from(i.to_be_bytes());
        let _held = g.admit(ip(0), t).unwrap();
        for i in 1..MAX_IPS {
            assert!(g.admit(ip(i as u32), t).is_some());
        }
        assert!(g.admit(ip(5000), t).is_none());
        assert!(g.admit(ip(5000), t + BURST).is_some());
        assert_eq!(g.0.lock().unwrap().len(), 2);
    }
}
