#version 450
// Dila DX lighting, FORZERO-6 src/render/whut-arcade.js.
layout(set=3,binding=0) uniform Time { float clock; };
layout(location=0) in vec3 normal;
layout(location=1) in vec3 base;
layout(location=2) in vec3 world;
layout(location=0) out vec4 pixel;
void main(){
    vec3 n=normalize(normal);
    vec3 key=vec3(.91,.88,1.)*(.43+.48*max(0.,dot(n,normalize(vec3(-.65,1.,.43)))));
    vec3 tint=mix(vec3(.16,1.,.97),vec3(1.,.52,.19),smoothstep(-.28,.28,world.z));
    vec3 screen=vec3(.58,1.38,sign(world.z)*.635)-world;
    float glow=1./(1.+3.8*dot(screen,screen));
    float light=.56+.44*sin(clock*5.+world.z*5.);
    vec3 rgb=base*(key+vec3(.14,.29,.42)*max(0.,-n.x)+tint*1.09*max(0.,n.x)*glow);
    float bright=smoothstep(.991,1.,max(base.r,max(base.g,base.b)));
    rgb+=bright*base*.71+tint*(.04+.13*light)*glow;
    rgb+=vec3(.13,.024,.078)*max(0.,-n.z)*max(0.,1.-abs(world.z)*.45);
    if(world.y<.08){
      float stripe=exp(-12.*abs(abs(world.z)-1.24));
      rgb+=tint*(stripe*.41+.19*glow)*max(0.,1.-abs(world.x-.21)*.5);
      rgb+=vec3(.12,.047,.12)*exp(-2.*abs(world.z+1.75));
    }
    rgb=mix(rgb,vec3(.061,.056,.146),smoothstep(1.55,4.3,length(world-vec3(.3,1.,0.)))*.52);
    pixel=vec4(rgb,1.);
  }
