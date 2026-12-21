package local.retrodroid.lab;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Base64;
public final class PreviewTest {
    public static void main(String[] args)throws Exception{
        var library=Files.readAllLines(Path.of(args[0]));
        Path sample=Path.of(args[1]);
        Path folder=Files.createTempDirectory(Path.of(args[0]).getParent(),"rd-input-");
        PreviewInput input=new PreviewInput(folder);
        assert !input.start() && input.finish()==null;
        assert !input.append(123,"AQID");
        for(String line:library){
            int pos=line.indexOf(' ');
            assert input.library(Integer.parseInt(line.substring(0,pos)),line.substring(pos+1));
        }
        assert !input.start(true) && !input.cached() && input.finish()==null;
        try(var files=Files.list(folder)){assert files.findAny().isEmpty();}
        // A one-byte change in the middle of the imported CJK font must
        // invalidate both the streaming import and the warm cache.
        final int fontByte=17085002+7062510;
        for(int round=0;round<5;round++){
            if(round==4){
                // Exercise a separate cold open without touching an existing mapping.
                Path other=Files.createTempDirectory(folder,"font-");
                input=new PreviewInput(other);
                Path corrupt=other.resolve("rd-data-"+PreviewPlan.SHA+".bin");
                Files.copy(sample,corrupt);
                try(var f=new java.io.RandomAccessFile(corrupt.toFile(),"rw")){
                    f.seek(fontByte);int old=f.read();assert old>=0;
                    f.seek(fontByte);f.write(old^1);
                }
            }
            for(String line:library){
                int pos=line.indexOf(' ');
                assert input.library(Integer.parseInt(line.substring(0,pos)),line.substring(pos+1));
            }
            if(round==4){
                assert !input.start(true) && !input.cached() && input.finish()==null;
                continue;
            }
            assert input.start(round==3);
            assert input.cached()==(round==3);
            if(round==0){assert !input.append(2,"AQID");assert input.finish()==null;continue;}
            if(!input.cached())try(var stream=Files.newInputStream(sample)){
                for(int p=0;p<PreviewPlan.SIZE;p+=98304){
                    byte[] part=stream.readNBytes(98304);
                    if(round==1 && p<=fontByte && fontByte<p+part.length)part[fontByte-p]^=1;
                    assert input.append(p,Base64.getEncoder().encodeToString(part));
                }
            }
            PreviewInput.Payload result=input.finish();
            if(round==1)assert result==null;
            else{
                assert result!=null && result.bytes.isDirect() && result.bytes.isReadOnly();
                assert result.bytes.remaining()==PreviewPlan.SIZE;
                assert Files.mismatch(sample,folder.resolve("rd-data-"+PreviewPlan.SHA+".bin"))==-1;
                assert CachedLibrary.matches(result.elf);
            }
            assert input.finish()==null;
        }
        Path bad=Files.createTempDirectory(folder,"bad-");
        try(var f=new java.io.RandomAccessFile(bad.resolve("rd-data-"+PreviewPlan.SHA+".bin").toFile(),"rw")){
            f.setLength(PreviewPlan.SIZE);
        }
        input=new PreviewInput(bad);
        for(String line:library){
            int pos=line.indexOf(' ');
            assert input.library(Integer.parseInt(line.substring(0,pos)),line.substring(pos+1));
        }
        assert input.start() && !input.cached() && input.finish()==null;
        try(var files=Files.list(bad)){assert files.noneMatch(p->p.toString().endsWith(".part"));}
        System.out.println("PASS native input order, digest, length, read-only mapping, warm reuse and modified font rejection on import and warm open");
    }
}
