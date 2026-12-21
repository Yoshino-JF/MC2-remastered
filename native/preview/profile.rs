//! A complete set of guest files per generation. Guest names are never host paths.
use std::{collections::BTreeMap, fs::{self, File}, io::{self, Write}, path::PathBuf};

const MAGIC: &[u8] = b"RDMC2105\x01";
const LIMIT: usize = 1024 * 1024;
type Files = BTreeMap<String,Vec<u8>>;

fn crc(data:&[u8])->u32 {
    let mut c = !0u32;
    for &v in data {
        c ^= v as u32;
        for _ in 0..8 { c = (c>>1) ^ (0xedb88320 & 0u32.wrapping_sub(c&1)); }
    }
    !c
}
fn encode(seq:u64, files:&Files)->io::Result<Vec<u8>> {
    let mut b = MAGIC.to_vec();
    b.extend(seq.to_le_bytes());
    for (name, data) in files {
        if name.is_empty() || name.len()>255 || b.len()+name.len()+data.len()+9>LIMIT {
            return Err(io::Error::other("save too large"));
        }
        b.push(name.len() as u8);
        b.extend((data.len() as u32).to_le_bytes());
        b.extend(name.as_bytes());
        b.extend(data);
    }
    b.extend(crc(&b).to_le_bytes());
    Ok(b)
}
fn parse(b:&[u8])->Option<(u64,Files)> {
    if b.len()>LIMIT || !b.starts_with(MAGIC) { return None; }
    let (body,check)=b.split_at(b.len()-4);
    if crc(body).to_le_bytes()!=check { return None; }
    let mut s = body.get(MAGIC.len()..)?;
    let seq = u64::from_le_bytes(s.split_off(..8)?.try_into().ok()?);
    let mut files = Files::new();
    while !s.is_empty() {
        let n = *s.split_off_first()? as usize;
        let len = u32::from_le_bytes(s.split_off(..4)?.try_into().ok()?) as usize;
        let key = std::str::from_utf8(s.split_off(..n)?).ok()?;
        if n==0 || files.len()>=128 || files.insert(key.to_string(),s.split_off(..len)?.to_vec()).is_some(){return None;}
    }
    Some((seq,files))
}

#[derive(Default)]
pub struct Profile {
    root: Option<PathBuf>, seq:u64, files:Files, dirty:bool,
    pub restored:u64, pub recovered:bool, pub writes:u32, pub loads:u32,
}
impl Profile {
    pub fn open(root:Option<PathBuf>)->io::Result<Self>{
        let mut p=Self::default();
        if let Some(dir)=root {
            fs::create_dir_all(&dir)?;
            for i in 0..4 {
                let path=dir.join(format!("slot{i}"));
                let meta=match fs::metadata(&path) {
                    Err(e) if e.kind()==io::ErrorKind::NotFound=>continue,
                    other=>other?,
                };
                if meta.len()<=LIMIT as u64 {
                    if let Some((seq,files))=parse(&fs::read(path)?) {
                        if seq>0 && seq%4==i {
                            if seq>p.seq { p.seq=seq; p.files=files; }
                            continue;
                        }
                    }
                }
                p.recovered=true;
            }
            if p.seq==0 && p.recovered { return Err(io::Error::other("no valid save slot")); }
            p.restored=p.seq;
            p.root=Some(dir);
        }
        Ok(p)
    }
    pub fn load(&mut self,k:&str)->Option<Vec<u8>>{
        let data=self.files.get(k)?;
        self.loads+=1;
        #[cfg(windows)]
        if self.root.is_some(){ eprintln!("LOAD {k} bytes={} crc={:08x}",data.len(),crc(data)); }
        Some(data.clone())
    }
    pub fn store(&mut self,k:&str,data:&[u8]){
        if self.files.get(k).map(Vec::as_slice)!=Some(data) {
            #[cfg(windows)]
            if self.root.is_some(){eprintln!("SAVE {k} bytes={} crc={:08x}",data.len(),crc(data));}
            self.files.insert(k.to_owned(),data.to_vec()); self.dirty=true;
        }
    }
    pub fn delete(&mut self,k:&str){ self.dirty |= self.files.remove(k).is_some(); }
    pub fn flush(&mut self)->io::Result<()>{
        if !self.dirty {return Ok(())}
        if let Some(dir)=&self.root {
            let seq=self.seq.checked_add(1).ok_or(io::Error::other("save sequence"))?;
            let bytes=encode(seq,&self.files)?;
            let tmp=dir.join("pending");
            let mut f=File::create(&tmp)?;
            f.write_all(&bytes)?;
            f.sync_all()?;
            drop(f);
            fs::rename(tmp,dir.join(format!("slot{}",seq%4)))?;
            self.seq=seq; self.writes+=1;
            #[cfg(unix)]
            File::open(dir)?.sync_all()?;
        }
        self.dirty=false;
        Ok(())
    }
    fn import(&mut self,b:&[u8])->io::Result<()> {
        let (_,files)=parse(b).ok_or(io::Error::other("invalid save"))?;
        if !files.contains_key("app/SaveGame.bin") || files.iter().any(|(k,v)|{
            match k.as_str() {
                "app/SaveGame.bin"|"app/CheckPoint.bin" => v.is_empty(),
                // Observed guest layout 0, two header words and ten (x,y) pairs.
                "app/CustomHud0.bin" => v.len()!=88 || v[..8]!=[3,0,0,0,14,20,0,0] ||
                    v[8..].chunks_exact(4).any(|bytes|{
                        let p=f32::from_le_bytes(bytes.try_into().unwrap());
                        !p.is_finite() || p.abs()>2048.0
                    }),
                _ => true,
            }
        }) {return Err(io::Error::other("wrong game files"))}
        self.files=files; self.dirty=true; self.flush()
    }
}

