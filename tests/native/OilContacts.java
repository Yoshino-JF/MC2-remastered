package local.retrodroid.lab;

// Desktop input fixture. Feed physical IDs into the same queue as LiveMenu.
// The renderer separately verifies that the combat HUD was visible at takeover.
public final class OilContacts {
    public static void main(String[] args){
        MenuInput input=new MenuInput();
        input.foreground(true);
        input.attached(true);
        boolean walk=!args[0].equals("stand");
        boolean swap=!args[0].equals("walk");
        input.weaponGesture(true);
        StringBuilder stream=new StringBuilder();
        for(int f=2520; f<2830; f++){
            switch(f){
                case 2520: input.push(7,1,142,350,800,480);break;
                case 2525: if(walk)input.push(7,2,142,235,800,480);break;
                case 2530: input.push(2,1,642,345,800,480);break;
                case 2552: input.push(2,0,642,345,800,480);break;
                case 2580: input.push(2,1,510,218,800,480);break;
                case 2590: if(swap)input.push(11,1,749,25,800,480);break;
                case 2594: if(swap)input.push(11,2,702,25,800,480);break;
                case 2597: if(walk)input.push(7,2,180,240,800,480);break;
                case 2599: if(swap)input.push(11,2,640,25,800,480);break;
                case 2602: if(swap)input.push(11,0,640,25,800,480);break;
                case 2640: input.push(2,2,530,218,800,480);break;
                case 2645: input.push(2,0,530,218,800,480);break;
                case 2670: input.push(7,0,walk?180:142,walk?240:350,800,480);break;
                case 2720: input.push(2,1,642,345,800,480);break;
                case 2728: input.push(2,0,642,345,800,480);break;
            }
            long packet=input.pollFrame();
            for(int slot=0;slot<2;slot++,packet>>>=32){
                int ev=(int)packet;
                if(ev!=0)stream.append(f).append(',').append(slot).append(',').append(ev>>>20)
                    .append(',').append((ev>>10)&1023).append(',').append(ev&1023).append(';');
            }
        }
        if(input.weaponGestures()!=(swap?1:0) || input.pollFrame()!=0)throw new AssertionError();
        System.out.println(stream);
    }
}
