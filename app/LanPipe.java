package local.mc2.runner;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.security.SecureRandom;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicInteger;

// Native framing only. Virtual game addresses and ports never reach the OS socket API.
final class LanPipe implements AutoCloseable {
    interface Sink { void event(String event, int id, String value); }
    static final int PORT=39217, LIMIT=96000;
    final Inet4Address local;
    final int prefix;
    final Sink sink;
    private final ConcurrentMap<Integer,Peer> peers=new ConcurrentHashMap<>();
    private final ExecutorService pool=Executors.newCachedThreadPool();
    private final AtomicInteger serial=new AtomicInteger();
    private final Semaphore slots=new Semaphore(9);
    private volatile ServerSocket listener;
    private volatile boolean stopped;

    LanPipe(Inet4Address address,int bits,Sink callback) {
        local=address; prefix=bits; sink=callback;
    }
    static Inet4Address privateIP(String input) throws IOException {
        String[] words=input.split("\\.",-1);
        if(words.length!=4) throw new IOException("请填写局域网 IPv4 地址");
        byte[] raw=new byte[4];
        for(int i=0;i<4;i++){
            if(!words[i].matches("0|[1-9][0-9]{0,2}") || Integer.parseInt(words[i])>255) throw new IOException("地址格式有误");
            raw[i]=(byte)Integer.parseInt(words[i]);
        }
        Inet4Address ip=(Inet4Address)InetAddress.getByAddress(raw);
        if(!ip.isSiteLocalAddress()) throw new IOException("只接受私有局域网地址");
        return ip;
    }
    boolean onLink(InetAddress address){
        if(!(address instanceof Inet4Address) || prefix<1 || prefix>32) return false;
        byte[] a=local.getAddress(),b=address.getAddress();
        for(int i=0;i<prefix;i++) if(((a[i/8]^b[i/8]) & (128>>(i%8)))!=0)return false;
        return address.isSiteLocalAddress() || (local.isLoopbackAddress() && address.isLoopbackAddress());
    }
    void start(boolean host,String address,String code){
        pool.execute(()->{
            try{
                if(host) host(PORT);
                else {
                    Inet4Address destination=privateIP(address);
                    if(!onLink(destination)||destination.equals(local))throw new IOException("房主必须在同一 Wi-Fi 网段的另一台设备上");
                    if(!code.matches("[0-9]{6}"))throw new IOException("请输入六位房间码");
                    join(destination,PORT,code);
                }
            }catch(Exception e){if(!stopped)sink.event("error",0,"局域网连接失败 · "+e.getMessage());}
        });
    }
    void host(int port) throws IOException {
        String code=Integer.toString(new SecureRandom().nextInt(900000)+100000);
        try(ServerSocket server=new ServerSocket()){
            listener=server;
            if(stopped)return;
            server.setReuseAddress(true);
            server.bind(new InetSocketAddress(local,port),9);
            sink.event("host",server.getLocalPort(),local.getHostAddress()+" · "+code);
            while(!stopped){
                Socket socket=server.accept();
                if(!onLink(socket.getInetAddress())||!slots.tryAcquire()){socket.close();continue;}
                pool.execute(()->{
                    try(socket){
                        socket.setSoTimeout(5000);
                        DataInputStream in=new DataInputStream(new BufferedInputStream(socket.getInputStream()));
                        if(!("MC2/1 "+code).equals(in.readUTF()))return;
                        socket.getOutputStream().write(1);
                        session(socket,serial.incrementAndGet(),in);
                    }catch(IOException ignored){}finally{slots.release();}
                });
            }
        }
    }
    void join(Inet4Address ip,int port,String code) throws IOException {
        if(!onLink(ip))throw new IOException("房主不在本地网络");
        try(Socket socket=new Socket()){
            socket.bind(new InetSocketAddress(local,0));
            socket.connect(new InetSocketAddress(ip,port),5000);
            socket.setSoTimeout(7000);
            new DataOutputStream(socket.getOutputStream()).writeUTF("MC2/1 "+code);
            DataInputStream in=new DataInputStream(new BufferedInputStream(socket.getInputStream()));
            if(in.read()!=1)throw new IOException("房间码错误或房间已满");
            session(socket,0,in);
        }
    }
    private void session(Socket socket,int id,DataInputStream in) throws IOException {
        socket.setTcpNoDelay(true);
        socket.setSoTimeout(id==0?8000:0);
        Peer p=new Peer(socket);
        peers.put(id,p);
        try {
            if(stopped)return;
            pool.execute(p);
            if(id!=0)sink.event("peer",id,"");
            while(!stopped){
                int size=in.readInt();
                if(size<1||size>LIMIT)break;
                byte[] data=new byte[size];in.readFully(data);
                if(id==0)socket.setSoTimeout(0);
                sink.event("packet",id,new String(data,StandardCharsets.UTF_8));
            }
        }catch(EOFException ignored){}
        finally{
            peers.remove(id);p.close();
            if(!stopped)sink.event("leave",id,"");
        }
    }
    void send(int id,String message){
        Peer p=peers.get(id);
        if(p==null||message==null)return;
        byte[] bytes=message.getBytes(StandardCharsets.UTF_8);
        if(bytes.length>LIMIT||!p.output.offer(bytes))p.close();
    }
    static final class Peer implements Runnable {
        final Socket socket;
        final ArrayBlockingQueue<byte[]> output=new ArrayBlockingQueue<>(64);
        Peer(Socket s){socket=s;}
        public void run(){
            try{
                DataOutputStream out=new DataOutputStream(new BufferedOutputStream(socket.getOutputStream()));
                while(!socket.isClosed()){
                    byte[] b=output.take();if(b.length==0) break;
                    out.writeInt(b.length);out.write(b);out.flush();
                }
            }catch(InterruptedException ex){Thread.currentThread().interrupt();}
            catch(IOException ignored){}finally{close();}
        }
        void close(){try{socket.close();}catch(IOException ignored){} output.clear();output.offer(new byte[0]);}
    }
    public void close(){
        stopped=true;
        try{if(listener!=null)listener.close();}catch(IOException ignored){}
        for(Peer p:peers.values())p.close();
        pool.shutdownNow();
    }
}