// Called only while no game session is active. Never adopt an external generation number.
#[cfg(target_os="android")]
#[no_mangle]
pub unsafe extern "C" fn rd_profile(dir:*const std::ffi::c_char,buf:*mut u8,len:usize)->i32 {
    let Ok(path)=std::ffi::CStr::from_ptr(dir).to_str() else {return -1};
    let Ok(mut p)=Profile::open(Some(path.into())) else {return -1};
    if len>0 {
        return if p.import(std::slice::from_raw_parts(buf,len)).is_ok(){0}else{-1}
    }
    if p.seq==0 {return 0}
    let Ok(bytes)=encode(p.seq,&p.files) else {return -1};
    std::ptr::copy_nonoverlapping(bytes.as_ptr(),buf,bytes.len());
    bytes.len() as i32
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn custom_hud_import(){
        let mut p=Profile::default();
        let mut hud=vec![3,0,0,0,14,20,0,0];
        for i in 0..20 {hud.extend((i as f32*8.5).to_le_bytes());}
        let save=|name:&str,data:&[u8]|encode(1,&Files::from([
            (String::from("app/SaveGame.bin"),vec![1]),(name.into(),data.to_vec())
        ])).unwrap();
        let key="app/CustomHud0.bin";
        p.import(&save(key,&hud)).unwrap();
        let original=hud.clone();
        assert!(p.import(&save("app/CustomHud9.bin",&hud)).is_err());
        assert!(p.import(&save(key,&hud[..7])).is_err());
        hud[0]=4;
        assert!(p.import(&save(key,&hud)).is_err());
        hud[0]=3;
        hud[8..12].copy_from_slice(&f32::NAN.to_le_bytes());
        assert!(p.import(&save(key,&hud)).is_err());
        assert_eq!(p.load(key),Some(original));
    }
    #[test]
    fn cold_start_rotation_and_damage(){
        let dir=std::env::temp_dir().join(format!("rd-test-{}-{}",std::process::id(),std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
        fs::create_dir(&dir).unwrap();
        let open=||Profile::open(Some(dir.clone())).unwrap();
        let mut p=open();
        for n in 1..=6 {
            p.store("app/SaveGame.bin",&[n]); p.store("app/CheckPoint.bin",&[n,7]);
            p.flush().unwrap();
        }
        assert_eq!(fs::read_dir(&dir).unwrap().count(),4);
        let old=fs::read(dir.join("slot2")).unwrap();
        fs::write(dir.join("pending"),b"torn").unwrap();
        assert_eq!(open().restored,6);
        let mut bad=old.clone();bad[10]^=1;
        fs::write(dir.join("slot2"),&bad).unwrap();
        let mut recovered=open();
        assert!(recovered.recovered && recovered.restored==5);
        assert_eq!(recovered.load("app/CheckPoint.bin"),Some(vec![5,7]));
        assert!(recovered.import(&bad).is_err());
        recovered.import(&old).unwrap();
        assert_eq!(open().load("app/SaveGame.bin"),Some(vec![6]));
        recovered.delete("app/CheckPoint.bin");recovered.flush().unwrap();
        assert!(open().load("app/CheckPoint.bin").is_none());
        for i in 0..old.len(){assert!(parse(&old[..i]).is_none())}
        for i in 0..4{fs::remove_file(dir.join(format!("slot{i}"))).unwrap();}
        fs::remove_dir(dir).unwrap();
    }
}
