#![cfg_attr(all(target_os = "windows", not(debug_assertions)), windows_subsystem = "windows")]

use std::{
    collections::HashMap,
    fs,
    path::PathBuf,
    sync::{Mutex, OnceLock},
    time::{SystemTime, UNIX_EPOCH},
};

#[derive(Clone, Debug)]
struct Entry {
    kind: u32,
    text: String,
    title: String,
    search: String,
    normalized_title: String,
}
#[derive(Clone, Copy, Default, Debug)]
struct Usage {
    count: u32,
    last: u64,
    pinned: bool,
}
#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct Settings {
    tray: u32,
    autostart: u32,
    modifiers: u32,
    key: u32,
    paste: u32,
    quick_select: u32,
    language: u32,
}
impl Default for Settings {
    fn default() -> Self {
        Self { tray: 1, autostart: 0, modifiers: 6, key: 0x7a, paste: 1, quick_select: 0, language: 0 }
    }
}
struct State {
    entries: Vec<Entry>,
    visible: Vec<usize>,
    usage: HashMap<String, Usage>,
    settings: Settings,
    path: PathBuf,
    custom: Vec<(String, String)>,
}
static STATE: OnceLock<Mutex<State>> = OnceLock::new();

fn normalize(s: &str) -> String {
    s.to_lowercase().chars().filter_map(|c| Some(match c {
        'á' | 'à' | 'ä' | 'â' => 'a',
        'é' | 'è' | 'ë' | 'ê' => 'e',
        'í' | 'ì' | 'ï' | 'î' => 'i',
        'ó' | 'ò' | 'ö' | 'ô' => 'o',
        'ú' | 'ù' | 'ü' | 'û' => 'u',
        'ñ' => 'n',
        '\u{0300}'..='\u{036f}' => return None,
        _ => c,
    })).collect()
}
fn now() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_secs()
}
fn encode(s: &str) -> String {
    s.as_bytes().iter().map(|b| format!("{b:02x}")).collect()
}
fn decode(s: &str) -> Option<String> {
    if !s.is_ascii() || s.len() % 2 != 0 { return None; }
    let b: Option<Vec<_>> = (0..s.len()).step_by(2)
        .map(|i| u8::from_str_radix(&s[i..i+2],16).ok()).collect();
    String::from_utf8(b?).ok()
}
fn parse_catalog(source: &str) -> Vec<Entry> {
    source.lines().filter_map(|line| {
        let v: Vec<&str> = line.splitn(5, '\t').collect();
        if v.len()<4 || v[2].is_empty() { return None; }
        let kind = match v[0] { "E" => 1, "K" => 2, "S" => 3, _ => return None };
        Some(Entry { kind, text: v[2].into(), title: v[3].into(),
            normalized_title: normalize(v[3]), search: normalize(&format!("{} {} {} {}",v[1],v[2],v[3],v.get(4).copied().unwrap_or(""))) })
    }).collect()
}
impl State {
    fn new(path: PathBuf) -> Self {
        let mut entries = parse_catalog(include_str!("../data/emoji.tsv"));
        entries.extend(parse_catalog(include_str!("../data/extra.tsv")));
        let mut s = Self { entries, visible: Vec::new(), usage: HashMap::new(),
            settings: Settings::default(), path, custom: Vec::new() };
        if let Ok(data) = fs::read_to_string(&s.path) {
            for line in data.lines() {
                let p: Vec<_> = line.split('\t').collect();
                match p.as_slice() {
                    ["settings",tray,start,mods,key,paste] => {
                        if let (Ok(t),Ok(a),Ok(m),Ok(k),Ok(p)) =
                            (tray.parse::<u32>(),start.parse::<u32>(),mods.parse::<u32>(),key.parse::<u32>(),paste.parse::<u32>()) {
                            if m != 0 && m <= 15 && (1..=254).contains(&k) {
                                s.settings = Settings {tray: (t != 0) as u32, autostart:(a != 0) as u32,
                                    modifiers:m,key:k,paste:(p != 0) as u32,quick_select:s.settings.quick_select,language:s.settings.language};
                            }
                        }
                    }
                    ["quick_select", value] => {
                        if let Ok(v) = value.parse::<u32>() { s.settings.quick_select = (v != 0) as u32; }
                    }
                    ["language", value] => {
                        s.settings.language = match *value { "en" => 1, "es" => 2, _ => 0 };
                    }
                    ["usage", text, count, last, pinned] => {
                        if let (Some(t),Ok(c),Ok(l),Ok(p)) = (decode(text),count.parse(),last.parse(),pinned.parse::<u32>()) {
                            s.usage.insert(t, Usage {count:c,last:l,pinned:p!=0});
                        }
                    }
                    ["custom",text,label] if !text.is_empty() => {
                        let t = text.to_string(); let l = label.to_string();
                        s.entries.push(Entry {kind:4,text:t.clone(),title:l.clone(),normalized_title:normalize(&l),search:normalize(&format!("{t} {l}"))});
                        s.custom.push((t,l));
                    }
                    _ => {}
                }
            }
        }
        s.query(0, "");
        s
    }
    fn save(&self) -> std::io::Result<()> {
        let s = self.settings;
        let language = match s.language {1 => "en", 2 => "es", _ => "system"};
        let mut out = format!("# REmoji preferences. Edit while REmoji is closed.\nsettings\t{}\t{}\t{}\t{}\t{}\nquick_select\t{}\nlanguage\t{}\n", s.tray,s.autostart,s.modifiers,s.key,s.paste,s.quick_select,language);
        for (t,l) in &self.custom { out.push_str(&format!("custom\t{t}\t{l}\n")); }
        let mut entries: Vec<_> = self.usage.iter().collect();
        entries.sort_by(|a,b| a.0.cmp(b.0));
        for (t,u) in entries {
            out.push_str(&format!("usage\t{}\t{}\t{}\t{}\n",encode(t),u.count,u.last,u.pinned as u32));
        }
        if let Some(dir) = self.path.parent() { fs::create_dir_all(dir)?; }
        // Single persistent settings file; no separate history/log/cache.
        let temp = self.path.with_extension("tmp");
        fs::write(&temp, out)?;
        match fs::rename(&temp, &self.path) {
            Ok(()) => Ok(()),
            Err(e) => { let _ = fs::remove_file(&temp); Err(e) }
        }
    }
    fn query(&mut self, tab: u32, query: &str) {
        let q = normalize(query);
        let words: Vec<_> = q.split_whitespace().collect();
        self.visible.clear();
        if tab == 0 && words.is_empty() {
            self.visible.extend(self.entries.iter().enumerate().filter_map(|(i,e)|
                self.usage.get(&e.text).filter(|u| u.count > 0 || u.pinned).map(|_| i)));
            let time = now();
            let usage = &self.usage;
            let entries = &self.entries;
            self.visible.sort_by_key(|&i| {
                let u = usage.get(&entries[i].text).copied().unwrap_or_default();
                let age = time.saturating_sub(u.last) / 86400;
                let score = (u.count as u64).saturating_mul(16) / (1 + age.min(365));
                (std::cmp::Reverse(u.pinned),std::cmp::Reverse(score),std::cmp::Reverse(u.last),i)
            });
            // Useful mixed starter set on a fresh install.
            for sample in ["😂","😭","👌","🤣","😅","👍","❤️","💀","🤔","xD","¯\\_(ツ)_/¯","( ͡° ͜ʖ ͡°)","™","©","→","±","…"] {
                if let Some(i) = self.entries.iter().position(|e| e.text == sample) {
                    if !self.visible.contains(&i) { self.visible.push(i); }
                }
            }
            return;
        }
        self.visible.extend(self.entries.iter().enumerate().filter_map(|(i,e)| {
            if (tab == 0 || tab == e.kind) && words.iter().all(|w| e.search.contains(*w)) { Some(i) } else { None }
        }));
        if !q.is_empty() {
            let entries = &self.entries;
            self.visible.sort_by_key(|&i| {
                let e = &entries[i];
                let key = &e.normalized_title;
                (if key == &q || e.text == query {0} else if key.starts_with(q.as_str()){1}else{2},i)
            });
        }
    }
    fn item(&self,i: u32) -> Option<&Entry> {
        self.visible.get(i as usize).and_then(|&v| self.entries.get(v))
    }
}
fn state() -> &'static Mutex<State> { STATE.get_or_init(|| {
    let dir = std::env::var_os("APPDATA").map(PathBuf::from).unwrap_or_else(std::env::temp_dir);
    Mutex::new(State::new(dir.join("REmoji").join("settings.tsv")))
}) }
fn write_utf16(s: &str, out: *mut u16, cap: u32) -> u32 {
    if out.is_null() || cap == 0 { return 0; }
    let buf = unsafe { std::slice::from_raw_parts_mut(out,cap as usize) };
    let mut n = 0;
    for c in s.chars() {
        let mut tmp = [0;2];
        let units = c.encode_utf16(&mut tmp);
        if n + units.len() >= buf.len() { break; }
        buf[n..n+units.len()].copy_from_slice(units); n += units.len();
    }
    buf[n]=0;
    n as u32
}
#[no_mangle] extern "C" fn remoji_font_data(len: *mut u32) -> *const u8 {
    static FONT: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/ui.ttf"));
    if !len.is_null() { unsafe { *len = FONT.len() as u32; } }
    FONT.as_ptr()
}
static ATLAS_PAGES: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/emoji-atlas.pages"));

