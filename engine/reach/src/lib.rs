//! Reaches the always-on device from another network. Each connection to a port of this
//! computer goes as a stream to the other one, and there to the port of its server.
//! What goes inside has its own encryption and credential, so nobody is asked for any here.

use std::{
    ffi::{CStr, CString, c_char, c_int},
    future::Future,
    net::{IpAddr, Ipv4Addr, Ipv6Addr},
    pin::Pin,
    ptr,
    sync::{Arc, OnceLock},
    time::Duration,
};

use iroh::{
    dns::{BoxIter, DnsError, DnsResolver, Resolver, TxtRecordData},
    Endpoint, EndpointAddr, EndpointId, RelayConfig, RelayMap, RelayMode, RelayUrl, SecretKey, TransportAddr, Watcher,
    endpoint::{Connection, QuicTransportConfig, RecvStream, SendStream, presets},
};
use n0_error::e;
use tokio::{
    net::{TcpListener, TcpStream},
    runtime::Runtime,
    sync::{Mutex, Semaphore},
    task::JoinHandle,
    time::timeout,
};

type Any = Box<dyn std::error::Error + Send + Sync>;

const PROTOCOL: &[u8] = b"mandua/1";
/// Through a slow relay, all the steps take a few seconds.
const CONNECTING: Duration = Duration::from_secs(20);
/// Strangers who know its key can connect to the always-on device, as in its own network.
const MOST_DEVICES: usize = 64;
const MOST_STREAMS: u32 = 32;

/// A way to or from another device.
pub struct Reach {
    endpoint: Endpoint,
    /// The one to the always-on device, on the others.
    link: Arc<Mutex<Option<Connection>>>,
    tasks: Vec<JoinHandle<()>>,
}

fn runtime() -> Result<&'static Runtime, Any> {
    static RUNTIME: OnceLock<Option<Runtime>> = OnceLock::new();
    RUNTIME
        .get_or_init(|| {
            tokio::runtime::Builder::new_multi_thread()
                .worker_threads(2)
                .thread_name("mandua-reach")
                .enable_all()
                .build()
                .ok()
        })
        .as_ref()
        .ok_or_else(|| "no threads".into())
}

/// The relays, one in each line. They go over HTTPS, save for one of this computer. One that is
/// only for some has its password at the end, as in `https://relay.example.org/?token=secret`.
pub fn read_relays(text: &str) -> Result<Vec<RelayConfig>, Any> {
    let mut relays = Vec::new();
    for line in text.lines().map(str::trim).filter(|line| !line.is_empty()) {
        let (address, token) = match line.split_once("?token=") {
            Some((address, token)) => (address, Some(token)),
            None => (line, None),
        };
        let url: RelayUrl = address.parse()?;
        let here = matches!(url.host_str(), Some("127.0.0.1" | "[::1]" | "localhost"));
        if url.scheme() != "https" && !(url.scheme() == "http" && here) {
            return Err("a relay needs an address with https".into());
        }
        let relay = RelayConfig::from(url);
        relays.push(match token {
            Some("") => return Err("the token of the relay is missing".into()),
            Some(token) => relay.with_auth_token(token),
            None => relay,
        });
    }
    if relays.is_empty() {
        return Err("no relay".into());
    }
    Ok(relays)
}

/// Asks the system for the addresses of a name. Without this, iroh would ask the name servers
/// of the network by itself or, where it cannot learn them as on a phone, those of others.
#[derive(Debug)]
struct System;

type Answer<T> = Pin<Box<dyn Future<Output = Result<BoxIter<T>, DnsError>> + Send>>;

fn ask<T: Send + 'static>(host: String, pick: fn(IpAddr) -> Option<T>) -> Answer<T> {
    Box::pin(async move {
        let found = tokio::net::lookup_host((host, 0)).await.map_err(|_| e!(DnsError::NoResponse))?;
        let found: Vec<T> = found.filter_map(|address| pick(address.ip())).collect();
        if found.is_empty() {
            return Err(e!(DnsError::NoResponse));
        }
        Ok(Box::new(found.into_iter()) as BoxIter<T>)
    })
}

impl Resolver for System {
    fn lookup_ipv4(&self, host: String) -> Answer<Ipv4Addr> {
        ask(host, |address| match address {
            IpAddr::V4(address) => Some(address),
            IpAddr::V6(_) => None,
        })
    }

    fn lookup_ipv6(&self, host: String) -> Answer<Ipv6Addr> {
        ask(host, |address| match address {
            IpAddr::V4(_) => None,
            IpAddr::V6(address) => Some(address),
        })
    }

