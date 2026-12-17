//! Zignal's engine: Flare's service layer (flare-backend, on presage and
//! Signal's libsignal) behind a small C interface for the Qt app.
//!
//! The app talks to it in JSON lines. It sends commands with
//! `zg_engine_command`; the engine answers and reports what happens through
//! one callback, on the engine's own thread. Everything Signal runs on a
//! single-threaded tokio runtime with a `LocalSet`, which is what
//! flare-manager expects.

use std::cell::RefCell;
use std::collections::HashMap;
use std::ffi::{CStr, CString, c_char, c_void};
use std::path::PathBuf;
use std::rc::Rc;
use std::sync::Arc;
use std::time::Duration;

use chrono::{TimeZone, Utc};
use fmanager::{LinkSetup, Manager, ManagerHandle, RegisterSetup, SetupDecision, SignalClient};
use fstore::DirectPresageWrapperStore;
use ftypes::{
    AccountId, AmendmentMessageContent, Attachment, AttachmentOrPointer, AttachmentProperties,
    EditMessage, GroupId, MainMessageContent, MessageId, MessageSubId,
    MetaMessageContent, Quote, QuoteKind, ReceiptKind, ReceiptMessage, ReceivedMessage,
    ReceivedMessageContent, RichMessage, SignalServers, Store, TextMessage, Thread, ThreadId,
    Timer, TypingAction, TypingMessage,
};
use futures::StreamExt;
use serde_json::{Value, json};
use tokio::sync::{mpsc, oneshot};
use url::Url;

type S = DirectPresageWrapperStore;

/// Called with one JSON object per event. `ctx` is what the app passed in.
pub type EventCallback = extern "C" fn(ctx: *mut c_void, json: *const c_char);

struct Events {
    cb: EventCallback,
    ctx: usize,
}

impl Events {
    fn emit(&self, v: Value) {
        if let Ok(s) = CString::new(v.to_string()) {
            (self.cb)(self.ctx as *mut c_void, s.as_ptr());
        }
    }
}

pub struct Engine {
    commands: mpsc::UnboundedSender<Value>,
    thread: Option<std::thread::JoinHandle<()>>,
}

/// What the person decided on the first screens, handed to flare-manager
/// when it asks.
#[derive(Default)]
struct Pending {
    setup: Option<oneshot::Sender<SetupDecision>>,
    code: Option<oneshot::Sender<String>>,
}

struct Shared {
    events: Arc<Events>,
    servers: SignalServers,
    data_dir: PathBuf,
    pending: RefCell<Pending>,
    handle: RefCell<Option<ManagerHandle<S>>>,
    // When the person first saw each incoming message in a thread with
    // disappearing messages; its timer starts then, as in Signal's apps.
    seen: RefCell<HashMap<String, i64>>,
}

impl Shared {
    fn emit(&self, v: Value) {
        self.events.emit(v);
    }

    fn seen_path(&self) -> PathBuf {
        self.data_dir.join("seen.json")
    }

    fn load_seen(&self) {
        if let Ok(text) = std::fs::read_to_string(self.seen_path())
            && let Ok(map) = serde_json::from_str::<HashMap<String, i64>>(&text)
        {
            *self.seen.borrow_mut() = map;
        }
    }

    fn save_seen(&self) {
        let text = serde_json::to_string(&*self.seen.borrow()).unwrap_or_default();
        let tmp = self.data_dir.join("seen.json.new");
        if std::fs::write(&tmp, text).is_ok() {
            let _ = std::fs::rename(tmp, self.seen_path());
        }
    }
}

#[derive(Clone)]
struct Client(Rc<Shared>);

impl SignalClient<S> for Client {
    async fn request_setup_decision(&self) -> SetupDecision {
        let (tx, rx) = oneshot::channel();
        self.0.pending.borrow_mut().setup = Some(tx);
        log::info!("setup needed");
        self.0.emit(json!({"type": "setup-needed"}));
        rx.await.unwrap_or_else(|_| {
            SetupDecision::Link(LinkSetup { servers: self.0.servers, device_name: String::new() })
        })
    }

    async fn request_qrcode_scan(&self, url: Url) {
        self.0.emit(json!({"type": "link-url", "url": url.to_string()}));
    }

    async fn request_confirmation_code(&self) -> String {
        let (tx, rx) = oneshot::channel();
        self.0.pending.borrow_mut().code = Some(tx);
        self.0.emit(json!({"type": "code-needed"}));
        rx.await.unwrap_or_default()
    }

