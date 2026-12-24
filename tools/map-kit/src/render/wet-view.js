// @ts-check
// Capture static, lit geometry and sky before the road. This is a clipped
// directional approximation, without last-frame reprojection or a second scene.
/** @param {WebGL2RenderingContext} gl */
export function createWetView(gl) {
  /** @type {{texture:WebGLTexture,frame:WebGLFramebuffer,width:number,height:number}|null} */
  let view=null;
  function release() {
    if(!view) return;
    gl.deleteTexture(view.texture);
    gl.deleteFramebuffer(view.frame);
    view=null;
  }
  /** @param {WebGLFramebuffer} resolve @param {number} width @param {number} height */
  function capture(resolve,width,height) {
    const w=Math.max(1,width>>2),h=Math.max(1,height>>2);
    if (view?.width!==w || view?.height!==h) {
      release();
      const texture=gl.createTexture(), frame=gl.createFramebuffer();
      if (!texture || !frame) {
        gl.deleteTexture(texture);gl.deleteFramebuffer(frame);
        return null;
      }
      view={frame,texture,width:w,height:h};
      gl.activeTexture(gl.TEXTURE10);
      gl.bindTexture(gl.TEXTURE_2D,texture);
      gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,w,h);
      gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
      for(const axis of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D,axis,gl.CLAMP_TO_EDGE);
      gl.bindFramebuffer(gl.FRAMEBUFFER,frame);
      gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
      if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE) {
        gl.bindFramebuffer(gl.FRAMEBUFFER,resolve);
        release();
        return null;
      }
    }
    // Bind the destination first, then split off the source. This also works
    // when ANGLE lazily initializes a new colour attachment on the first copy.
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,view.frame);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER,resolve);
    gl.blitFramebuffer(0,0,width,height,0,0,w,h,gl.COLOR_BUFFER_BIT,gl.LINEAR);
    gl.bindFramebuffer(gl.FRAMEBUFFER,resolve);
    return view.texture;
  }
  return {capture,release};
}
