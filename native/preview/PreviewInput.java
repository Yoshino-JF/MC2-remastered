package local.retrodroid.lab;

import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.io.IOException;
import java.io.OutputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Base64;

// Validate all bytes before native code may parse legacy formats. No paths or filenames from JS.
public final class PreviewInput {
    private final CachedLibrary library=new CachedLibrary();
    private final Path directory,cache;
    private Path temp;
    private OutputStream output;
    private ByteBuffer data;
    private int received;
    private byte[] elf;
    private MessageDigest hash;
    private static final int MAX=98304;
    public PreviewInput(Path dir){
        directory=dir;
        cache=dir.resolve("rd-data-"+PreviewPlan.SHA+".bin");
    }
    public void clear(){
        if(output!=null)try{output.close();}catch(IOException ignored){}
        if(temp!=null)try{Files.deleteIfExists(temp);}catch(IOException ignored){}
        output=null;temp=null;received=0;
        library.reset();data=null;elf=null;hash=null;
    }
    private static boolean matches(byte[] h){
        for(int i=0;i<h.length;i++)
            if((h[i]&255)!=Integer.parseInt(PreviewPlan.SHA.substring(2*i,2*i+2),16))return false;
        return true;
    }
    private ByteBuffer map(Path path)throws IOException{
        try(FileChannel ch=FileChannel.open(path,java.nio.file.StandardOpenOption.READ)){
            if(ch.size()!=PreviewPlan.SIZE)return null;
            return ch.map(FileChannel.MapMode.READ_ONLY,0,PreviewPlan.SIZE);
        }
    }
    public boolean cached(){return data!=null;}
    public boolean library(int pos,String s){
        if(pos==0)clear();
        return library.append(pos,s);
    }
    public boolean start(){return start(false);}
    boolean start(boolean cachedOnly){
        elf=library.finish();
        if(elf==null || PreviewPlan.SIZE>320*1024*1024){clear();return false;}
        try{
            hash=MessageDigest.getInstance("SHA-256");
            if(Files.isRegularFile(cache)){
                ByteBuffer saved=map(cache);
                if(saved!=null){
                    hash.update(saved.duplicate());
                    if(matches(hash.digest())){data=saved;return true;}
                }
            }
            if(cachedOnly){clear();return false;}
            temp=Files.createTempFile(directory,"rd-input-",".part");
            output=Files.newOutputStream(temp);
            return true;
        }catch(IOException|NoSuchAlgorithmException|OutOfMemoryError e){clear();return false;}
    }
    public boolean append(int offset,String encoded){
        if(output==null || received!=offset || encoded==null || encoded.length()>4*MAX/3){
            clear();return false;
        }
        try{
            byte[] b=Base64.getDecoder().decode(encoded);
            if(b.length==0 || b.length>PreviewPlan.SIZE-received){clear();return false;}
            output.write(b);hash.update(b);received+=b.length;return true;
        }catch(IOException|IllegalArgumentException e){clear();return false;}
    }
    public static final class Payload {
        final byte[] elf;final ByteBuffer bytes;
        Path opening;
        private Payload(byte[] elf,ByteBuffer data){this.elf=elf;bytes=data;}
    }
    // The standalone APK is signed after the build checks every packed range.
    // Map only the uncompressed game entry, never the whole archive.
    static Payload embedded(java.io.InputStream lib,FileChannel apk,long offset,long length)throws IOException{
        if(length!=PreviewPlan.SIZE || offset<0 || offset>apk.size()-length)
            throw new IOException("Invalid bundled game range");
        byte[] bytes=new byte[7931887];
        new java.io.DataInputStream(lib).readFully(bytes);
        if(lib.read()!=-1 || !CachedLibrary.matches(bytes))throw new IOException("Invalid bundled library");
        return new Payload(bytes,apk.map(FileChannel.MapMode.READ_ONLY,offset,length));
    }
    public Payload finish(){
        try{
            if(data!=null)return new Payload(elf,data);
            if(output==null || received!=PreviewPlan.SIZE || !matches(hash.digest()))return null;
            output.close();output=null;
            Files.move(temp,cache,StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
            temp=null;
            data=map(cache);
            return data==null?null:new Payload(elf,data);
        }catch(IOException|OutOfMemoryError e){return null;}
        finally{clear();}
    }
}