    async fn setup_complete(&self, handle: ManagerHandle<S>) {
        let reg = handle.own_account_id();
        self.0.emit(json!({
            "type": "ready",
            "account": reg.0.service_id_string(),
            "deviceId": u32::from(handle.own_device_id()),
            "primary": handle.is_primary_device(),
        }));
        *self.0.handle.borrow_mut() = Some(handle);
    }

    async fn queue_empty(&self) {
        self.0.emit(json!({"type": "queue-empty"}));
        expire_due(&self.0).await;
    }

    async fn error(&self, error: ftypes::Error) {
        self.0.emit(error_json(&error));
    }

    async fn on_message(&self, message: ReceivedMessage) {
        let shared = self.0.clone();
        let event = received_json(&shared, &message).await;
        if let Some(event) = event {
            shared.emit(event);
        }
    }
}

fn error_json(error: &ftypes::Error) -> Value {
    use ftypes::ErrorKind;
    use ftypes::error::ErrorActionRequired;
    json!({
        "type": "error",
        "kind": match error.kind() {
            ErrorKind::NoInternet => "no-internet",
            ErrorKind::Unlinked => "unlinked",
            ErrorKind::Database => "database",
            ErrorKind::Parse => "parse",
            ErrorKind::Protocol => "protocol",
            ErrorKind::RateLimit => "rate-limit",
            _ => "other",
        },
        "action": match error.action_required() {
            ErrorActionRequired::None => "none",
            ErrorActionRequired::Relink => "relink",
            ErrorActionRequired::FillCaptcha => "captcha",
            _ => "report",
        },
        "text": error.to_string(),
    })
}

// Identifiers as the app sees them: "c:<service id>" for a person,
// "g:<hex>" for a group; a message is its author and sent time.

fn thread_key(id: &ThreadId) -> String {
    match id {
        ThreadId::Contact(a) => format!("c:{}", a.0.service_id_string()),
        ThreadId::Group(g) => format!("g:{}", hex::encode(g.0)),
    }
}

fn parse_thread(s: &str) -> Option<ThreadId> {
    if let Some(rest) = s.strip_prefix("c:") {
        let sid = libsignal_service::protocol::ServiceId::parse_from_service_id_string(rest)?;
        Some(ThreadId::Contact(AccountId(sid)))
    } else if let Some(rest) = s.strip_prefix("g:") {
        let bytes: [u8; 32] = hex::decode(rest).ok()?.try_into().ok()?;
        Some(ThreadId::Group(GroupId(bytes)))
    } else {
        None
    }
}

fn message_key(id: &MessageId) -> Value {
    json!({
        "sender": id.sender.0.service_id_string(),
        "ts": id.timestamp.timestamp_millis(),
        "sub": match id.sub_id { MessageSubId::Primary => 0, MessageSubId::Other(n) => n.get() },
    })
}

fn seen_key(id: &MessageId) -> String {
    format!("{}/{}", id.sender.0.service_id_string(), id.timestamp.timestamp_millis())
}

fn parse_message_id(v: &Value) -> Option<MessageId> {
    let sid = libsignal_service::protocol::ServiceId::parse_from_service_id_string(v.get("sender")?.as_str()?)?;
    let ts = Utc.timestamp_millis_opt(v.get("ts")?.as_i64()?).single()?;
    Some(MessageId { sender: AccountId(sid), timestamp: ts, sub_id: MessageSubId::Primary })
}

fn timer_secs(t: Timer) -> u64 {
    match t {
        Timer::Off => 0,
        Timer::On(d) => d.num_seconds().max(0) as u64,
    }
}

fn thread_json(t: &Thread, own: Option<AccountId>) -> Value {
    let (phone, members) = match t {
        Thread::Contact(c) => (c.phone_number.as_ref().map(|p| p.to_string()), 0),
        Thread::Group(g) => (None, g.members.len()),
    };
    let is_self = matches!(t, Thread::Contact(c) if Some(c.id.account_id) == own);
    json!({
        "id": thread_key(&t.id()),
        "group": t.is_group(),
        "title": t.title().unwrap_or_default(),
        "about": t.description().unwrap_or_default(),
        "phone": phone,
        "members": members,
        "self": is_self,
        "timer": timer_secs(t.disappearing_messages_timer()),
    })
}

fn attachment_json(index: usize, a: &AttachmentOrPointer) -> Value {
    let p = a.properties();
    json!({
        "index": index,
        "contentType": p.content_type,
        "fileName": p.file_name,
        "size": p.size,
        "width": p.width,
        "height": p.height,
        "caption": p.caption,
    })
}

