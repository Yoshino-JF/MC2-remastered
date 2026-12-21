package local.retrodroid.lab;

import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Base64;

// Only a single, pinned ARMv7 library may cross the WebView boundary.
public final class CachedLibrary {
    static final int SIZE=7931887, CHUNK=24576;
    private static final String HASH="a3a29a431edcb77400cb97c5024f2cc4773714279c47351c299e0a4249ab920c";
    private byte[] buffer;
    private int used;
    public static boolean matches(byte[] bytes){
        if(bytes==null || bytes.length!=SIZE)return false;
        try{
            byte[] digest=MessageDigest.getInstance("SHA-256").digest(bytes);
            for(int i=0;i<digest.length;i++)
                if((digest[i]&255)!=Integer.parseInt(HASH.substring(i*2,i*2+2),16))return false;
            return true;
        }catch(NoSuchAlgorithmException e){throw new AssertionError(e);}
    }
    public void reset(){buffer=null;used=0;}
    public boolean append(int offset,String encoded){
        if(offset==0)reset();
        if(offset!=used || offset>=SIZE || encoded==null || encoded.length()>32768){reset();return false;}
        try{
            byte[] part=Base64.getDecoder().decode(encoded);
            if(part.length!=Math.min(CHUNK,SIZE-used)){reset();return false;}
            if(buffer==null)buffer=new byte[SIZE];
            System.arraycopy(part,0,buffer,used,part.length);
            used+=part.length;
            return true;
        }catch(IllegalArgumentException e){reset();return false;}
    }
    public byte[] finish(){
        byte[] result=used==SIZE && matches(buffer)?buffer:null;
        reset();
        return result;
    }
}
