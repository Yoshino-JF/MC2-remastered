package local.retrodroid.lab;

import java.io.IOException;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.ArrayList;

// Only linked into the private diagnostic APK. No caller-supplied user paths.
final class TrialFiles {
    static boolean clear(Path cache,String tag) throws IOException {
        if(!tag.matches("rd-window-[0-9a-f]{32}"))return false;
        Path dir=cache.resolve(tag);
        if(Files.notExists(dir,LinkOption.NOFOLLOW_LINKS))return true;
        if(!Files.isDirectory(dir,LinkOption.NOFOLLOW_LINKS))return false;
        ArrayList<Path> slots=new ArrayList<>();
        try(DirectoryStream<Path> files=Files.newDirectoryStream(dir)){
            for(Path p:files){
                if(!p.getFileName().toString().matches("slot[0-3]|pending") ||
                   !Files.isRegularFile(p,LinkOption.NOFOLLOW_LINKS))return false;
                slots.add(p);
            }
        }
        for(Path p:slots)Files.delete(p);
        Files.delete(dir);
        return Files.notExists(dir,LinkOption.NOFOLLOW_LINKS);
    }
}
