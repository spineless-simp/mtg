#version 330 core
in vec2 uv;
in vec3 world;
out vec4 result;
uniform sampler2D tex, grain, bump, timber;
uniform vec4 tint,shape;
uniform int mode;
uniform float tick, seatSpan;
const vec3 brass=vec3(.89,.68,.36);
float sq(float a){return a*a;}
float line(float d,float w){float aa=max(.0002,fwidth(d)*.61);return 1.-smoothstep(w-aa,w+aa,abs(d));}
float sd(vec2 p,vec2 h,float r){vec2 d=abs(p)-h+r;return length(max(d,0.))+min(max(d.x,d.y),0.)-r;}
float circle(vec2 p,float r,float w){return line(length(p)-r,w);}
float star(vec2 p,float n,float rad){
 float a=atan(p.y,p.x),r=length(p);
 float sector=6.283185/n;
 float b=abs(mod(a+sector*.5,sector)-sector*.5);
 return r*(cos(b)+sin(b)*3.2)-rad;
}
float compass(vec2 p){
 float a=atan(p.y,p.x),r=length(p);
 float mask=circle(p,164.,.85)+circle(p,159.,.45)+circle(p,127.,.65)+circle(p,123.,.35);
 mask+=line(sin(48.*a),.14)*smoothstep(145.,148.,r)*(1.-smoothstep(155.,157.,r));
 mask+=line(star(p,8.,117.),1.1)+line(star(p.yx,4.,87.),.75);
 mask+=circle(p,28.,1.2)+circle(p,33.,.5);
 mask+=circle(p,94.,.35)+circle(p,9.,1.);
 return min(1.,mask);
}
void main(){
 vec2 p=world.xy;
 if(mode==0){
   vec2 st=p/470.;
   vec3 n=normalize((texture(bump,st).xyz*2.-1.)*vec3(.63,.63,1.));
   vec3 L=normalize(vec3(-.43,-.65,.62));
   float leather=texture(grain,st).r;
   vec3 wood=texture(timber,p.yx/1230.).rgb;
   vec2 q=p+vec2(0,89);
   float edge=sd(q,vec2(630,281),68.);
   if(seatSpan>0.){
     // Match the mat border to the same projected edges as the seat grid.
     q=p*vec2(1.,.943)/(1.-p.y*.33279/2070.)+vec2(0,107);
     edge=sd(q,vec2(seatSpan*.5+12.,301.),26.);
   }
   float inlay=line(edge+12.,1.)+line(edge+17.,.45)+line(edge-6.,1.8)+line(edge-11.,.5);
   float stitching=line(edge+6.,.65)*step(.35,fract((abs(q.x)+abs(q.y))*.155));
   float key=exp(-sq((p.x+90.)/630.)-sq((p.y+150.)/510.));
   vec3 lamp=vec3(0);
   for(int i=0;i<2;i++){
     vec2 l=vec2(i==0?-666.:634.,i==0?-340.:115.)-p;
     lamp+=vec3(1.,.51,.16)*17200./(12700.+dot(l,l))*(.94+.036*sin(tick*4.+float(i))+.025*sin(tick*7.4));
   }
   vec3 base=vec3(.141,.237,.233)*(.52+leather*1.32)*(.71+.48*dot(n,L));
   base+=vec3(.07,.085,.09)*pow(max(0.,dot(n,normalize(L+vec3(0,.33,.94)))),12.);
   float engraving=compass(q);
   vec2 corner=abs(q)-vec2(536.,190.);
   engraving+=line(star(corner,4.,37.),1.)+circle(corner,18.,.5);
   engraving+=line(q.y,.52)*smoothstep(175.,225.,abs(q.x))*(1.-smoothstep(475.,510.,abs(q.x)));
   base=mix(base,brass*(.38+leather*.45),clamp(engraving*.46,0.,1.));
   vec3 color=mix(base,wood*vec3(.66,.60,.54),smoothstep(-1.5,1.,edge));
   color*=1.-.72*exp(-abs(edge-2.)*.4);
   color=mix(color,brass*(.58+.45*leather),min(1.,inlay*.79+stitching*.62));
   color*=vec3(.42,.5,.62)+key*vec3(.8,.81,.76)+lamp;
   color+=lamp*.052+vec3(.04,.07,.10)*exp(-sq((p.x-460.)/480.)-sq((p.y+300.)/300.));
   color*=.74+.26*exp(-sq((p.x+100.)/600.)-sq((p.y+130.)/280.));
   color*=1.-.55*smoothstep(140.,390.,p.y);
   result=vec4(color,1);return;
 }
 vec2 local=(uv-.5)*shape.xy;
 float edge=sd(local,shape.xy*.5,shape.x*.049);
 if(mode==5){
   // Lathed brass rim with a worn, ridged lip and a dark inner well.
   vec2 xy=(uv-.5)*2.;
   float r=length(xy), a=atan(xy.y,xy.x);
   float bevel=.4+.5*cos(41.*r+.7);
   float glint=pow(abs(cos(a+.71)),12.);
   vec3 c=brass*(.18+.52*bevel+.4*glint+.18*texture(grain,uv).r);
   c+=vec3(.44,.32,.19)*glint*bevel;
   c*=1.-.44*line(r-.86,.011);
   c*=1.-.25*line(sin(a*40.),.28)*step(.90,r);
   c*=.35+.65*smoothstep(.48,.68,r);
   result=vec4(c,1.-smoothstep(.98,1.,r));return;
 }
 if(mode==6){
   vec2 xy=(uv-.5)*2.;
   float a=atan(xy.y,xy.x),r=length(xy)+.016*sin(7.*a)+.011*cos(11.*a);
   vec3 wax=vec3(.94,.64,.32)*(.6+.4*max(0.,-xy.y)+.28*texture(grain,uv).r);
   wax+=vec3(.42,.35,.16)*exp(-r*r*3.)+vec3(.18,.16,.1)*line(r-.81,.048);
   wax*=1.-.7*line(r,.085);
   result=vec4(wax*tint.rgb,1.-smoothstep(.95,1.,r));return;
 }
 if(mode==7){
   vec2 v=uv*2.-1.;
   v.x+=.18*sin(5.*tick+v.y*2.)*(1.-uv.y);
   float d=length(vec2(v.x/(.36+.53*uv.y),v.y));
   result=vec4(mix(vec3(1.,1.,.91),vec3(1.,.46,.02),smoothstep(.35,.96,d)),1.-smoothstep(.74,1.,d));return;
 }
 if(mode==1){
   float d=sd(local,shape.xy*.5-vec2(tint.r),shape.x*.048);
   result=vec4(.009,.005,.009,tint.a*(1.-smoothstep(-tint.r,tint.r,d)));return;
 }
 if(mode==8 || mode==2 || mode==3 || mode==4){
   float alpha=1.-smoothstep(-.7,.1,edge);
   vec3 color=tint.rgb;
   if(mode==2)color=texture(tex,uv).rgb;
   if(mode==8)color=vec3(dot(texture(tex,uv).rgb,vec3(.2126,.7152,.0722)));
   if(mode==3){
     vec2 a=(uv-.5)*vec2(112,156);
     color=vec3(.037,.096,.14)+.075*texture(grain,a/165.).rrr;
     float rim=sd(a,vec2(49,71),5.);
     float motif=line(rim,.85)+line(rim+4.,.35)+compass(a*3.95);
     motif+=line(star(abs(a)-vec2(37,58),4.,7.),.85);
     float sheen=sin(uv.x*5.+uv.y*3.+tick*.45);
     color=mix(color,brass*(.82+.18*sheen)+.055*cos(vec3(0.,2.,4.)+sheen*4.),min(1.,motif));
   }
   result=vec4(color,alpha);return;
 }
 if(mode==10){result=texture(tex,uv)*tint;return;}
 if(mode==11){result=tint;return;}
 if(mode==12){
   float r=length(uv-.5)*2.;
   result=vec4(tint.rgb,tint.a*exp(-r*r*4.)*(1.-smoothstep(.7,1.,r)));return;
 }
 if(mode==13){
   float r=length(uv-.5)*2.;
   result=vec4(tint.rgb,tint.a*(1.-smoothstep(.92,1.,r)));return;
 }
}
