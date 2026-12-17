//! The engine behind Reel and Encore. RustyPipe does the talking to YouTube;
//! this file turns its models into one small, flat JSON shape that the Qt
//! side can show without knowing anything about YouTube, and exposes three
//! C functions: start, call and free.
//!
//! Every call is a JSON request ({"op": "...", ...}) and returns a JSON
//! reply ({"ok": ...} or {"error": "...", "kind": "..."}). Calls block, so
//! the Qt side makes them from worker threads.

use std::ffi::{c_char, CStr, CString};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::OnceLock;

use futures::stream::{self, StreamExt};
use rustypipe::client::{RustyPipe, RustyPipeQuery};
use rustypipe::error::Error as RpError;
use rustypipe::model::paginator::{ContinuationEndpoint, Paginator};
use rustypipe::model::richtext::ToPlaintext;
use rustypipe::model::{
    AlbumItem, ArtistId, ArtistItem, AudioCodec, AudioStream, ChannelItem, ChannelTag, MusicItem,
    MusicPlaylistItem, PlaylistItem, Thumbnail, TrackItem, UrlTarget, VideoCodec, VideoItem,
    VideoStream, YouTubeItem,
};
use serde_json::{json, Value};

struct Engine {
    rt: tokio::runtime::Runtime,
    rp: RustyPipe,
}

static ENGINE: OnceLock<Engine> = OnceLock::new();

/// Starts the engine once. `storage` is a directory for RustyPipe's cache
/// (the player's deobfuscation data and visitor id), inside the app's home.
#[no_mangle]
pub extern "C" fn yte_start(storage: *const c_char) -> bool {
    let dir = unsafe { CStr::from_ptr(storage) }.to_string_lossy().into_owned();
    catch_unwind(|| {
        if ENGINE.get().is_some() {
            return true;
        }
        let Ok(rt) = tokio::runtime::Builder::new_multi_thread()
            .worker_threads(2)
            .thread_name("ytengine")
            .enable_all()
            .build()
        else {
            return false;
        };
        // No reporter: RustyPipe would otherwise write extraction failures,
        // with the full server response, to disk. No botguard: it needs a
        // V8 runtime the phone does not have, and the iOS and TV clients
        // RustyPipe falls back to do not need its tokens.
        let Ok(rp) = RustyPipe::builder().storage_dir(dir).no_reporter().no_botguard().build() else {
            return false;
        };
        let _ = ENGINE.set(Engine { rt, rp });
        true
    })
    .unwrap_or(false)
}

#[no_mangle]
pub extern "C" fn yte_call(request: *const c_char) -> *mut c_char {
    let req = unsafe { CStr::from_ptr(request) }.to_string_lossy().into_owned();
    let reply = catch_unwind(AssertUnwindSafe(|| handle(&req))).unwrap_or_else(|_| {
        json!({"error": "The engine stopped on something it did not expect", "kind": "internal"})
    });
    CString::new(reply.to_string()).unwrap_or_default().into_raw()
}

#[no_mangle]
pub extern "C" fn yte_free(s: *mut c_char) {
    if !s.is_null() {
        drop(unsafe { CString::from_raw(s) });
    }
}

fn handle(req: &str) -> Value {
    let Some(engine) = ENGINE.get() else {
        return json!({"error": "not started", "kind": "internal"});
    };
    let req: Value = match serde_json::from_str(req) {
        Ok(v) => v,
        Err(e) => return json!({"error": e.to_string(), "kind": "internal"}),
    };
    let q = engine.rp.query();
    match engine.rt.block_on(dispatch(&q, &req)) {
        Ok(v) => json!({ "ok": v }),
        Err(e) => error_json(&e),
    }
}

fn error_json(e: &RpError) -> Value {
    use rustypipe::error::{ExtractionError, UnavailabilityReason};
    let kind = match e {
        RpError::Http(_) => "network",
        RpError::Extraction(ExtractionError::NotFound { .. }) => "notfound",
        RpError::Extraction(ExtractionError::Unavailable { reason, .. }) => match reason {
            UnavailabilityReason::AgeRestricted => "age",
            UnavailabilityReason::Geoblocked => "region",
            UnavailabilityReason::Paid | UnavailabilityReason::MembersOnly | UnavailabilityReason::Premium => "paid",
            _ => "unavailable",
        },
        RpError::Extraction(_) => "extraction",
        _ => "other",
    };
    json!({"error": e.to_string(), "kind": kind})
}

