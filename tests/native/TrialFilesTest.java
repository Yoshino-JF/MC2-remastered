package local.retrodroid.lab;

import java.nio.file.Files;
import java.nio.file.Path;

public final class TrialFilesTest {
    private static void check(boolean ok){if(!ok)throw new AssertionError();}
    public static void main(String[] args)throws Exception{
        Path cache=Files.createTempDirectory(Path.of(args[0]),"private-");
        String tag="rd-window-"+"1".repeat(32);
        Path folder=Files.createDirectory(cache.resolve(tag));
        Path other=Files.writeString(cache.resolve("rd-data-test.bin"),"user");
        for(String name:new String[]{"slot0","slot1","slot2","slot3","pending"})
            Files.writeString(folder.resolve(name),"test");
        check(!TrialFiles.clear(cache,"../"+tag));
        check(!TrialFiles.clear(cache,"rd-live"));
        Path stranger=Files.writeString(folder.resolve("notes"),"private");
        check(!TrialFiles.clear(cache,tag));
        check(Files.readString(stranger).equals("private") && Files.exists(folder.resolve("slot1")));
        Files.delete(stranger);
        check(TrialFiles.clear(cache,tag) && Files.notExists(folder));
        check(TrialFiles.clear(cache,tag));
        Files.createDirectory(folder);
        Path nested=Files.createDirectory(folder.resolve("slot2"));
        check(!TrialFiles.clear(cache,tag) && Files.isDirectory(nested));
        Files.delete(nested);
        check(TrialFiles.clear(cache,tag));
        check(Files.readString(other).equals("user"));
        Files.delete(other);
        Files.delete(cache);
        System.out.println("PASS private cleanup, traversal, foreign files, nested directory, sibling and retry");
    }
}
