package local.retrodroid.lab;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Base64;
import java.util.zip.ZipFile;
import java.io.RandomAccessFile;

public final class OpeningCacheTest {
    static boolean send(OpeningCache cache,ZipFile zip,boolean corrupt)throws Exception{
        try(var data=zip.getInputStream(zip.getEntry("GloftBPHP/data/intro/logo.mp4"))){
            for(int pos=0;pos<OpeningCache.SIZE;pos+=98304){
                byte[] b=data.readNBytes(98304);
                if(corrupt && pos==98304)b[0]^=1;
                if(!cache.append(pos,Base64.getEncoder().encodeToString(b)))return false;
            }
            return data.read()==-1;
        }
    }
    public static void main(String[] args)throws Exception{
        Path dir=Files.createTempDirectory(Path.of(args[0]),"movie-test-");
        var c=new OpeningCache(dir);
        try(ZipFile zip=new ZipFile("input/mc2-105.zip")){
            assert c.needsData() && !c.append(3,"AAAA");
            assert c.needsData() && !c.append(0,"invalid!");
            assert c.needsData() && !c.append(0,"AAAA");
            assert c.needsData() && c.append(0,Base64.getEncoder().encodeToString(new byte[98304]));
            assert c.take()==null;
            assert c.needsData() && !send(c,zip,true) && c.take()==null;
            assert c.needsData() && send(c,zip,false);
            Path file=c.take();
            assert file!=null && Files.size(file)==OpeningCache.SIZE;
            var warm=new OpeningCache(dir);
            assert !warm.needsData() && file.equals(warm.take());
            try(var edit=new RandomAccessFile(file.toFile(),"rw")){
                edit.seek(500);int b=edit.read();edit.seek(500);edit.write(b^1);
            }
            assert warm.needsData() && warm.take()==null;
            assert warm.needsData() && send(warm,zip,false) && file.equals(warm.take());
            Files.delete(file);
        }
        Files.delete(dir);
        System.out.println("PASS 1.0.5 movie cache, short/bad/out-of-order blocks, interrupted transfer, SHA, reuse, repair");
    }
}