fn s<'a>(req: &'a Value, key: &str) -> &'a str {
    req.get(key).and_then(Value::as_str).unwrap_or("")
}

async fn dispatch(q: &RustyPipeQuery, req: &Value) -> Result<Value, RpError> {
    let id = s(req, "id");
    match s(req, "op") {
        "search" => {
            let r = q.search::<YouTubeItem, _>(s(req, "q")).await?;
            Ok(page(r.items.items.iter().map(yt_item).collect(), &r.items, "yt", r.corrected_query))
        }
        "suggest" => Ok(json!(q.search_suggestion(s(req, "q")).await?)),
        "more" => more(q, req).await,
        "resolve" => resolve(q, s(req, "q")).await,
        "trending" => Ok(json!({"items": q.trending().await?.iter().map(video).collect::<Vec<_>>()})),
        "channel" => {
            let c = q.channel_videos(id).await?;
            let mut v = page(c.content.items.iter().map(video).collect(), &c.content, "video", None);
            v["channel"] = json!({
                "id": c.id, "title": c.name, "handle": c.handle, "subscribers": c.subscriber_count,
                "thumb": thumb(&c.avatar, 176), "banner": thumb(&c.banner, 1280),
                "description": c.description, "verified": c.verification.verified(),
            });
            Ok(v)
        }
        "channel_playlists" => {
            let c = q.channel_playlists(id).await?;
            Ok(page(c.content.items.iter().map(playlist_item).collect(), &c.content, "playlist", None))
        }
        "feed" => Ok(feed(q, req).await),
        "playlist" => {
            let p = q.playlist(id).await?;
            let mut v = page(p.videos.items.iter().map(video).collect(), &p.videos, "video", None);
            v["playlist"] = json!({
                "id": p.id, "title": p.name, "count": p.video_count, "thumb": thumb(&p.thumbnail, 480),
                "channelId": p.channel.as_ref().map(|c| c.id.clone()),
                "channelName": p.channel.as_ref().map(|c| c.name.clone()),
                "description": p.description.map(|d| d.to_plaintext()),
            });
            Ok(v)
        }
        "video" => {
            let d = q.video_details(id).await?;
            Ok(json!({
                "id": d.id, "title": d.name, "description": d.description.to_plaintext(),
                "channel": channel_tag(&d.channel), "views": d.view_count, "likes": d.like_count,
                "published": d.publish_date.map(|t| t.unix_timestamp()), "publishedText": d.publish_date_txt,
                "live": d.is_live,
                "chapters": d.chapters.iter().map(|c| json!({"title": c.name, "at": c.position})).collect::<Vec<_>>(),
                "related": d.recommended.items.iter().map(video).collect::<Vec<_>>(),
            }))
        }
        "player" => player(q, req).await,
        "music_search" => {
            let query = s(req, "q");
            match s(req, "filter") {
                "tracks" => {
                    let r = q.music_search_tracks(query).await?;
                    Ok(page(r.items.items.iter().map(track).collect(), &r.items, "track", r.corrected_query))
                }
                "albums" => {
                    let r = q.music_search_albums(query).await?;
                    Ok(page(r.items.items.iter().map(album_item).collect(), &r.items, "album", r.corrected_query))
                }
                "artists" => {
                    let r = q.music_search_artists(query).await?;
                    Ok(page(r.items.items.iter().map(artist_item).collect(), &r.items, "artist", r.corrected_query))
                }
                "playlists" => {
                    let r = q.music_search_playlists(query, false).await?;
                    Ok(page(r.items.items.iter().map(music_playlist_item).collect(), &r.items, "mplaylist", r.corrected_query))
                }
                _ => {
                    let r = q.music_search_main(query).await?;
                    Ok(page(r.items.items.iter().filter_map(music_item).collect(), &r.items, "music", r.corrected_query))
                }
            }
        }
        "music_suggest" => Ok(json!(q.music_search_suggestion(s(req, "q")).await?.terms)),
        "music_album" => {
            let a = q.music_album(id).await?;
            let cover = thumb(&a.cover, 544);
            let items: Vec<Value> = a
                .tracks
                .iter()
                .map(|t| {
                    let mut v = track(t);
                    // Album tracks come without a cover of their own.
                    if v["thumb"].as_str().unwrap_or("").is_empty() {
                        v["thumb"] = json!(cover);
                    }
                    if v["albumId"].is_null() {
                        v["albumId"] = json!(a.id);
                        v["albumName"] = json!(a.name);
                    }
                    v
                })
                .collect();
            Ok(json!({
                "album": {
                    "id": a.id, "title": a.name, "artists": artists(&a.artists), "artistName": artist_names(&a.artists),
                    "artistId": a.artist_id, "year": a.year, "type": format!("{:?}", a.album_type), "thumb": cover,
                    "count": a.track_count, "description": a.description.map(|d| d.to_plaintext()),
                },
                "items": items,
            }))
        }
        "music_artist" => {
            let a = q.music_artist(id, false).await?;
            Ok(json!({
                "artist": {
                    "id": a.id, "title": a.name, "thumb": thumb(&a.header_image, 1080),
                    "description": a.description, "subscribers": a.subscriber_count, "radioId": a.radio_id,
                    "tracksPlaylistId": a.tracks_playlist_id,
                },
                "tracks": a.tracks.iter().map(track).collect::<Vec<_>>(),
                "albums": a.albums.iter().map(album_item).collect::<Vec<_>>(),
                "playlists": a.playlists.iter().map(music_playlist_item).collect::<Vec<_>>(),
                "similar": a.similar_artists.iter().map(artist_item).collect::<Vec<_>>(),
            }))
        }
        "music_playlist" => {
            let p = q.music_playlist(id).await?;
            let mut v = page(p.tracks.items.iter().map(track).collect(), &p.tracks, "track", None);
            v["playlist"] = json!({
                "id": p.id, "title": p.name, "thumb": thumb(&p.thumbnail, 544), "count": p.track_count,
                "channelName": p.channel.as_ref().map(|c| c.name.clone()),
                "description": p.description.map(|d| d.to_plaintext()),
            });
            Ok(v)
        }
        "music_details" => {
            let d = q.music_details(id).await?;
            Ok(json!({"track": track(&d.track), "lyricsId": d.lyrics_id}))
        }
        "music_lyrics" => {
            let l = q.music_lyrics(id).await?;
            Ok(json!({"body": l.body, "footer": l.footer}))
        }
        "music_radio" => {
            let r = q.music_radio_track(id).await?;
            Ok(page(r.items.iter().map(track).collect(), &r, "track", None))
        }
        "music_new" => Ok(json!({"items": q.music_new_albums().await?.iter().map(album_item).collect::<Vec<_>>()})),
        other => Err(RpError::Other(format!("unknown op {other}").into())),
    }
}

