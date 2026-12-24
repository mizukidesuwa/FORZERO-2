const vertex = `#version 300 es
layout(location = 0) in vec3 p;
layout(location = 1) in vec3 n;
layout(location = 2) in vec3 c;
layout(location = 3) in vec2 uv;
flat out float finishTag;
uniform mat4 vp;
uniform mat4 model;
out vec3 color;
void main() {
  vec3 normal = normalize(mat3(model) * n);
  float light = .61 + .39 * max(0., dot(normal, normalize(vec3(.5, 1., .62))));
  finishTag = uv.x;
  color = c * light;
  if(uv.x == -17.) color+=c*.28*uv.y;
  if(uv.x == -19.) color+=vec3(.26)*pow(max(0.,normal.y),10.);
  gl_Position = vp * model * vec4(p, 1.);
}`;
const fragment = `#version 300 es
precision mediump float;
in vec3 color;
flat in float finishTag;
out vec4 pixel;
void main() {
  if(finishTag == -18. && mod(gl_FragCoord.x+gl_FragCoord.y*2.,3.)<1.) discard;
  pixel = vec4(color, 1.); }`;

export function createPreviewRenderer(canvas, shaders = {vertex,fragment}) {
  const gl = canvas.getContext('webgl2', { alpha:false, antialias:true, powerPreference:'low-power' });
  if (!gl) throw new Error('WebGL 2 unavailable');
  const program = gl.createProgram();
  for (const [kind,source] of [[gl.VERTEX_SHADER,shaders.vertex],[gl.FRAGMENT_SHADER,shaders.fragment]]) {
    const shader = gl.createShader(kind);
    gl.shaderSource(shader,source);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader,gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
    gl.attachShader(program,shader);
    gl.deleteShader(shader);
  }
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
  const clock = gl.getUniformLocation(program,'clock');
  const vp = gl.getUniformLocation(program,'vp'), model = gl.getUniformLocation(program,'model');

  class Mesh {
    constructor(shape) {
      this.vao = gl.createVertexArray();
      this.vertex = gl.createBuffer();
      this.index = gl.createBuffer();
      this.pose = gl.createBuffer();
      this.update(shape);
    }
    update(shape) {
      gl.bindVertexArray(this.vao);
      gl.bindBuffer(gl.ARRAY_BUFFER,this.vertex);
      gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(shape.vertices),gl.STATIC_DRAW);
      for (let i=0;i<3;i++) {
        gl.enableVertexAttribArray(i);
        gl.vertexAttribPointer(i,3,gl.FLOAT,false,44,i*12);
      }
      gl.enableVertexAttribArray(3);
      gl.vertexAttribPointer(3,2,gl.FLOAT,false,44,36);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,this.index);
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint32Array(shape.indices),gl.STATIC_DRAW);
      this.count = shape.indices.length;
    }
    updatePositions(data) {
      gl.bindVertexArray(this.vao);
      gl.bindBuffer(gl.ARRAY_BUFFER,this.pose);
      gl.bufferData(gl.ARRAY_BUFFER,data,gl.DYNAMIC_DRAW);
      gl.vertexAttribPointer(0,3,gl.FLOAT,false,24,0);
      gl.vertexAttribPointer(1,3,gl.FLOAT,false,24,12);
    }
    dispose() {
      gl.deleteVertexArray(this.vao);
      for (const buffer of [this.vertex,this.index,this.pose]) gl.deleteBuffer(buffer);
    }
  }

  return {
    Mesh,
    dispose() { gl.deleteProgram(program); },
    drawFrame(items, matrix, time = 0) {
      gl.viewport(0,0,canvas.width,canvas.height);
      gl.enable(gl.DEPTH_TEST);
      gl.clearColor(.082,.128,.112,1);
      gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
      gl.useProgram(program);
      gl.uniformMatrix4fv(vp,false,matrix);
      if(clock)gl.uniform1f(clock,time);
      for (const [mesh,pose] of items) {
        if (!mesh?.count) continue;
        gl.bindVertexArray(mesh.vao);
        gl.uniformMatrix4fv(model,false,pose);
        gl.drawElements(gl.TRIANGLES,mesh.count,gl.UNSIGNED_INT,mesh.offset ?? 0);
      }
      gl.bindVertexArray(null);
    },
  };
}
