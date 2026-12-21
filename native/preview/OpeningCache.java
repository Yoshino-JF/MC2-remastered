package local.retrodroid.lab;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Base64;

// Optional local 1.0.5 movie. No JS-controlled paths and no changes to the
// native game data hash. Never hand unverified bytes to the system decoder.
final class OpeningCache {
    static final int SIZE=26960292;
    private static final int BLOCK=98304;
    private static final String SHA="06987e08706ae12b92af7fca025720f069113ea8fe8255030a5f2437739444e1";
    private final Path movie;
    private boolean verified;
    private int offset=-1;

    OpeningCache(Path dir){movie=dir.resolve("rd-mc2-opening-105.mp4");}

    private boolean matches()throws IOException {
        if(!Files.isRegularFile(movie) || Files.size(movie)!=SIZE)return false;
        MessageDigest digest;
        try{digest=MessageDigest.getInstance("SHA-256");}
        catch(NoSuchAlgorithmException e){return false;}
        try(InputStream in=Files.newInputStream(movie)){
            byte[] buf=new byte[65536];
            for(int n;(n=in.read(buf))!=-1;)digest.update(buf,0,n);
        }
        byte[] bytes=digest.digest();
        for(int i=0;i<bytes.length;i++)
            if((bytes[i]&255)!=Integer.parseInt(SHA.substring(2*i,2*i+2),16))return false;
        return true;
    }

    // Called on the JS bridge thread, never from the UI thread.
    boolean needsData(){
        reset();
        try{
            verified=matches();
            if(!verified)offset=0;
            return !verified;
        }catch(IOException e){return false;}
    }
    boolean append(int pos,String encoded){
        if(offset<0 || pos!=offset || encoded==null || encoded.length()>4*BLOCK/3){
            reset();return false;
        }
        try{
            byte[] bytes=Base64.getDecoder().decode(encoded);
            if(bytes.length!=Math.min(BLOCK,SIZE-offset)){reset();return false;}
            // No file descriptor survives a JS interruption. Partial files are
            // rejected on the next launch, even after process death.
            if(offset==0)Files.write(movie,bytes);
            else Files.write(movie,bytes,StandardOpenOption.APPEND);
            offset+=bytes.length;
            if(offset==SIZE){
                if(!matches()){reset();return false;}
                offset=-1;
                verified=true;
            }
            return true;
        }catch(IOException|IllegalArgumentException e){reset();return false;}
    }
    Path take(){
        Path found=verified?movie:null;
        reset();
        return found;
    }
    void reset(){
        if(offset>0)try{Files.deleteIfExists(movie);}catch(IOException ignored){}
        offset=-1;
        verified=false;
    }
}
