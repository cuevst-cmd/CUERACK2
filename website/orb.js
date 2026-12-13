/* WebGL port of CUE Rack's Source/UI/VisualizerOrb.cpp.
   The original deformation, marbling, lighting, and palette stay in the shader.
   This decorative idle orb does not access audio or the microphone. */
(() => {
  'use strict';
  const canvas = document.getElementById('cue-orb');
  const scene = canvas.parentElement;
  const toggle = document.getElementById('motion-toggle');
  const hero = document.getElementById('top');
  const reduced = window.matchMedia('(prefers-reduced-motion: reduce)');
  const finePointer = window.matchMedia('(hover: hover) and (pointer: fine)');
  const gl = canvas.getContext('webgl', {alpha:false,antialias:false,powerPreference:'low-power',preserveDrawingBuffer:false});
  let frame = 0, visible = true, paused = reduced.matches, elapsed = 0, previous = 0, lost = false;
  let targetX = 0, targetY = 0, offsetX = 0, offsetY = 0;
  if (!gl) { toggle.hidden = true; return; }
  const compile = (type, source) => {
    const shader = gl.createShader(type); gl.shaderSource(shader, source); gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) { const message = gl.getShaderInfoLog(shader); gl.deleteShader(shader); throw new Error(message); }
    return shader;
  };
  let program;
  try {
    const vertex = compile(gl.VERTEX_SHADER, 'attribute vec2 position; varying vec2 vPos; void main(){vPos=position;gl_Position=vec4(position,0.0,1.0);}');
    const fragment = compile(gl.FRAGMENT_SHADER, document.getElementById('orb-fragment').textContent);
    program = gl.createProgram(); gl.attachShader(program,vertex); gl.attachShader(program,fragment); gl.linkProgram(program);
    gl.deleteShader(vertex); gl.deleteShader(fragment);
    if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    const buffer = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER,buffer); gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([-1,-1,1,-1,-1,1,-1,1,1,-1,1,1]),gl.STATIC_DRAW);
    const position = gl.getAttribLocation(program,'position'); gl.enableVertexAttribArray(position); gl.vertexAttribPointer(position,2,gl.FLOAT,false,0,0);
  } catch (error) { console.warn('CUE orb fallback:', error.message); toggle.hidden = true; return; }
  const locations = Object.fromEntries(['uTime','uLevel','uAspect','uSpin','uRadius','uCenter','uLife','uGhostA','uGhostB','uPalette','uEQ','uEQF','uComp','uLim','uVerb','uDly','uCrush','uImg','uMaster','uOn1','uOn2'].map(name=>[name,gl.getUniformLocation(program,name)]));
  const scalar = (name,value) => gl.uniform1f(locations[name],value);
  const vector = (name,value) => gl.uniform4fv(locations[name],value);
  scalar('uLevel',.08); scalar('uAspect',1); scalar('uRadius',.64); scalar('uPalette',0);
  vector('uEQ',[.32,.13,.1,.15]); vector('uEQF',[.3,.4,.4,.6]); vector('uComp',[0,0,0,0]); vector('uLim',[0,0,0,0]);
  vector('uVerb',[0,.3,.4,.2]); vector('uDly',[0,.2,.1,0]); vector('uCrush',[0,0,0,0]); vector('uImg',[1,.4,0,0]); vector('uMaster',[.5,.5,0,0]);
  vector('uOn1',[1,0,0,0]); vector('uOn2',[0,0,0,0]); vector('uCenter',[0,0,0,0]); vector('uLife',[0,0,0,0]); vector('uGhostA',[0,0,0,0]); vector('uGhostB',[0,0,0,0]);
  // No touch ripples in the idle website version; array uniforms default to zero.
  function draw(){ if(lost)return; scene.style.transform=`translate3d(${offsetX.toFixed(2)}px,${offsetY.toFixed(2)}px,0)`; scalar('uTime',elapsed); scalar('uSpin',elapsed*.11); gl.drawArrays(gl.TRIANGLES,0,6); }
  function resize(){ if(lost)return; const size=Math.min(720,Math.round(scene.clientWidth*(window.devicePixelRatio>1?1.1:1))); if(canvas.width!==size){canvas.width=size;canvas.height=size;gl.viewport(0,0,size,size);} draw(); }
  const canRun = () => visible && !paused && !document.hidden && !lost;
  function loop(now){
    frame=0;
    if(!canRun()){previous=0;return;}
    if(!previous||now-previous>=1000/24){
      const dt=previous?Math.min((now-previous)/1000,.1):1/24;
      elapsed+=previous?dt:0;
      previous=now;
      const ease=1-Math.exp(-dt*9);
      offsetX+=(targetX-offsetX)*ease;
      offsetY+=(targetY-offsetY)*ease;
      draw();
    }
    frame=requestAnimationFrame(loop);
  }
  function sync(){ if(frame)cancelAnimationFrame(frame);frame=0;previous=0; const stopped=paused; toggle.setAttribute('aria-pressed',String(stopped));toggle.querySelector('span').textContent=stopped?'Play motion':'Pause motion';toggle.querySelector('path').setAttribute('d',stopped?'M5 3l7 5-7 5Z':'M5 3v10M11 3v10'); if(canRun())frame=requestAnimationFrame(loop); }
  toggle.addEventListener('click',()=>{paused=!paused;sync();});
  // Pointer handlers only update the target. The existing 24 fps loop handles
  // smoothing and transforms, so pointer movement cannot trigger extra draws.
  hero.addEventListener('pointermove',event=>{
    if(event.pointerType!=='mouse'||!finePointer.matches||!canRun())return;
    const bounds=hero.getBoundingClientRect();
    if(!bounds.width||!bounds.height)return;
    const x=Math.max(-1,Math.min(1,(event.clientX-bounds.left)/bounds.width*2-1));
    const y=Math.max(-1,Math.min(1,(event.clientY-bounds.top)/bounds.height*2-1));
    targetX=x*42;
    targetY=y*32;
  },{passive:true});
  const recenter=()=>{targetX=0;targetY=0;};
  hero.addEventListener('pointerleave',recenter);
  hero.addEventListener('pointercancel',recenter);
  finePointer.addEventListener('change',recenter);
  document.addEventListener('visibilitychange',sync);
  reduced.addEventListener('change',()=>{paused=reduced.matches;sync();});
  if('IntersectionObserver' in window){ const observer=new IntersectionObserver(entries=>{visible=entries[0].isIntersecting;sync();},{rootMargin:'60px'});observer.observe(document.getElementById('top')); }
  if('ResizeObserver' in window){const observer=new ResizeObserver(resize);observer.observe(scene);} else window.addEventListener('resize',resize);
  canvas.addEventListener('webglcontextlost',event=>{event.preventDefault();lost=true;sync();scene.classList.remove('ready');toggle.hidden=true;});
  resize();scene.classList.add('ready');toggle.hidden=false;sync();
})();