fn text_json(t: &TextMessage) -> Value {
    json!({
        "body": t.body,
        "attachments": t.attachments.iter().enumerate().map(|(i, a)| attachment_json(i, a)).collect::<Vec<_>>(),
        "quote": t.quote.as_ref().map(|q| json!({"id": message_key(&q.quoted_message), "body": q.body})),
        "viewOnce": t.is_view_once,
    })
}

fn rich_json(m: &RichMessage, own: Option<AccountId>) -> Value {
    let c = &m.content;
    let mut out = json!({
        "id": message_key(&m.id),
        "thread": thread_key(&m.thread),
        "outgoing": Some(m.id.sender) == own,
        "time": m.id.timestamp.timestamp_millis(),
        "reactions": c.reactions.iter().filter(|r| r.content.operation == ftypes::ReactionOperation::Add)
            .map(|r| json!({"sender": r.id.sender.0.service_id_string(), "emoji": r.content.emoji}))
            .collect::<Vec<_>>(),
        "delivered": c.receipts.iter().any(|r| r.content.kind == ReceiptKind::Delivery),
        "read": c.receipts.iter().any(|r| r.content.kind != ReceiptKind::Delivery),
        "deleted": c.deletion.is_some(),
        "edited": !c.edits.is_empty(),
    });
    let main = match &c.inner {
        MainMessageContent::Text(t) => {
            let latest = c.edits.last().map(|e| &e.content.updated).unwrap_or(t);
            let mut v = text_json(latest);
            v["kind"] = json!("text");
            v
        }
        MainMessageContent::Call(_) => json!({"kind": "call"}),
        MainMessageContent::CreatePoll(p) => json!({"kind": "poll", "body": p.question}),
        MainMessageContent::Deleted => json!({"kind": "text", "body": null}),
        _ => json!({"kind": "unsupported"}),
    };
    if let (Value::Object(o), Value::Object(extra)) = (&mut out, main) {
        o.extend(extra);
    }
    if c.deletion.is_some() || matches!(c.inner, MainMessageContent::Deleted) {
        out["deleted"] = json!(true);
        out["body"] = Value::Null;
        out["attachments"] = json!([]);
    }
    out
}

async fn received_json(shared: &Rc<Shared>, m: &ReceivedMessage) -> Option<Value> {
    let handle = shared.handle.borrow().clone();
    let own = handle.as_ref().map(|h| h.own_account_id());
    let base = json!({
        "thread": thread_key(&m.thread),
        "id": message_key(&m.id),
        "outgoing": Some(m.id.sender) == own,
        "time": m.id.timestamp.timestamp_millis(),
    });
    let mut v = match &m.content {
        ReceivedMessageContent::Main(_) => {
            let rich = m.as_rich_message()?;
            let mut v = rich_json(&rich, own);
            v["type"] = json!("message");
            v["needsReceipt"] = json!(m.metadata.needs_receipt);
            return Some(v);
        }
        ReceivedMessageContent::Amendment(a) => {
            let targets: Vec<Value> = a.amends().iter().map(message_key).collect();
            let kind = match a {
                AmendmentMessageContent::Reaction(_) => "reaction",
                AmendmentMessageContent::Receipt(_) => "receipt",
                AmendmentMessageContent::Deletion(_) => "deletion",
                AmendmentMessageContent::EditMessage(_) => "edit",
                _ => "other",
            };
            json!({"type": "amended", "kind": kind, "targets": targets})
        }
        ReceivedMessageContent::Meta(MetaMessageContent::Typing(t)) => json!({
            "type": "typing",
            "started": matches!(t.action, TypingAction::Started),
        }),
        ReceivedMessageContent::Meta(MetaMessageContent::GroupChange(_))
        | ReceivedMessageContent::Meta(MetaMessageContent::ContactChange(_)) => {
            json!({"type": "threads-changed"})
        }
        ReceivedMessageContent::Meta(_) => return None,
    };
    if let (Value::Object(o), Value::Object(b)) = (&mut v, base) {
        for (k, val) in b {
            o.entry(k).or_insert(val);
        }
    }
    Some(v)
}

