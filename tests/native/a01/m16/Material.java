import javax.imageio.ImageIO;
import java.io.*;
import java.nio.file.*;
import java.util.Arrays;

// Build a signed luminance detail layer. The original diffuse and alpha stay in the player.
class Material {
    static final int N=1024, AREA=N*N;
    static int region(int x,int y) {
        // Coarse material classes inferred from the isolated UV sheet, not bone names.
        if(y>=512) return y>=633 && x<60 ? 3 : (y>=641 && x>=150 ? 1 : 0);
        if(x>=355 && y>=155)return 3;
        if(x>=357 && y>=91)return 2;
        if(x>=354 || (x>=120 && x<180 && y>90 && y<153))return 1;
        if(y>=155)return x<175 ? 2 : 1;
        return 0;
    }
    static int mirror(int x,int n){int i=x%(2*n);return i<n?i:2*n-1-i;}
    public static void main(String[] args)throws Exception{
        var folder=Path.of(args[0]);
        byte[] masks=Files.readAllBytes(folder.resolve("coverage.bin"));
        if(masks.length!=AREA*3)throw new IOException("incomplete masks");
        var img=ImageIO.read(Path.of(args[1]).toFile());
        if(img.getWidth()!=img.getHeight()||img.getWidth()<1024)throw new IOException("surface sheet");
        int half=img.getWidth()/2,side=half-32;
        double[][] tex=new double[4][side*side];
        for(int m=0;m<4;m++){
            double[] luma=new double[side*side];
            for(int y=0;y<side;y++)for(int x=0;x<side;x++){
                int p=img.getRGB(16+x+half*(m%2),16+y+half*(m/2));
                luma[y*side+x]=.30*(p>>16&255)+.59*(p>>8&255)+.11*(p&255);
            }
            double ss=0;
            for(int y=0;y<side;y++)for(int x=0;x<side;x++){
                double local=0;
                for(int j=-6;j<=6;j+=2)for(int i=-6;i<=6;i+=2)
                    local+=luma[Math.min(side-1,Math.max(0,y+j))*side+Math.min(side-1,Math.max(0,x+i))];
                double d=tex[m][y*side+x]=luma[y*side+x]-local/49;
                ss+=d*d;
            }
            double rms=Math.sqrt(ss/(side*side));
            if(rms<1)throw new IOException("flat sample "+m);
            for(int i=0;i<side*side;i++)tex[m][i]/=rms;
        }
        byte[] delta=new byte[4*AREA];
        int[] count=new int[4];
        double[] strength={3.6,3.1,3.0,2.4};
        int panel=0,touched=0,guard=0;
        for(int i=0;i<AREA;i++){
            int x=i%N,y=i/N;
            if(masks[i+2*AREA]==0)continue;
            if(masks[i]==0||masks[i+AREA]!=0)throw new IOException("ambiguous active texel");
            if(x>=1&&x<57&&y>=640&&y<723){panel++;continue;}
            // Inner surfaces visible through the glass, measured using the UV probe.
            if((x>=150 && x<216 && y>=636 && y<684) ||
               (x>=48 && x<152 && y>=722 && y<768)){guard++;continue;}
            int m=region(x,y);
            count[m]++;
            boolean edge=x==0||y==0||masks[i-1]*masks[i+1]*masks[i-N]*masks[i+N]==0;
            for(int j=0;j<2;j++)for(int k=0;k<2;k++){
                int xx=x*2+k,yy=y*2+j;
                double d=tex[m][mirror(yy,side)*side+mirror(xx,side)]*strength[m]*(edge?.45:1);
                delta[yy*2048+xx]=(byte)Math.round(Math.min(12,Math.max(-10,d)));
            }
        }
        for(int i=0;i<delta.length;i++)if(delta[i]!=0){
            int q=(i/4096)*1024+(i%2048)/2;
            if(masks[q+2*AREA]==0||masks[q+AREA]!=0)throw new IOException("escaped active mesh");
            touched++;
        }
        if(panel!=2871||guard==0||Arrays.stream(count).sum()+guard!=76071||touched<150000)throw new IOException("bad active coverage");
        Files.write(folder.resolve("detail.bin"),delta);
        System.out.println("PASS M16 material regions "+Arrays.toString(count)+" sight="+panel+" protected="+guard+" nonzero detail="+touched+" shared=0");
    }
}