/// A page of items and the token for the next one, which the Qt side hands
/// back unchanged in a "more" request.
fn page<T>(items: Vec<Value>, p: &Paginator<T>, kind: &str, corrected: Option<String>) -> Value {
    let next = p.ctoken.as_ref().map(|t| {
        json!({"ctoken": t, "endpoint": p.endpoint, "visitor": p.visitor_data, "kind": kind}).to_string()
    });
    json!({"items": items, "next": next, "corrected": corrected})
}

async fn more(q: &RustyPipeQuery, req: &Value) -> Result<Value, RpError> {
    let next: Value = serde_json::from_str(s(req, "next")).unwrap_or_default();
    let ctoken = next["ctoken"].as_str().unwrap_or("");
    let endpoint: ContinuationEndpoint = serde_json::from_value(next["endpoint"].clone())
        .map_err(|e| RpError::Other(e.to_string().into()))?;
    let visitor = next["visitor"].as_str();
    macro_rules! cont {
        ($t:ty, $f:expr, $kind:expr) => {{
            let p = q.continuation::<$t, _>(ctoken, endpoint, visitor).await?;
            Ok(page(p.items.iter().filter_map($f).collect(), &p, $kind, None))
        }};
    }
    match next["kind"].as_str().unwrap_or("") {
        "yt" => cont!(YouTubeItem, |i| Some(yt_item(i)), "yt"),
        "video" => cont!(VideoItem, |i| Some(video(i)), "video"),
        "playlist" => cont!(PlaylistItem, |i| Some(playlist_item(i)), "playlist"),
        "track" => cont!(TrackItem, |i| Some(track(i)), "track"),
        "album" => cont!(AlbumItem, |i| Some(album_item(i)), "album"),
        "artist" => cont!(ArtistItem, |i| Some(artist_item(i)), "artist"),
        "mplaylist" => cont!(MusicPlaylistItem, |i| Some(music_playlist_item(i)), "mplaylist"),
        "music" => cont!(MusicItem, music_item, "music"),
        _ => Err(RpError::Other("unknown page kind".into())),
    }
}

