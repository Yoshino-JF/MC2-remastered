package local.retrodroid.lab;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

public final class CacheTest {
    public static void main(String[] args)throws Exception{
        List<String> lines=Files.readAllLines(Path.of(args[0]));
        CachedLibrary receiver=new CachedLibrary();
        assert receiver.finish()==null;
        assert !receiver.append(5,"AAAA");
        assert !receiver.append(0,"not base64!");
        assert !receiver.append(0,"AAAA");
        assert !receiver.append(0,"A".repeat(32769));
        for(int round=0;round<3;round++){
            for(String line:lines){
                int split=line.indexOf(' ');
                int offset=Integer.parseInt(line.substring(0,split));
                String part=line.substring(split+1);
                if(round==1 && offset==0)part=(part.startsWith("A")?"B":"A")+part.substring(1);
                if(!receiver.append(offset,part))throw new AssertionError("chunk "+offset);
            }
            byte[] result=receiver.finish();
            assert (result!=null)==(round!=1);
            assert receiver.finish()==null;
        }
        System.out.println("PASS Java received "+lines.size()+" cache chunks, SHA-256 pin, tamper rejection and clean retry");
    }
}
