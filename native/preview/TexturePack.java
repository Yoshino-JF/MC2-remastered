package local.retrodroid.lab;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

// One validated, atomic, app-private cache. No user-controlled extraction paths.
final class TexturePack {
    static final String FILE="textures-v1.bin";
    static final long MAGIC=0x5244544558303100L; // RDTEX01, NUL
    private static final int LIMIT=90*1024*1024;
    private static final String[] NAMES={"m16.png","arms.png"};
    interface Decoder {
        void decode(InputStream source,int size,Rows destination) throws IOException;
    }
    static final class Rows {
        private final RandomAccessFile out;
        final CRC32 crc=new CRC32();
        private final byte[] rgba;
        private int remaining;
        Rows(RandomAccessFile out,int size){this.out=out;rgba=new byte[size*4];remaining=size;}
        void row(int[] pixels) throws IOException{
            if(remaining<=0 || pixels.length!=rgba.length/4)throw new IOException("PNG 行数或宽度错误");
            int i=0;
            for(int p:pixels){
                rgba[i++]=(byte)(p>>>16);rgba[i++]=(byte)(p>>>8);
                rgba[i++]=(byte)p;rgba[i++]=(byte)(p>>>24);
            }
            out.write(rgba);
            crc.update(rgba);
            remaining--;
        }
    }
    static String describe(File file){
        if(!file.isFile())return "";
        try(RandomAccessFile in=new RandomAccessFile(file,"r")){
            if(in.readLong()!=MAGIC)return "";
            long length=24;
            StringJoiner text=new StringJoiner(" · ");
            for(int i=0;i<2;i++){
                int side=in.readInt();in.readInt();
                if(side==0)continue;
                int base=1024>>i;
                if(side!=base*2 && side!=base*4)return "";
                length+=4L*side*side;
                text.add((i==0?"M16 ":"手臂 ")+(side/base)+"×");
            }
            return length==in.length()?text.toString():"";
        }catch(IOException e){return "";}
    }
    static String install(Path dir,InputStream source,Decoder decoder) throws IOException {
        Path zip=Files.createTempFile(dir,"import-",".zip");
        try{
            try(OutputStream out=Files.newOutputStream(zip)){
                byte[] b=new byte[65536];
                int total=0;
                for(int n;(n=source.read(b))!=-1;){
                    if((total+=n)>LIMIT)throw new IOException("ZIP 超过 90 MiB");
                    out.write(b,0,n);
                }
            }
            Path stage=Files.createTempFile(dir,"textures-",".tmp");
            try{
                unpack(zip.toFile(),stage.toFile(),decoder);
                String label=describe(stage.toFile());
                if(label.isEmpty())throw new IOException("没有可用材质");
                Files.move(stage,dir.resolve(FILE),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
                return label;
            }finally{Files.deleteIfExists(stage);}
        }finally{Files.deleteIfExists(zip);}
    }
    private static void unpack(File file,File stage,Decoder decoder) throws IOException{
        try(ZipFile zip=new ZipFile(file);RandomAccessFile out=new RandomAccessFile(stage,"rw")){
            if(zip.size()<1 || zip.size()>2)throw new IOException("只支持根目录的 m16.png 和 arms.png");
            ZipEntry[] entries=new ZipEntry[2];
            Enumeration<? extends ZipEntry> en=zip.entries();
            while(en.hasMoreElements()){
                ZipEntry e=en.nextElement();
                int i=Arrays.asList(NAMES).indexOf(e.getName());
                if(i<0 || entries[i]!=null || e.isDirectory())throw new IOException("文件名不匹配或重复");
                entries[i]=e;
            }
            out.writeLong(MAGIC);out.writeLong(0);out.writeLong(0);
            for(int i=0;i<2;i++){
                ZipEntry e=entries[i];if(e==null)continue;
                int base=1024>>i;
                if(e.getSize()<45 || e.getSize()>4L*base*base*16+1048576)
                    throw new IOException("PNG 文件长度错误");
                int side;
                try(DataInputStream in=new DataInputStream(zip.getInputStream(e))){
                    if(in.readLong()!=0x89504e470d0a1a0aL || in.readInt()!=13 || in.readInt()!=0x49484452)
                        throw new IOException("请使用 PNG 图片");
                    side=in.readInt();
                    if(in.readInt()!=side || (side!=base*2 && side!=base*4))
                        throw new IOException(NAMES[i]+" 需要 "+base*2+" 或 "+base*4+" 的正方形图片");
                    int depth=in.readUnsignedByte(),type=in.readUnsignedByte();
                    if(depth!=8 || (type!=2 && type!=6))throw new IOException("请使用 8 位 RGB 或 RGBA PNG");
                }
                // Check every PNG chunk before decoding. Some decoders accept partial images.
                checkPng(zip,e);
                Rows rows=new Rows(out,side);
                try(InputStream input=zip.getInputStream(e)){decoder.decode(input,side,rows);}
                if(rows.remaining!=0)throw new IOException("PNG 不完整");
                long pos=out.getFilePointer();
                out.seek(8+i*8);out.writeInt(side);out.writeInt((int)rows.crc.getValue());out.seek(pos);
            }
            out.getFD().sync();
        }
    }
    private static void checkPng(ZipFile zip,ZipEntry entry)throws IOException{
        CRC32 all=new CRC32(),part=new CRC32();
        try(DataInputStream in=new DataInputStream(new CheckedInputStream(
                new BufferedInputStream(zip.getInputStream(entry)),all))){
            in.readLong();
            long left=entry.getSize()-8;
            byte[] buf=new byte[32768];
            for(int chunks=0;;chunks++){
                int n=in.readInt(),type=in.readInt();
                if(chunks>32768 || n<0 || n>left-12 || type==0x6163544c)throw new IOException("PNG 块无效");
                left-=12L+n;
                part.reset();
                for(int shift=24;shift>=0;shift-=8)part.update(type>>>shift);
                while(n>0){
                    int k=Math.min(buf.length,n);in.readFully(buf,0,k);part.update(buf,0,k);n-=k;
                }
                if(in.readInt()!=(int)part.getValue())throw new IOException("PNG 校验失败");
                if(type==0x49454e44)break;
            }
            if(left!=0 || in.read()!=-1 || all.getValue()!=entry.getCrc())throw new IOException("压缩包校验失败");
        }
    }
}