/// Deletes messages whose disappearing timer has run out, and says when the
/// next one is due so the app can come back then rather than polling.
async fn expire_due(shared: &Rc<Shared>) {
    let Some(handle) = shared.handle.borrow().clone() else { return };
    let Ok(threads) = handle.threads().await else { return };
    let own = handle.own_account_id();
    let now = Utc::now().timestamp_millis();
    let mut next_due: Option<i64> = None;
    let mut removed = Vec::new();
    for t in threads {
        let secs = timer_secs(t.disappearing_messages_timer());
        if secs == 0 {
            continue;
        }
        let since = Utc::now() - chrono::Duration::days(60);
        let Ok(stream) = handle.messages(t.id(), since..).await else { continue };
        futures::pin_mut!(stream);
        while let Some(Ok(m)) = stream.next().await {
            // Outgoing messages count from sending; incoming ones from when
            // the person first saw them.
            let start = if m.id.sender == own {
                Some(m.id.timestamp.timestamp_millis())
            } else {
                shared.seen.borrow().get(&seen_key(&m.id)).copied()
            };
            let Some(start) = start else { continue };
            let due = start + (secs as i64) * 1000;
            if due <= now {
                if delete_local(&handle, &t, &m.id).await {
                    shared.seen.borrow_mut().remove(&seen_key(&m.id));
                    removed.push(json!({"thread": thread_key(&t.id()), "id": message_key(&m.id)}));
                }
            } else {
                next_due = Some(next_due.map_or(due, |n| n.min(due)));
            }
        }
    }
    if !removed.is_empty() {
        shared.save_seen();
        shared.emit(json!({"type": "expired", "messages": removed}));
    }
    shared.emit(json!({"type": "next-expiry", "at": next_due}));
}

async fn delete_local(handle: &ManagerHandle<S>, t: &Thread, id: &MessageId) -> bool {
    use presage::store::ContentsStore;
    let thread = match t {
        Thread::Contact(c) => presage::store::Thread::Contact(c.id.account_id.0),
        Thread::Group(g) => presage::store::Thread::Group(g.secrets.master_key),
    };
    let mut store = handle_presage_store(handle);
    store.delete_message(&thread, id.timestamp.timestamp_millis() as u64).await.unwrap_or(false)
}

fn handle_presage_store(_handle: &ManagerHandle<S>) -> <S as Store>::PresageStore {
    STORE.with(|s| s.borrow().as_ref().expect("store opened").presage_store())
}

thread_local! {
    static STORE: RefCell<Option<S>> = const { RefCell::new(None) };
}

/// Signal's safety number for a 1:1 conversation: 60 digits from both
/// identity keys, version 2 (ACI based), 5200 iterations, as the official
/// apps compute it.
async fn safety_number(handle: &ManagerHandle<S>, other: AccountId) -> Option<String> {
    use libsignal_service::protocol::{Fingerprint, IdentityKeyStore, ProtocolAddress};
    use presage::store::Store as _;
    let store = handle_presage_store(handle);
    let ours = store.aci_protocol_store().get_identity_key_pair().await.ok()?;
    let address = ProtocolAddress::new(other.0.service_id_string(), 1.try_into().ok()?);
    let theirs = store.aci_protocol_store().get_identity(&address).await.ok()??;
    let own = handle.own_account_id();
    let fp = Fingerprint::new(
        2,
        5200,
        &own.0.raw_uuid().as_bytes()[..],
        ours.identity_key(),
        &other.0.raw_uuid().as_bytes()[..],
        &theirs,
    )
    .ok()?;
    fp.display_string().ok()
}

fn reply(shared: &Shared, req: &Value, mut body: Value) {
    body["type"] = json!("reply");
    if let Some(r) = req.get("req") {
        body["req"] = r.clone();
    }
    shared.emit(body);
}

// flare-backend sends every attachment as a plain file; the voice note flag
// (Signal shows a player instead of a file) is not carried yet.
fn attachment_from_file(path: &str, content_type: Option<&str>, name: Option<&str>) -> Option<Attachment> {
    let content = std::fs::read(path).ok()?;
    // Files from the platform picker are /proc/self/fd/N; their name comes separately.
    let file_name = name
        .filter(|n| !n.is_empty())
        .map(str::to_owned)
        .or_else(|| std::path::Path::new(path).file_name().map(|n| n.to_string_lossy().into_owned()));
    let path = file_name.as_deref().unwrap_or(path);
    let content_type = content_type
        .filter(|c| !c.is_empty())
        .map(str::to_owned)
        .unwrap_or_else(|| guess_type(path).to_owned());
    Some(Attachment {
        properties: AttachmentProperties {
            content_type: Some(content_type),
            size: Some(content.len() as u32),
            file_name,
            width: None,
            height: None,
            caption: None,
            blur_hash: None,
            uploaded: None,
            thumbnail: None,
        },
        content,
    })
}