/// Subscriptions live on the phone; the feed is each channel's public RSS
/// file (one small request per channel, as Pipeline's youtube-rss provider
/// does it), merged newest first. A channel that fails is reported by id
/// and the rest still show.
async fn feed(q: &RustyPipeQuery, req: &Value) -> Value {
    let ids: Vec<String> = req["ids"]
        .as_array()
        .map(|a| a.iter().filter_map(|v| v.as_str().map(String::from)).collect())
        .unwrap_or_default();
    let results: Vec<_> = stream::iter(ids)
        .map(|id| async move {
            let r = q.channel_rss(&id).await;
            (id, r)
        })
        .buffer_unordered(6)
        .collect()
        .await;
    let mut items = Vec::new();
    let mut failed = Vec::new();
    for (id, r) in results {
        match r {
            Ok(c) => {
                for v in c.videos {
                    items.push(json!({
                        "kind": "video", "id": v.id, "title": v.name, "thumb": v.thumbnail.url,
                        "channelId": c.id, "channelName": c.name, "published": v.publish_date.unix_timestamp(),
                        "views": v.view_count,
                    }));
                }
            }
            Err(_) => failed.push(id),
        }
    }
    items.sort_by_key(|v| std::cmp::Reverse(v["published"].as_i64().unwrap_or(0)));
    json!({"items": items, "failed": failed})
}

async fn resolve(q: &RustyPipeQuery, text: &str) -> Result<Value, RpError> {
    Ok(match q.clone().resolve_string(text, true).await? {
        UrlTarget::Video { id, start_time } => json!({"kind": "video", "id": id, "start": start_time}),
        UrlTarget::Channel { id } => json!({"kind": "channel", "id": id}),
        UrlTarget::Playlist { id } => json!({"kind": "playlist", "id": id}),
        UrlTarget::Album { id } => json!({"kind": "album", "id": id}),
    })
}

/// Picks one video and one audio stream. Video: H.264 first (every phone
/// decodes it, most in hardware), then VP9, at the tallest height not above
/// what was asked. Audio: Opus, then AAC, at the highest bitrate not above
/// what was asked, in the video's original language when it has dubs.
async fn player(q: &RustyPipeQuery, req: &Value) -> Result<Value, RpError> {
    match visionos_player(q, req).await {
        Ok(v) => return Ok(v),
        Err(e) => {
            if let Some(reason) = e.strip_prefix("unplayable: ") {
                return Err(RpError::Other(reason.to_string().into()));
            }
        }
    }
    let p = q.player(s(req, "id")).await?;
    let max_h = req["maxHeight"].as_u64().unwrap_or(720) as u32;
    let max_kbps = req["maxAudioKbps"].as_u64().unwrap_or(160) as u32;
    let audio_only = req["audioOnly"].as_bool().unwrap_or(false);

    let pick_video = |codec: VideoCodec| {
        p.video_only_streams
            .iter()
            .filter(|v| v.codec == codec && v.height <= max_h && v.drm_systems.is_empty())
            .max_by_key(|v| (v.height, v.fps, v.bitrate))
    };
    let v = if audio_only {
        None
    } else {
        pick_video(VideoCodec::Avc1).or_else(|| pick_video(VideoCodec::Vp9))
    };

    let original = |a: &&AudioStream| a.track.as_ref().map(|t| t.is_default).unwrap_or(true);
    let pick_audio = |codec: AudioCodec| {
        p.audio_streams
            .iter()
            .filter(|a| a.codec == codec && original(a) && a.drm_systems.is_empty())
            .filter(|a| a.bitrate / 1000 <= max_kbps)
            .max_by_key(|a| a.bitrate)
    };
    let a = pick_audio(AudioCodec::Opus)
        .or_else(|| pick_audio(AudioCodec::Mp4a))
        .or_else(|| p.audio_streams.iter().min_by_key(|a| a.bitrate));

    let mut heights: Vec<u32> = p
        .video_only_streams
        .iter()
        .filter(|v| matches!(v.codec, VideoCodec::Avc1 | VideoCodec::Vp9))
        .map(|v| v.height)
        .collect();
    heights.sort_unstable();
    heights.dedup();

    let d = &p.details;
    Ok(json!({
        "id": d.id, "title": d.name, "channelId": d.channel_id, "channelName": d.channel_name,
        "duration": d.duration, "thumb": thumb(&d.thumbnail, 1280), "live": d.is_live,
        "hls": p.hls_manifest_url, "validUntil": p.valid_until.unix_timestamp(),
        "video": v.map(video_stream), "audio": a.map(audio_stream), "heights": heights,
        "subtitles": p.subtitles.iter().map(|s| json!({"lang": s.lang, "name": s.lang_name, "auto": s.auto_generated, "url": s.url})).collect::<Vec<_>>(),
    }))
}