    /// Only the lookup service asks for these, and it is off.
    fn lookup_txt(&self, _host: String) -> Answer<TxtRecordData> {
        Box::pin(async { Err(e!(DnsError::NoResponse)) })
    }

    fn clear_cache(&self) {}

    fn reset(&self) -> Box<dyn Resolver> {
        Box::new(System)
    }
}

/// Uses only these relays, and tells no lookup service where the device is.
async fn bind(secret: SecretKey, relays: &[RelayConfig]) -> Result<Endpoint, Any> {
    let transport = QuicTransportConfig::builder()
        .max_concurrent_bidi_streams(MOST_STREAMS.into())
        .max_concurrent_uni_streams(0u32.into())
        .build();
    Ok(Endpoint::builder(presets::Minimal)
        .secret_key(secret)
        .alpns(vec![PROTOCOL.to_vec()])
        .relay_mode(RelayMode::Custom(relays.iter().cloned().collect::<RelayMap>()))
        .transport_config(transport)
        .dns_resolver(DnsResolver::custom(System))
        .bind()
        .await?)
}

/// Passes what comes from each side to the other, until both have ended.
async fn join(mut socket: TcpStream, mut send: SendStream, mut receive: RecvStream) {
    let _ = socket.set_nodelay(true);
    let (mut from, mut to) = socket.split();
    let out = async {
        tokio::io::copy(&mut from, &mut send).await?;
        send.finish()?;
        Ok::<_, Any>(())
    };
    let back = async {
        tokio::io::copy(&mut receive, &mut to).await?;
        tokio::io::AsyncWriteExt::shutdown(&mut to).await?;
        Ok::<_, Any>(())
    };
    // If one side breaks, the other is not left waiting.
    let _ = tokio::try_join!(out, back);
}

async fn answer(endpoint: Endpoint, address: Arc<str>) {
    let room = Arc::new(Semaphore::new(MOST_DEVICES));
    while let Some(incoming) = endpoint.accept().await {
        let Ok(place) = room.clone().try_acquire_owned() else {
            incoming.refuse();
            continue;
        };
        let address = address.clone();
        tokio::spawn(async move {
            let _place = place;
            let Ok(Ok(link)) = timeout(CONNECTING, async { incoming.await }).await else {
                return;
            };
            while let Ok((send, receive)) = link.accept_bi().await {
                let address = address.clone();
                tokio::spawn(async move {
                    if let Ok(socket) = TcpStream::connect(&*address).await {
                        join(socket, send, receive).await;
                    }
                });
            }
        });
    }
}

/// A stream to the other device, over the connection that there is or a new one.
async fn stream(
    endpoint: &Endpoint,
    to: &EndpointAddr,
    link: &Mutex<Option<Connection>>,
) -> Result<(SendStream, RecvStream), Any> {
    let mut link = link.lock().await;
    if let Some(known) = link.as_ref().filter(|known| known.close_reason().is_none()) {
        if let Ok(Ok(both)) = timeout(CONNECTING, known.open_bi()).await {
            return Ok(both);
        }
    }
    *link = None;
    let made = timeout(CONNECTING, endpoint.connect(to.clone(), PROTOCOL)).await??;
    let both = timeout(CONNECTING, made.open_bi()).await??;
    *link = Some(made);
    Ok(both)
}

/// Lets others reach a host and port of this computer.
pub async fn serve(secret: [u8; 32], relays: &str, address: &str) -> Result<Reach, Any> {
    let endpoint = bind(SecretKey::from_bytes(&secret), &read_relays(relays)?).await?;
    let tasks = vec![tokio::spawn(answer(endpoint.clone(), address.into()))];
    Ok(Reach { endpoint, link: Arc::default(), tasks })
}

/// Opens a port of this computer that leads to the device `id`.
pub async fn open(id: &str, relays: &str) -> Result<(Reach, u16), Any> {
    let relays = read_relays(relays)?;
    let id: EndpointId = id.parse()?;
    let to = relays.iter().fold(EndpointAddr::new(id), |to, relay| to.with_relay_url(relay.url.clone()));
    let listener = TcpListener::bind((Ipv4Addr::LOCALHOST, 0)).await?;
    let port = listener.local_addr()?.port();
    // Nobody has to know it again, so it has a new key each time.
    let endpoint = bind(SecretKey::generate(), &relays).await?;
    let link = Arc::new(Mutex::new(None));
    let accepting = {
        let (endpoint, link) = (endpoint.clone(), link.clone());
        async move {
            loop {
                let Ok((socket, _)) = listener.accept().await else {
                    tokio::time::sleep(Duration::from_millis(100)).await;
                    continue;
                };
                let (endpoint, link, to) = (endpoint.clone(), link.clone(), to.clone());
                tokio::spawn(async move {
                    if let Ok((send, receive)) = stream(&endpoint, &to, &link).await {
                        join(socket, send, receive).await;
                    }
                });
            }
        }
    };
    let tasks = vec![tokio::spawn(accepting)];
    Ok((Reach { endpoint, link, tasks }, port))
}