fn guess_type(path: &str) -> &'static str {
    let lower = path.to_ascii_lowercase();
    match lower.rsplit('.').next().unwrap_or("") {
        "jpg" | "jpeg" => "image/jpeg",
        "png" => "image/png",
        "webp" => "image/webp",
        "gif" => "image/gif",
        "mp4" => "video/mp4",
        "webm" => "video/webm",
        "m4a" | "aac" => "audio/aac",
        "ogg" | "opus" => "audio/ogg",
        "wav" => "audio/wav",
        _ => "application/octet-stream",
    }
}

async fn handle_command(shared: Rc<Shared>, cmd: Value) {
    let op = cmd.get("op").and_then(Value::as_str).unwrap_or("").to_owned();
    let s = |k: &str| cmd.get(k).and_then(Value::as_str).map(str::to_owned);

    // The first screens: these work before there is an account.
    match op.as_str() {
        "link" => {
            let name = s("deviceName").unwrap_or_else(|| "Wild OS".into());
            if let Some(tx) = shared.pending.borrow_mut().setup.take() {
                let _ = tx.send(SetupDecision::Link(LinkSetup { servers: shared.servers, device_name: name }));
            }
            return;
        }
        "register" => {
            let phone = s("phone").unwrap_or_default();
            let captcha = s("captcha").unwrap_or_default();
            let Ok(number) = phonenumber::parse(None, &phone) else {
                shared.emit(json!({"type": "error", "kind": "phone", "action": "none", "text": "not a phone number"}));
                return;
            };
            let captcha = captcha.trim().trim_start_matches("signalcaptcha://").trim_end_matches('/').to_owned();
            if let Some(tx) = shared.pending.borrow_mut().setup.take() {
                let _ = tx.send(SetupDecision::Register(RegisterSetup { servers: shared.servers, phone_number: number, captcha }));
            }
            return;
        }
        "code" => {
            if let Some(tx) = shared.pending.borrow_mut().code.take() {
                let _ = tx.send(s("code").unwrap_or_default().chars().filter(char::is_ascii_digit).collect());
            }
            return;
        }
        _ => {}
    }

    let Some(handle) = shared.handle.borrow().clone() else {
        reply(&shared, &cmd, json!({"error": "not-ready"}));
        return;
    };
    let own = Some(handle.own_account_id());
    let thread = s("thread").and_then(|t| parse_thread(&t));

    match op.as_str() {
        "threads" => {
            let threads = handle.threads().await.unwrap_or_default();
            let mut list = Vec::new();
            for t in &threads {
                let mut v = thread_json(t, own);
                // The newest message for the list's preview line.
                let since = Utc::now() - chrono::Duration::days(3650);
                if let Ok(stream) = handle.messages(t.id(), since..).await {
                    let last = stream.fold(None, |_, m| async move { m.ok() }).await;
                    if let Some(m) = last {
                        v["last"] = rich_json(&m, own);
                    }
                }
                list.push(v);
            }
            reply(&shared, &cmd, json!({"threads": list}));
        }
        "messages" => {
            let Some(t) = thread else { return };
            let since = cmd.get("since").and_then(Value::as_i64).and_then(|ms| Utc.timestamp_millis_opt(ms).single())
                .unwrap_or_else(|| Utc::now() - chrono::Duration::days(3650));
            let mut out = Vec::new();
            if let Ok(stream) = handle.messages(t, since..).await {
                futures::pin_mut!(stream);
                while let Some(m) = stream.next().await {
                    if let Ok(m) = m {
                        out.push(rich_json(&m, own));
                    }
                }
            }
            reply(&shared, &cmd, json!({"thread": thread_key(&t), "messages": out}));
        }
        "send" => {
            let Some(t) = thread else { return };
            let quote = match cmd.get("quote").and_then(parse_message_id) {
                Some(q) => Some(Quote {
                    quoted_message: q,
                    body: handle.message(q).await.ok().flatten().and_then(|m| match m.content.inner {
                        MainMessageContent::Text(t) => t.body,
                        _ => None,
                    }),
                    attachments: vec![],
                    body_ranges: vec![],
                    kind: QuoteKind::Normal,
                }),
                None => None,
            };
            let mut attachments = Vec::new();
            for a in cmd.get("attachments").and_then(Value::as_array).cloned().unwrap_or_default() {
                let path = a.get("path").and_then(Value::as_str).unwrap_or("");
                let ct = a.get("contentType").and_then(Value::as_str);
                let name = a.get("fileName").and_then(Value::as_str);
                match attachment_from_file(path, ct, name) {
                    Some(att) => attachments.push(AttachmentOrPointer::Attachment(att)),
                    None => {
                        reply(&shared, &cmd, json!({"error": "attachment-unreadable", "path": path}));
                        return;
                    }
                }
            }
            let msg = TextMessage {
                body: s("body").filter(|b| !b.is_empty()),
                attachments,
                quote,
                body_ranges: vec![],
                previews: vec![],
                contacts: vec![],
                is_view_once: false,
            };
            let sent = handle.send_text_message(t, msg).await;
            reply(&shared, &cmd, json!({"sent": message_key(&sent.id)}));
        }
        "react" | "unreact" => {
            let (Some(t), Some(target)) = (thread, cmd.get("target").and_then(parse_message_id)) else { return };
            if op == "react" {
                handle.send_reaction(t, target, s("emoji").unwrap_or_default()).await;
            } else {
                handle.send_remove_reaction(t, target).await;
            }
            reply(&shared, &cmd, json!({}));
        }
        "delete" => {
            let (Some(t), Some(target)) = (thread, cmd.get("target").and_then(parse_message_id)) else { return };
            if target.sender == handle.own_account_id() {
                handle.send_delete_for_everyone(t, target).await;
            }
            reply(&shared, &cmd, json!({}));
        }
        "edit" => {
            let (Some(t), Some(target)) = (thread, cmd.get("target").and_then(parse_message_id)) else { return };
            if target.sender != handle.own_account_id() {
                return;
            }
            let updated = TextMessage {
                body: s("body"),
                attachments: vec![],
                quote: None,
                body_ranges: vec![],
                previews: vec![],
                contacts: vec![],
                is_view_once: false,
            };
            handle
                .send_message(t, ReceivedMessageContent::Amendment(AmendmentMessageContent::EditMessage(EditMessage { edited_message: target, updated })))
                .await;
            reply(&shared, &cmd, json!({}));
        }
        "typing" => {
            let Some(t) = thread else { return };
            let started = cmd.get("started").and_then(Value::as_bool).unwrap_or(false);
            let typing = TypingMessage {
                timestamp: Utc::now(),
                action: if started { TypingAction::Started } else { TypingAction::Stopped },
            };
            handle.send_message(t, ReceivedMessageContent::Meta(MetaMessageContent::Typing(typing))).await;
        }
        "seen" => {
            // The thread is on screen: start disappearing timers, and send
            // read receipts when the person allows them.
            if thread.is_none() {
                return;
            }
            let receipts = cmd.get("receipts").and_then(Value::as_bool).unwrap_or(true);
            let ids: Vec<MessageId> = cmd.get("messages").and_then(Value::as_array).cloned().unwrap_or_default()
                .iter().filter_map(parse_message_id).filter(|id| Some(id.sender) != own).collect();
            let now = Utc::now().timestamp_millis();
            {
                let mut seen = shared.seen.borrow_mut();
                for id in &ids {
                    seen.entry(seen_key(id)).or_insert(now);
                }
            }
            shared.save_seen();
            if receipts {
                let mut by_sender: HashMap<AccountId, Vec<MessageId>> = HashMap::new();
                for id in ids {
                    by_sender.entry(id.sender).or_default().push(id);
                }
                for (sender, message_ids) in by_sender {
                    handle
                        .send_message(ThreadId::Contact(sender), ReceivedMessageContent::Amendment(AmendmentMessageContent::Receipt(ReceiptMessage { message_ids, kind: ReceiptKind::Read })))
                        .await;
                }
            }
            expire_due(&shared).await;
        }
        "expire" => expire_due(&shared).await,
        "attachment" => {
            // Decrypted attachments go to the sandbox's private /run, which
            // is memory only, never to storage.
            let (Some(id), Some(index)) = (cmd.get("message").and_then(parse_message_id), cmd.get("index").and_then(Value::as_u64)) else { return };
            let target = s("dest").unwrap_or_default();
            let found = handle.message(id).await.ok().flatten();
            let pointer = found.and_then(|m| match m.content.inner {
                MainMessageContent::Text(t) => t.attachments.into_iter().nth(index as usize),
                _ => None,
            });
            let result = match pointer {
                Some(AttachmentOrPointer::Pointer(p)) => handle.attachment(p).await.map_err(|e| e.to_string()),
                Some(AttachmentOrPointer::Attachment(a)) => Ok(a.content),
                None => Err("no such attachment".into()),
            };
            match result.and_then(|bytes| std::fs::write(&target, bytes).map_err(|e| e.to_string())) {
                Ok(()) => reply(&shared, &cmd, json!({"path": target})),
                Err(e) => reply(&shared, &cmd, json!({"error": e})),
            }
        }
        "safety-number" => {
            let Some(ThreadId::Contact(other)) = thread else { return };
            let number = safety_number(&handle, other).await;
            reply(&shared, &cmd, json!({"safetyNumber": number}));
        }
        "contacts" => {
            let contacts = handle.contacts().await.unwrap_or_default();
            let list: Vec<Value> = contacts.iter().map(|c| json!({
                "id": format!("c:{}", c.id.account_id.0.service_id_string()),
                "title": c.title().unwrap_or_default(),
                "phone": c.phone_number.as_ref().map(|p| p.to_string()),
            })).collect();
            reply(&shared, &cmd, json!({"contacts": list}));
        }
        "devices" => {
            let devices = handle.linked_devices().await.map_err(|e| e.to_string());
            match devices {
                Ok(d) => reply(&shared, &cmd, json!({"devices": d.iter().map(|d| json!({
                    "id": u32::from(d.id), "name": d.name, "lastSeen": d.last_seen.timestamp_millis(),
                })).collect::<Vec<_>>()})),
                Err(e) => reply(&shared, &cmd, json!({"error": e})),
            }
        }
        "link-device" => {
            let result = match s("url").and_then(|u| Url::parse(&u).ok()) {
                Some(u) => handle.link_secondary(u).await.map_err(|e| e.to_string()),
                None => Err("not a linking code".into()),
            };
            reply(&shared, &cmd, json!({"ok": result.is_ok(), "error": result.err()}));
        }
        "sync-contacts" => handle.request_contacts_sync().await,
        "reconnect" => handle.restart_receive().await,
        _ => reply(&shared, &cmd, json!({"error": "unknown-op"})),
    }
}