/// YouTube's player as its Apple Vision Pro app asks for it. Since 2025 the
/// streams RustyPipe 0.11 gets (iOS client without a proof-of-origin token)
/// stop after the first megabyte, and its web clients fail to deobfuscate
/// the current player. The visionOS client, with an anonymous visitor id,
/// still gets plain stream addresses that play to the end (measured
/// 2026-11-21; the same client yt-dlp 2026.10.26 uses first). When YouTube
/// closes this too, the engine falls back to RustyPipe's own clients and
/// the app says the video cannot be played.
const VOS_VERSION: &str = "1.02";
const VOS_UA: &str = "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Safari/605.1.15";

async fn visionos_player(q: &RustyPipeQuery, req: &Value) -> Result<Value, String> {
    let id = s(req, "id");
    let visitor = q.get_visitor_data(false).await.map_err(|e| e.to_string())?;
    let body = json!({
        "context": {"client": {
            "clientName": "VISIONOS", "clientVersion": VOS_VERSION, "deviceMake": "Apple",
            "deviceModel": "RealityDevice17,1", "osName": "visionOS", "osVersion": "26.5.23O471",
            "hl": "en", "visitorData": visitor,
        }},
        "videoId": id, "contentCheckOk": true, "racyCheckOk": true,
    });
    static HTTP: OnceLock<reqwest::Client> = OnceLock::new();
    let http = HTTP.get_or_init(|| {
        reqwest::Client::builder()
            .user_agent(VOS_UA)
            .timeout(std::time::Duration::from_secs(20))
            .build()
            .unwrap_or_default()
    });
    let r: Value = http
        .post("https://www.youtube.com/youtubei/v1/player?prettyPrint=false")
        .header("X-YouTube-Client-Name", "101")
        .header("X-YouTube-Client-Version", VOS_VERSION)
        .header("X-Goog-Visitor-Id", &visitor)
        .json(&body)
        .send()
        .await
        .map_err(|e| e.to_string())?
        .json()
        .await
        .map_err(|e| e.to_string())?;

    let status = r["playabilityStatus"]["status"].as_str().unwrap_or("");
    if status != "OK" {
        let reason = r["playabilityStatus"]["reason"].as_str().unwrap_or(status).to_string();
        // A refusal about the video itself is final; one about this client
        // (LOGIN_REQUIRED for a bot check) lets RustyPipe's clients try.
        return Err(if status == "UNPLAYABLE" || status == "ERROR" { format!("unplayable: {reason}") } else { reason });
    }
    let formats = r["streamingData"]["adaptiveFormats"].as_array().cloned().unwrap_or_default();
    let formats: Vec<&Value> = formats.iter().filter(|f| f["url"].is_string()).collect();
    if formats.is_empty() {
        return Err("no plain streams".into());
    }

    let max_h = req["maxHeight"].as_u64().unwrap_or(720);
    let max_kbps = req["maxAudioKbps"].as_u64().unwrap_or(160);
    let audio_only = req["audioOnly"].as_bool().unwrap_or(false);
    let mime = |f: &Value| f["mimeType"].as_str().unwrap_or("").to_string();
    let num = |v: &Value| v.as_u64().or_else(|| v.as_str().and_then(|s| s.parse().ok())).unwrap_or(0);

    let pick_video = |codec: &str| {
        formats
            .iter()
            .filter(|f| mime(f).starts_with("video/") && mime(f).contains(codec) && num(&f["height"]) <= max_h)
            .max_by_key(|f| (num(&f["height"]), num(&f["fps"]), num(&f["bitrate"])))
    };
    let v = if audio_only { None } else { pick_video("avc1").or_else(|| pick_video("vp9")) };
    let original = |f: &&&Value| f["audioTrack"]["audioIsDefault"].as_bool().unwrap_or(true);
    let pick_audio = |codec: &str| {
        formats
            .iter()
            .filter(|f| mime(f).starts_with("audio/") && mime(f).contains(codec))
            .filter(original)
            .filter(|f| num(&f["bitrate"]) / 1000 <= max_kbps)
            .max_by_key(|f| num(&f["bitrate"]))
    };
    let a = pick_audio("opus").or_else(|| pick_audio("mp4a"));

    let stream = |f: &Value| {
        let m = mime(f);
        let range = |k: &str| {
            let r = &f[k];
            if r.is_null() { Value::Null } else { json!(format!("{}-{}", num(&r["start"]), num(&r["end"]))) }
        };
        json!({
            "url": f["url"], "itag": f["itag"], "mime": m.split(';').next().unwrap_or(""), "codecs": codecs(&m),
            "bitrate": num(&f["bitrate"]), "size": num(&f["contentLength"]), "width": num(&f["width"]),
            "height": num(&f["height"]), "fps": num(&f["fps"]), "init": range("initRange"), "index": range("indexRange"),
            "duration": num(&f["approxDurationMs"]), "loudness": f["loudnessDb"],
        })
    };
    let mut heights: Vec<u64> = formats
        .iter()
        .filter(|f| mime(f).starts_with("video/") && (mime(f).contains("avc1") || mime(f).contains("vp9")))
        .map(|f| num(&f["height"]))
        .collect();
    heights.sort_unstable();
    heights.dedup();

    let d = &r["videoDetails"];
    let expires = num(&r["streamingData"]["expiresInSeconds"]);
    let thumbs: Vec<Thumbnail> = d["thumbnail"]["thumbnails"]
        .as_array()
        .map(|a| {
            a.iter()
                .filter_map(|t| serde_json::from_value(t.clone()).ok())
                .collect()
        })
        .unwrap_or_default();
    Ok(json!({
        "id": id, "title": d["title"], "channelId": d["channelId"], "channelName": d["author"],
        "duration": num(&d["lengthSeconds"]), "thumb": thumb(&thumbs, 1280), "live": d["isLive"].as_bool().unwrap_or(false),
        "hls": r["streamingData"]["hlsManifestUrl"],
        "validUntil": time::OffsetDateTime::now_utc().unix_timestamp() + expires as i64,
        "video": v.map(|f| stream(f)), "audio": a.map(|f| stream(f)), "heights": heights, "subtitles": [],
        "client": "visionos",
    }))
}

