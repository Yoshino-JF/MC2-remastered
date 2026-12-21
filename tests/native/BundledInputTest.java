package local.retrodroid.lab;

import java.io.InputStream;
import java.io.IOException;
import java.nio.channels.FileChannel;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.HexFormat;
import java.util.zip.ZipFile;

public final class BundledInputTest {
    public static void main(String[] args)throws Exception{
        Path file=Path.of(args[0]);
        long offset=Long.parseLong(args[1]);
        PreviewInput.Payload data;
        try(var z=new ZipFile(file.toFile());var apk=FileChannel.open(file);
            var lib=z.getInputStream(z.getEntry("assets/mc2/guest.bin"))){
            for(long bad:new long[]{-1,apk.size()}){
                try{
                    PreviewInput.embedded(InputStream.nullInputStream(),apk,bad,PreviewPlan.SIZE);
                    throw new AssertionError("Invalid asset range accepted");
                }catch(IOException expected){}
            }
            data=PreviewInput.embedded(lib,apk,offset,PreviewPlan.SIZE);
        }
        if(!data.bytes.isDirect() || !data.bytes.isReadOnly() || data.bytes.remaining()!=PreviewPlan.SIZE)
            throw new AssertionError("Expected a read-only direct mapping");
        var digest=MessageDigest.getInstance("SHA-256");
        digest.update(data.bytes.duplicate());
        if(!HexFormat.of().formatHex(digest.digest()).equals(PreviewPlan.SHA))
            throw new AssertionError("APK mapping differs from the engine pack");
        System.out.println("PASS cold launch input: mapped "+data.bytes.remaining()+" bytes and verified ARMv7 ELF after file close");
    }
}