async fn run(shared: Rc<Shared>, db: String, key: String, mut commands: mpsc::UnboundedReceiver<Value>) {
    let store = match DirectPresageWrapperStore::new(&db, Some(&key)).await {
        Ok(s) => s,
        Err(e) => {
            shared.emit(error_json(&e));
            return;
        }
    };
    log::info!("store open");
    STORE.with(|s| *s.borrow_mut() = Some(store.clone()));
    shared.load_seen();

    let commands_shared = shared.clone();
    let (stop_tx, mut stop_rx) = oneshot::channel::<()>();
    tokio::task::spawn_local(async move {
        while let Some(cmd) = commands.recv().await {
            if cmd.get("op").and_then(Value::as_str) == Some("stop") {
                let _ = stop_tx.send(());
                break;
            }
            tokio::task::spawn_local(handle_command(commands_shared.clone(), cmd));
        }
    });

    // A setup that fails (a wrong code, a refused captcha) ends the manager;
    // start again so the person can retry from the first screen.
    loop {
        let manager = Manager::new(store.clone(), Client(shared.clone()));
        tokio::select! {
            r = manager.receive() => {
                if let Err(e) = r {
                    shared.emit(error_json(&e));
                }
                *shared.handle.borrow_mut() = None;
                tokio::time::sleep(Duration::from_secs(1)).await;
            }
            _ = &mut stop_rx => {
                if let Some(h) = shared.handle.borrow().clone() {
                    h.shutdown_receive().await;
                }
                break;
            }
        }
    }
}