fn range(r: &Option<std::ops::Range<u32>>) -> Value {
    r.as_ref().map(|r| json!(format!("{}-{}", r.start, r.end))).unwrap_or(Value::Null)
}

fn video_stream(v: &VideoStream) -> Value {
    json!({
        "url": v.url, "itag": v.itag, "mime": v.mime.split(';').next().unwrap_or(""),
        "codecs": codecs(&v.mime), "bitrate": v.bitrate, "size": v.size, "width": v.width,
        "height": v.height, "fps": v.fps, "init": range(&v.init_range), "index": range(&v.index_range),
        "duration": v.duration_ms,
    })
}

fn audio_stream(a: &AudioStream) -> Value {
    json!({
        "url": a.url, "itag": a.itag, "mime": a.mime.split(';').next().unwrap_or(""),
        "codecs": codecs(&a.mime), "bitrate": a.bitrate, "size": a.size,
        "init": range(&a.init_range), "index": range(&a.index_range), "loudness": a.loudness_db,
        "duration": a.duration_ms,
    })
}

fn codecs(mime: &str) -> String {
    mime.split("codecs=").nth(1).unwrap_or("").trim_matches(|c| c == '"' || c == ' ').to_string()
}

/// The smallest picture at least `want` pixels wide, or the largest there is.
fn thumb(list: &[Thumbnail], want: u32) -> String {
    let mut sorted: Vec<&Thumbnail> = list.iter().collect();
    sorted.sort_by_key(|t| t.width);
    sorted
        .iter()
        .find(|t| t.width >= want)
        .or(sorted.last())
        .map(|t| if t.url.starts_with("//") { format!("https:{}", t.url) } else { t.url.clone() })
        .unwrap_or_default()
}

