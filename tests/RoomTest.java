package local.mc2.runner;
import java.util.concurrent.*;
import java.net.*;
import java.io.*;

public class RoomTest {
    record Msg(String type,int id,String text){}
    static Msg next(BlockingQueue<Msg> queue,String expected) throws Exception {
        Msg m=queue.poll(5,TimeUnit.SECONDS);
        if(m==null || !m.type.equals(expected))throw new AssertionError("Wanted "+expected+", got "+m);
        return m;
    }
    public static void main(String[] args)throws Exception{
        for(String bad:new String[]{"google.com","1.1.1.1","127.0.0.1","192.168.0.256","192.168.4.0:80","10.0.0.01"}){
            try {LanPipe.privateIP(bad);throw new AssertionError(bad);}catch(IOException expected){}
        }
        try(LanPipe check=new LanPipe(LanPipe.privateIP("192.168.0.8"),24,(a,b,c)->{})){
            assert check.onLink(LanPipe.privateIP("192.168.0.9"));
            assert !check.onLink(LanPipe.privateIP("192.168.1.9"));
        }
        Inet4Address local=(Inet4Address)InetAddress.getByAddress(new byte[]{127,0,0,1});
        BlockingQueue<Msg> h=new LinkedBlockingQueue<>(),c=new LinkedBlockingQueue<>();
        ExecutorService jobs=Executors.newFixedThreadPool(2);
        try(LanPipe host=new LanPipe(local,8,(a,b,d)->h.add(new Msg(a,b,d)));
            LanPipe client=new LanPipe(local,8,(a,b,d)->c.add(new Msg(a,b,d)))){
            jobs.submit(()->{host.host(0);return null;});
            Msg address=next(h,"host");
            String code=address.text.substring(address.text.length()-6);
            try { client.join(local,address.id,"000000"); throw new AssertionError("wrong code accepted"); }
            catch(IOException expected){}
            jobs.submit(()->{client.join(local,address.id,code);return null;});
            int peer=next(h,"peer").id;
            host.send(peer,"hello");
            assert next(c,"packet").text.equals("hello");
            String payload="A".repeat(88000);
            client.send(0,payload);
            assert next(h,"packet").text.equals(payload);
            client.close();
            assert next(h,"leave").id==peer;
        } finally { jobs.shutdownNow(); }
        System.out.println("PASS native framing, room code, subnet guard, 88k payload, disconnect");
    }
}
