#version 330 core
uniform vec4 pose; // screen x,y, elevation, rotation
uniform vec4 shape; // width, height, pitch, roll
uniform vec2 viewport;
uniform int mode;
out vec2 uv;
out vec3 world;
void main(){
  uv=vec2((gl_VertexID&1),gl_VertexID>>1);
  vec2 p=(uv-.5)*shape.xy;
  vec2 center=pose.xy-vec2(640,400);
  float s=sin(pose.w),c=cos(pose.w);
  vec2 d=mat2(c,s,-s,c)*p;
  if(mode>=10){
    world=vec3(center+d,0);
    gl_Position=vec4(world.xy*vec2(2,-2)/viewport,0,1);
    return;
  }
  // Inverse-project the requested anchor, then build a tilted plane about it.
  const float D=2070., C=.943, S=.33279;
  float z=pose.z;
  float y=(center.y*(D-z*C)+D*z*S)/(D*C+center.y*S);
  float x=center.x*(D-y*S-z*C)/D;
  float pitch=shape.z,roll=shape.w;
  vec3 local=vec3(d.x*cos(roll),d.y*cos(pitch),d.y*sin(pitch)+d.x*sin(roll));
  world=vec3(x,y,z)+local;
  float w=1.-(world.y*S+world.z*C)/D;
  gl_Position=vec4(vec2(world.x,-world.y*C+world.z*S)*2./viewport,0,w);
}