fn artists(a: &[ArtistId]) -> Value {
    json!(a.iter().map(|x| json!({"id": x.id, "name": x.name})).collect::<Vec<_>>())
}

fn artist_names(a: &[ArtistId]) -> String {
    a.iter().map(|x| x.name.as_str()).collect::<Vec<_>>().join(", ")
}

fn channel_tag(c: &ChannelTag) -> Value {
    json!({"id": c.id, "title": c.name, "thumb": thumb(&c.avatar, 88), "subscribers": c.subscriber_count, "verified": c.verification.verified()})
}

fn yt_item(i: &YouTubeItem) -> Value {
    match i {
        YouTubeItem::Video(v) => video(v),
        YouTubeItem::Playlist(p) => playlist_item(p),
        YouTubeItem::Channel(c) => channel_item(c),
    }
}

fn video(v: &VideoItem) -> Value {
    json!({
        "kind": "video", "id": v.id, "title": v.name, "thumb": thumb(&v.thumbnail, 480), "duration": v.duration,
        "channelId": v.channel.as_ref().map(|c| c.id.clone()),
        "channelName": v.channel.as_ref().map(|c| c.name.clone()),
        "channelThumb": v.channel.as_ref().map(|c| thumb(&c.avatar, 68)),
        "published": v.publish_date.map(|t| t.unix_timestamp()), "publishedText": v.publish_date_txt,
        "views": v.view_count, "live": v.is_live, "short": v.is_short, "upcoming": v.is_upcoming,
    })
}

fn channel_item(c: &ChannelItem) -> Value {
    json!({"kind": "channel", "id": c.id, "title": c.name, "handle": c.handle, "thumb": thumb(&c.avatar, 176),
           "subscribers": c.subscriber_count, "verified": c.verification.verified(), "description": c.short_description})
}

fn playlist_item(p: &PlaylistItem) -> Value {
    json!({"kind": "playlist", "id": p.id, "title": p.name, "thumb": thumb(&p.thumbnail, 480),
           "channelName": p.channel.as_ref().map(|c| c.name.clone()), "count": p.video_count})
}

fn track(t: &TrackItem) -> Value {
    json!({"kind": "track", "id": t.id, "title": t.name, "duration": t.duration, "thumb": thumb(&t.cover, 226),
           "artists": artists(&t.artists), "artistName": artist_names(&t.artists), "artistId": t.artist_id,
           "albumId": t.album.as_ref().map(|a| a.id.clone()), "albumName": t.album.as_ref().map(|a| a.name.clone()),
           "video": t.track_type.is_video(), "number": t.track_nr})
}

fn album_item(a: &AlbumItem) -> Value {
    json!({"kind": "album", "id": a.id, "title": a.name, "thumb": thumb(&a.cover, 226), "artists": artists(&a.artists),
           "artistName": artist_names(&a.artists), "artistId": a.artist_id, "year": a.year, "type": format!("{:?}", a.album_type)})
}

fn artist_item(a: &ArtistItem) -> Value {
    json!({"kind": "artist", "id": a.id, "title": a.name, "thumb": thumb(&a.avatar, 226), "subscribers": a.subscriber_count})
}

fn music_playlist_item(p: &MusicPlaylistItem) -> Value {
    json!({"kind": "mplaylist", "id": p.id, "title": p.name, "thumb": thumb(&p.thumbnail, 226),
           "channelName": p.channel.as_ref().map(|c| c.name.clone()), "count": p.track_count})
}

fn music_item(i: &MusicItem) -> Option<Value> {
    match i {
        MusicItem::Track(t) => Some(track(t)),
        MusicItem::Album(a) => Some(album_item(a)),
        MusicItem::Artist(a) => Some(artist_item(a)),
        MusicItem::Playlist(p) => Some(music_playlist_item(p)),
        MusicItem::User(_) => None,
    }
}
