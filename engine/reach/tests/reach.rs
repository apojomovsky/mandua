//! Two devices of this computer, introduced by a relay of its own.
use std::{net::Ipv4Addr, sync::Arc, time::Duration};

use iroh_relay::server::{Access, AccessControl, ClientRequest, RelayConfig, Server, ServerConfig};
use mandua_reach::{open, read_relays, serve};
use tokio::{
    io::{AsyncReadExt, AsyncWriteExt},
    net::{TcpListener, TcpStream},
};

const SECRET: [u8; 32] = [7; 32];

async fn relay(port: u16) -> (Server, String) {
    let mut config = ServerConfig::default();
    config.relay = Some(RelayConfig::new((Ipv4Addr::LOCALHOST, port)));
    let server = Server::spawn(config).await.unwrap();
    let url = format!("http://{}", server.http_addr().unwrap());
    (server, url)
}

fn id() -> String {
    iroh::SecretKey::from_bytes(&SECRET).public().to_string()
}

/// A server that sends back what it gets.
async fn echo() -> String {
    let listener = TcpListener::bind((Ipv4Addr::LOCALHOST, 0)).await.unwrap();
    let address = listener.local_addr().unwrap().to_string();
    tokio::spawn(async move {
        while let Ok((mut socket, _)) = listener.accept().await {
            tokio::spawn(async move {
                let (mut from, mut to) = socket.split();
                tokio::io::copy(&mut from, &mut to).await.ok();
            });
        }
    });
    address
}

async fn say(port: u16, what: &[u8]) -> Vec<u8> {
    let mut socket = TcpStream::connect((Ipv4Addr::LOCALHOST, port)).await.unwrap();
    let (mut from, mut to) = socket.split();
    let mut back = Vec::new();
    let sending = async {
        to.write_all(what).await.ok();
        to.shutdown().await.ok();
    };
    let (_, read) = tokio::join!(sending, from.read_to_end(&mut back));
    read.ok();
    back
}

#[tokio::test(flavor = "multi_thread")]
async fn what_is_sent_comes_back() {
    let (_relay, url) = relay(0).await;
    let home = serve(SECRET, &url, &echo().await).await.unwrap();
    let (away, port) = open(&id(), &url).await.unwrap();
    assert_eq!(say(port, b"hello").await, b"hello");
    assert!(away.state() > 0);
    let large: Vec<u8> = (0..3_000_000u32).map(|i| i as u8).collect();
    let (one, two) = tokio::join!(say(port, &large), say(port, b"meanwhile"));
    assert!(one == large);
    assert_eq!(two, b"meanwhile");
    away.close().await;
    home.close().await;
}

#[tokio::test(flavor = "multi_thread")]
async fn it_goes_on_if_the_home_or_a_relay_starts_again() {
    let (_relay, url) = relay(0).await;
    // The first of the list does not answer.
    let both = format!("http://127.0.0.1:1\n{url}\n");
    let server = echo().await;
    let home = serve(SECRET, &both, &server).await.unwrap();
    let (_away, port) = open(&id(), &both).await.unwrap();
    assert_eq!(say(port, b"one").await, b"one");
    home.close().await;
    let _home = serve(SECRET, &both, &server).await.unwrap();
    let mut back = Vec::new();
    for _ in 0..40 {
        back = say(port, b"two").await;
        if back == b"two" {
            break;
        }
        tokio::time::sleep(Duration::from_millis(250)).await;
    }
    assert_eq!(back, b"two");
}

#[derive(Debug)]
struct Private;

impl AccessControl for Private {
    async fn on_connect(&self, request: &ClientRequest) -> Access {
        if request.auth_token().as_deref() == Some("secret") {
            Access::Allow
        } else {
            Access::Deny { reason: None }
        }
    }
}

#[tokio::test(flavor = "multi_thread")]
async fn a_private_relay_is_used_with_its_token() {
    let mut config = ServerConfig::default();
    let mut only = RelayConfig::new((Ipv4Addr::LOCALHOST, 0));
    only.access = Arc::new(Private);
    config.relay = Some(only);
    let server = Server::spawn(config).await.unwrap();
    let url = format!("http://{}", server.http_addr().unwrap());
    let inside = format!("{url}/?token=secret");
    let home = serve(SECRET, &inside, &echo().await).await.unwrap();
    let (_away, port) = open(&id(), &inside).await.unwrap();
    assert_eq!(say(port, b"hello").await, b"hello");
    assert_eq!(home.state(), 1);
    for outside in [url.clone(), format!("{url}/?token=other")] {
        let stranger = serve([8; 32], &outside, "127.0.0.1:1").await.unwrap();
        tokio::time::sleep(Duration::from_secs(2)).await;
        assert_eq!(stranger.state(), 0);
    }
    assert!(read_relays("https://relay.example.org/?token=").is_err());
}

#[tokio::test(flavor = "multi_thread")]
async fn relays_need_https_outside_this_computer() {
    assert!(read_relays("https://relay.example.org\n\nhttps://other.example.org").unwrap().len() == 2);
    assert!(read_relays("http://relay.example.org").is_err());
    assert!(read_relays("http://127.0.0.1:80").is_ok());
    assert!(read_relays(" \n").is_err());
    assert!(open("not a key", "https://relay.example.org").await.is_err());
}