fn atlas_page(data: &[u8], block: u32) -> Option<&[u8]> {
    if data.get(..4)? != b"RMP1" { return None; }
    let read = |i: usize| -> Option<usize> {
        Some(u32::from_le_bytes(data.get(i..i.checked_add(4)?)?.try_into().ok()?) as usize)
    };
    let count = read(4)?;
    let index = block as usize;
    if index >= count { return None; }
    let header = count.checked_add(1)?.checked_mul(4)?.checked_add(8)?;
    let entry = index.checked_mul(4)?.checked_add(8)?;
    let start = read(entry)?;
    let end = read(entry.checked_add(4)?)?;
    if start < header || start >= end { return None; }
    data.get(start..end)
}

#[no_mangle] extern "C" fn remoji_atlas_page(block: u32, len: *mut u32) -> *const u8 {
    let page = atlas_page(ATLAS_PAGES, block).unwrap_or(&[]);
    if !len.is_null() { unsafe { *len = page.len() as u32; } }
    page.as_ptr()
}
#[no_mangle] extern "C" fn remoji_atlas_pages_size() -> u32 { ATLAS_PAGES.len() as u32 }

#[no_mangle] extern "C" fn remoji_atlas_sources(len: *mut u32) -> *const u8 {
    static SOURCES: &[u8] = include_bytes!(concat!(env!("OUT_DIR"), "/emoji-atlas.map"));
    if !len.is_null() { unsafe { *len = SOURCES.len() as u32; } }
    SOURCES.as_ptr()
}
#[no_mangle] extern "C" fn remoji_item_id(i: u32) -> u32 {
    state().lock().unwrap().visible.get(i as usize).map(|&id| id as u32).unwrap_or(u32::MAX)
}
#[no_mangle] extern "C" fn remoji_init() { let _ = state(); }
#[no_mangle] extern "C" fn remoji_query(tab: u32, query: *const u16, len: u32) {
    if query.is_null() || len > 1024 { return; }
    let text = String::from_utf16_lossy(unsafe {std::slice::from_raw_parts(query,len as usize)});
    state().lock().unwrap().query(tab,&text);
}
#[no_mangle] extern "C" fn remoji_count() -> u32 { state().lock().unwrap().visible.len() as u32 }
#[no_mangle] extern "C" fn remoji_catalog_count() -> u32 { state().lock().unwrap().entries.len() as u32 }
#[no_mangle] extern "C" fn remoji_item(i:u32, field:u32, out:*mut u16, cap:u32) -> u32 {
    let s = state().lock().unwrap();
    s.item(i).map(|e|write_utf16(if field==0 {&e.text}else{&e.title},out,cap)).unwrap_or(0)
}
#[no_mangle] extern "C" fn remoji_kind(i:u32) -> u32 { state().lock().unwrap().item(i).map(|e|e.kind).unwrap_or(0) }
#[no_mangle] extern "C" fn remoji_pinned(i:u32) -> bool {
    let s = state().lock().unwrap();
    s.item(i).and_then(|e|s.usage.get(&e.text)).map(|u|u.pinned).unwrap_or(false)
}
#[no_mangle] extern "C" fn remoji_record(i:u32,pin:bool) -> bool {
    let mut s=state().lock().unwrap();
    let Some(t)=s.item(i).map(|e|e.text.clone()) else {return false;};
    let u=s.usage.entry(t).or_default();
    if pin {u.pinned=!u.pinned;} else {u.count=u.count.saturating_add(1);u.last=now();}
    s.save().is_ok()
}
#[no_mangle] extern "C" fn remoji_get_settings() -> Settings { state().lock().unwrap().settings }
#[no_mangle] extern "C" fn remoji_set_settings(settings: Settings) -> bool {
    let mut s=state().lock().unwrap(); s.settings=settings; s.save().is_ok()
}
#[no_mangle] extern "C" fn remoji_settings_path(out:*mut u16,cap:u32)->u32 {
    write_utf16(&state().lock().unwrap().path.to_string_lossy(),out,cap)
}