/// Starts the engine on its own thread. `data_dir` holds the encrypted
/// database; `key` is its SQLCipher passphrase. `staging` selects Signal's
/// staging servers, for development only.
///
/// # Safety
/// `data_dir` and `key` must be valid C strings; `cb` must stay callable
/// with `ctx` until `zg_engine_stop` returns.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn zg_engine_start(
    data_dir: *const c_char,
    key: *const c_char,
    staging: bool,
    cb: EventCallback,
    ctx: *mut c_void,
) -> *mut Engine {
    // sqlx logs slow statements with their text, and the first statement is
    // SQLCipher's PRAGMA key: never let it reach the journal.
    let _ = env_logger::Builder::from_env(env_logger::Env::new().filter_or("ZIGNAL_LOG", "warn"))
        .filter_module("sqlx", log::LevelFilter::Off)
        .try_init();
    let data_dir = unsafe { CStr::from_ptr(data_dir) }.to_string_lossy().into_owned();
    let key = unsafe { CStr::from_ptr(key) }.to_string_lossy().into_owned();
    let events = Arc::new(Events { cb, ctx: ctx as usize });
    let (tx, rx) = mpsc::unbounded_channel();
    let servers = if staging { SignalServers::Staging } else { SignalServers::Production };

    let thread = std::thread::Builder::new()
        .name("zignal-engine".into())
        .spawn(move || {
            let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().expect("tokio runtime");
            let local = tokio::task::LocalSet::new();
            let dir = PathBuf::from(&data_dir);
            let _ = std::fs::create_dir_all(&dir);
            let db = dir.join("zignal.db").to_string_lossy().into_owned();
            let shared = Rc::new(Shared {
                events,
                servers,
                data_dir: dir,
                pending: RefCell::new(Pending::default()),
                handle: RefCell::new(None),
                seen: RefCell::new(HashMap::new()),
            });
            local.block_on(&rt, run(shared, db, key, rx));
        })
        .expect("engine thread");

    Box::into_raw(Box::new(Engine { commands: tx, thread: Some(thread) }))
}