impl Reach {
    /// 0 not connected, 1 to a relay or through it, 2 directly to the other.
    pub fn state(&self) -> i32 {
        // While it connects, it is not connected.
        let link = self.link.try_lock().ok().and_then(|link| link.clone());
        if let Some(link) = link.filter(|link| link.close_reason().is_none()) {
            let paths = link.paths();
            let direct = paths
                .iter()
                .any(|path| path.is_selected() && matches!(path.remote_addr(), TransportAddr::Ip(_)));
            return if direct { 2 } else { 1 };
        }
        i32::from(self.endpoint.home_relay_status().get().iter().any(|relay| relay.is_connected()))
    }

    /// Also takes back what it asked the router to open.
    pub async fn close(self) {
        for task in &self.tasks {
            task.abort();
        }
        let _ = timeout(Duration::from_secs(1), self.endpoint.close()).await;
    }
}

/// Runs what may fail, and gives the reason as text.
fn run<T>(
    what: impl Future<Output = Result<T, Any>>,
    error: *mut c_char,
    size: usize,
) -> Option<T> {
    let result = runtime().and_then(|runtime| runtime.block_on(what));
    match result {
        Ok(made) => Some(made),
        Err(reason) => {
            if !error.is_null() && size > 0 {
                let text = CString::new(reason.to_string()).unwrap_or_default();
                let bytes = text.as_bytes();
                let mut count = bytes.len().min(size - 1);
                while !String::from_utf8_lossy(&bytes[..count]).chars().all(|c| c != '\u{fffd}') {
                    count -= 1;
                }
                // SAFETY: the caller gives `size` bytes.
                unsafe {
                    ptr::copy_nonoverlapping(bytes.as_ptr().cast(), error, count);
                    *error.add(count) = 0;
                }
            }
            None
        }
    }
}

/// # Safety
/// `text` ends in zero.
unsafe fn read<'a>(text: *const c_char) -> &'a str {
    unsafe { CStr::from_ptr(text) }.to_str().unwrap_or_default()
}

/// # Safety
/// As the header says.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_reach_id(secret: *const u8, id: *mut c_char) {
    let secret = unsafe { secret.cast::<[u8; 32]>().read() };
    let text = SecretKey::from_bytes(&secret).public().to_string();
    debug_assert_eq!(text.len(), 64);
    unsafe {
        ptr::copy_nonoverlapping(text.as_ptr().cast(), id, 64);
        *id.add(64) = 0;
    }
}

/// # Safety
/// As the header says.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_reach_serve(
    secret: *const u8,
    relays: *const c_char,
    address: *const c_char,
    error: *mut c_char,
    size: usize,
) -> *mut Reach {
    let secret = unsafe { secret.cast::<[u8; 32]>().read() };
    let (relays, address) = unsafe { (read(relays), read(address)) };
    run(serve(secret, relays, address), error, size)
        .map_or(ptr::null_mut(), |reach| Box::into_raw(Box::new(reach)))
}

/// # Safety
/// As the header says.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_reach_open(
    id: *const c_char,
    relays: *const c_char,
    port: *mut u16,
    error: *mut c_char,
    size: usize,
) -> *mut Reach {
    let (id, relays) = unsafe { (read(id), read(relays)) };
    run(open(id, relays), error, size).map_or(ptr::null_mut(), |(reach, opened)| {
        unsafe { *port = opened };
        Box::into_raw(Box::new(reach))
    })
}

/// # Safety
/// As the header says.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_reach_state(reach: *const Reach) -> c_int {
    unsafe { reach.as_ref() }.map_or(0, Reach::state)
}

/// # Safety
/// As the header says.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_reach_close(reach: *mut Reach) {
    if reach.is_null() {
        return;
    }
    let reach = unsafe { Box::from_raw(reach) };
    if let Ok(runtime) = runtime() {
        runtime.block_on(reach.close());
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[tokio::test]
    async fn names_are_asked_to_the_system() {
        let found: Vec<_> = System.lookup_ipv4("localhost".into()).await.unwrap().collect();
        assert_eq!(found, [Ipv4Addr::LOCALHOST]);
        assert!(System.lookup_ipv4("nobody.invalid".into()).await.is_err());
        assert!(System.lookup_txt("localhost".into()).await.is_err());
    }
}