#[cfg(windows)]
extern "C" { fn remoji_native_run() -> i32; }
fn main() {
    #[cfg(windows)] { std::process::exit(unsafe { remoji_native_run() }); }
    #[cfg(not(windows))] { eprintln!("REmoji is a Windows desktop application."); }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn test_path() -> PathBuf { std::env::temp_dir().join(format!("remoji-test-{}-{}.tsv",std::process::id(),std::thread::current().name().unwrap_or("test").replace(':', "_"))) }
    #[test] fn unicode_sequences() {
        let entries = parse_catalog(include_str!("../data/emoji.tsv"));
        assert_eq!(entries.len(),3782);
        for v in ["🇪🇸","👩🏽‍💻","❤️","👍🏿","😂"] { assert!(entries.iter().any(|e|e.text==v),"{v}"); }
    }
    #[test] fn atlas_sources_match_catalog_order() {
        let sources = include_bytes!(concat!(env!("OUT_DIR"), "/emoji-atlas.map"));
        if sources.is_empty() { return; }
        let entries = parse_catalog(include_str!("../data/emoji.tsv"));
        assert_eq!(sources.len(), entries.len());
        let mut s = State::new(test_path());
        for glyph in ["😂", "👩🏽‍💻", "🇪🇸", "❤️", "👍🏿"] {
            s.query(1,glyph);
            let id = s.visible.iter().copied().find(|&id| s.entries[id].text==glyph).unwrap();
            assert!(id < sources.len());
            assert_ne!(sources[id],0,"expected art for {glyph}");
        }
    }
    #[test] fn compact_atlas_index_and_bounds() {
        let mut fixture = b"RMP1".to_vec();
        for n in [2u32, 20, 23, 25] { fixture.extend_from_slice(&n.to_le_bytes()); }
        fixture.extend_from_slice(b"abcde");
        assert_eq!(atlas_page(&fixture, 0), Some(&b"abc"[..]));
        assert_eq!(atlas_page(&fixture, 1), Some(&b"de"[..]));
        assert!(atlas_page(&fixture, 2).is_none());
        assert!(atlas_page(&fixture[..22], 0).is_none());
        assert!(atlas_page(&[], 0).is_none());
        fixture[8..12].copy_from_slice(&0u32.to_le_bytes());
        assert!(atlas_page(&fixture, 0).is_none());
        if !ATLAS_PAGES.is_empty() {
            let blocks = (3782 + 7) / 8;
            for block in 0..blocks {
                let page = atlas_page(ATLAS_PAGES, block).unwrap();
                assert!(page.starts_with(b"\x89PNG\r\n\x1a\n"));
            }
            assert!(atlas_page(ATLAS_PAGES, blocks).is_none());
        }
    }

    #[test] fn mixed_and_search() {
        let mut s=State::new(test_path());
        assert!(s.visible.iter().any(|&i|s.entries[i].kind==1));
        assert!(s.visible.iter().any(|&i|s.entries[i].kind==2));
        assert!(s.visible.iter().any(|&i|s.entries[i].kind==3));
        s.query(0,"lágrimas");
        assert!(s.visible.iter().any(|&i| s.entries[i].text=="😂"));
        s.query(3,"euro");
        assert!(s.visible.iter().any(|&i|s.entries[i].text=="€"));
        s.query(2,"table flip");
        assert!(s.visible.iter().any(|&i|s.entries[i].text.contains("┻━┻")));
    }
    #[test] fn settings_roundtrip() {
        let path=test_path(); let mut s=State::new(path.clone());
        s.settings.paste=0;
        s.settings.quick_select=1;
        s.settings.language=1;
        s.usage.insert("👩🏽‍💻".into(),Usage{count:12,last:now(),pinned:true});
        s.save().unwrap();
        let other=State::new(path.clone());
        assert_eq!(other.settings.paste,0);
        assert_eq!(other.settings.quick_select,1);
        assert_eq!(other.settings.language,1);
        assert!(other.usage["👩🏽‍💻"].pinned);
        assert_eq!(other.usage["👩🏽‍💻"].count,12);
        let _=fs::remove_file(path);
    }
    #[test] fn obsolete_memory_policy_ignored() {
        let path=test_path();
        // Keep all user settings/history from 0.1.4, but drop its obsolete
        // memory policy on the next save.
        fs::write(&path, "memory_policy\t2\nsettings\t0\t1\t2\t188\t0\n").unwrap();
        let s=State::new(path.clone());
        assert_eq!(s.settings,Settings {tray:0, autostart:1, modifiers:2, key:188, paste:0,quick_select:0,language:0});
        s.save().unwrap();
        assert!(!fs::read_to_string(&path).unwrap().contains("memory_policy"));
        let _=fs::remove_file(path);
    }
    #[test] fn language_preference_migration() {
        let path=test_path();
        // Keep the new field independently of the order of the legacy row.
        fs::write(&path, "language\tes\nsettings\t0\t1\t2\t188\t0\nquick_select\t1\n").unwrap();
        let s=State::new(path.clone());
        assert_eq!(s.settings.language,2);
        assert_eq!(s.settings.key,188);
        assert_eq!(s.settings.quick_select,1);
        s.save().unwrap();
        assert!(fs::read_to_string(&path).unwrap().contains("language\tes\n"));
        assert_eq!(State::new(path.clone()).settings.language,2);
        fs::write(&path,"language\tunknown\n").unwrap();
        assert_eq!(State::new(path.clone()).settings.language,0);
        let _=fs::remove_file(path);
    }
    #[test] fn utf16_not_truncated_mid_surrogate() {
        let mut b=[0u16;2]; assert_eq!(write_utf16("😀",b.as_mut_ptr(),2),0);
        let mut b=[0u16;3]; assert_eq!(write_utf16("😀",b.as_mut_ptr(),3),2);
    }
}