/// Queues one JSON command.
///
/// # Safety
/// `engine` must come from `zg_engine_start`; `json` must be a C string.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn zg_engine_command(engine: *mut Engine, json: *const c_char) {
    let Some(engine) = (unsafe { engine.as_ref() }) else { return };
    let text = unsafe { CStr::from_ptr(json) }.to_string_lossy();
    if let Ok(v) = serde_json::from_str::<Value>(&text) {
        let _ = engine.commands.send(v);
    }
}

/// Stops receiving, closes the database and frees the engine.
///
/// # Safety
/// `engine` must come from `zg_engine_start` and not be used afterwards.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn zg_engine_stop(engine: *mut Engine) {
    if engine.is_null() {
        return;
    }
    let mut engine = unsafe { Box::from_raw(engine) };
    let _ = engine.commands.send(json!({"op": "stop"}));
    if let Some(t) = engine.thread.take() {
        let _ = t.join();
    }
}

/// Holds Signal's unauthenticated chat websocket open and does nothing else,
/// to measure what an idle connection costs. Uses the same socket and
/// keepalive registration opens; no account, no requests.
#[unsafe(no_mangle)]
pub extern "C" fn zg_keepalive_probe(staging: bool, seconds: u64) -> i32 {
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().expect("tokio runtime");
    let servers = if staging { SignalServers::Staging } else { SignalServers::Production };
    rt.block_on(async move {
        let mut push = libsignal_service::push_service::PushService::new(servers, None, "presage");
        match push.ws::<libsignal_service::websocket::Unidentified>("/v1/websocket/", "/v1/keepalive", &[], None).await {
            Ok(ws) => {
                eprintln!("zignal: probe connected, holding for {seconds} s");
                tokio::time::sleep(Duration::from_secs(seconds)).await;
                drop(ws);
                0
            }
            Err(e) => {
                eprintln!("zignal: probe failed: {e}");
                1
            }
        }
    })
}


/// Draws `text` as a QR code: writes the side length to `*size` and returns
/// one byte per module, row by row (1 dark, 0 light), or null if it does not
/// fit. Free the result with `zg_free`.
///
/// # Safety
/// `text` must be a C string and `size` a valid pointer.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn zg_qr(text: *const c_char, size: *mut u32) -> *mut u8 {
    let text = unsafe { CStr::from_ptr(text) }.to_bytes();
    let Ok(code) = qrcode::QrCode::with_error_correction_level(text, qrcode::EcLevel::M) else {
        return std::ptr::null_mut();
    };
    let width = code.width();
    let modules: Vec<u8> = code.to_colors().iter().map(|c| u8::from(*c == qrcode::Color::Dark)).collect();
    unsafe { *size = width as u32 };
    Box::into_raw(modules.into_boxed_slice()) as *mut u8
}

/// Frees what `zg_qr` returned.
///
/// # Safety
/// `ptr` and `size` must be exactly what `zg_qr` gave.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn zg_free(ptr: *mut u8, size: u32) {
    if !ptr.is_null() {
        let n = (size as usize) * (size as usize);
        drop(unsafe { Box::from_raw(std::ptr::slice_from_raw_parts_mut(ptr, n)) });
    }
}
